#!/usr/bin/env python3
"""Deterministic CycloneDX 1.5 SBOM generator for VoiceConnect-P2P.

Reads the repository's declared dependencies from THIRD_PARTY_NOTICES.md and
the project version from CMakeLists.txt, and emits a byte-reproducible SBOM
(no wall-clock timestamps; SOURCE_DATE_EPOCH is honoured when set).

Modes:
  (default)           print the SBOM JSON to stdout
  --out FILE          write the SBOM JSON to FILE
  --check             generate twice, verify byte-identical output and the
                      schema invariants, then exit non-zero on any problem.
                      This is the CI gate.
  --artifact PATH     hash an artifact file into the SBOM (repeatable)
  --sums FILE         write coreutils-style SHA256SUMS for --artifact paths

Python 3.8+ compatible; standard library only.
"""

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NOTICES = os.path.join(REPO_ROOT, "THIRD_PARTY_NOTICES.md")
CMAKE = os.path.join(REPO_ROOT, "CMakeLists.txt")
REPO_URL_FALLBACK = "https://github.com/amerhwitat/VoiceConnect-P2P"

SHA256_RE = re.compile(r"^[0-9a-f]{64}$")


def read_text(path):
    with open(path, "r", encoding="utf-8") as fh:
        return fh.read()


def project_version():
    """Version from `project(VoiceConnectP2P VERSION x.y.z ...)`."""
    text = read_text(CMAKE)
    m = re.search(r"project\s*\(\s*VoiceConnectP2P\s+VERSION\s+([0-9][0-9a-z.]*)",
                  text, re.IGNORECASE)
    if not m:
        raise SystemExit("project version not found in CMakeLists.txt")
    return m.group(1)


def vcs_url():
    try:
        out = subprocess.run(
            ["git", "-C", REPO_ROOT, "remote", "get-url", "origin"],
            capture_output=True, text=True, timeout=10,
        )
        if out.returncode == 0:
            url = out.stdout.strip()
            if url.endswith(".git"):
                url = url[:-4]
            if url.startswith("git@github.com:"):
                url = "https://github.com/" + url.split(":", 1)[1]
            if url.startswith("https://") or url.startswith("http://"):
                return url
    except (OSError, subprocess.SubprocessError):
        pass
    return REPO_URL_FALLBACK


def parse_notices():
    """Extract components from `## name` sections of THIRD_PARTY_NOTICES.md."""
    if not os.path.exists(NOTICES):
        return []
    sections = []
    current = None
    for line in read_text(NOTICES).splitlines():
        if line.startswith("## "):
            if current:
                sections.append(current)
            current = {"name": line[3:].strip(), "project": None,
                       "version": None, "license": None}
        elif current is not None:
            m = re.match(r"-\s*Project:\s*(\S+)", line)
            if m:
                current["project"] = m.group(1)
                continue
            m = re.match(r"-\s*Version(?: pinned by CMake)?:\s*(\S+)", line)
            if m:
                current["version"] = m.group(1)
                continue
            m = re.match(r"-\s*License:\s*(.+)$", line)
            if m:
                current["license"] = m.group(1).strip()
                continue
    if current:
        sections.append(current)

    components = []
    for sec in sections:
        if not sec["name"]:
            continue
        comp = {"type": "library", "name": sec["name"],
                "bom-ref": "pkg:voiceconnect/" + sec["name"].lower().replace(" ", "-")}
        if sec["version"]:
            comp["version"] = sec["version"]
        if sec["project"]:
            comp["externalReferences"] = [{"type": "website", "url": sec["project"]}]
        if sec["license"]:
            # Prefer an SPDX-style id in parentheses, e.g. (MPL-2.0).
            spdx = re.search(r"\(([A-Za-z0-9.+-]+)\)", sec["license"])
            lic = spdx.group(1) if spdx else sec["license"]
            comp["licenses"] = [{"license": {"name": lic}}]
        components.append(comp)
    return components


def _find_license_file(directory):
    """Top-level LICENSE*/COPYING* file inside a vendored directory."""
    try:
        entries = sorted(os.listdir(directory))
    except OSError:
        return None
    for name in entries:
        upper = name.upper()
        if upper.startswith("LICENSE") or upper.startswith("COPYING"):
            path = os.path.join(directory, name)
            if os.path.isfile(path):
                return path
    return None


def _read_head_and_tail(path, window=64 * 1024):
    """First and last `window` bytes: stb headers carry their license at the
    end of the file, others at the top."""
    size = os.path.getsize(path)
    with open(path, "rb") as fh:
        head = fh.read(min(size, window))
        tail = b""
        if size > window:
            fh.seek(max(0, size - window))
            tail = fh.read()
    return (head + b"\n" + tail).decode("utf-8", "replace")


def _detect_license_id(text):
    """Conservative SPDX-style detection from license text. Returns None
    when nothing standard is recognised; callers then point at the license
    file instead of guessing. The whole buffer is scanned: stb headers carry
    their license at the end of the file."""
    low = text.lower()
    if "2-clause bsd" in low and ("cc-0" in low or "cc0" in low):
        return "BSD-2-Clause OR CC0-1.0"
    # Exact standard phrases first: files may merely mention other licenses
    # in prose (stb_image.h notes that Wuffs is "under MIT and Apache").
    if "this software is available under 2 licenses" in low:
        return "MIT OR LicenseRef-Public-Domain"
    if "public domain or mit" in low:
        return "LicenseRef-Public-Domain OR MIT-0"
    if "mozilla public license" in low and ("version 2.0" in low or "v. 2.0" in low):
        return "MPL-2.0"
    if "apache license" in low and "version 2.0" in low:
        return "Apache-2.0"
    if "the mit license" in low or "permission is hereby granted, free of charge" in low:
        return "MIT"
    if "redistribution and use" in low:
        return "BSD-3-Clause" if "neither the name" in low else "BSD-2-Clause"
    if "public domain" in low:
        return "LicenseRef-Public-Domain"
    return None


def parse_vendored():
    """Components for code vendored under third_party/ (imgui, monocypher,
    miniaudio, stb_*). Version is omitted when the tree does not carry one -
    never invented."""
    base = os.path.join(REPO_ROOT, "third_party")
    if not os.path.isdir(base):
        return []
    components = []
    for entry in sorted(os.listdir(base)):
        if entry == "licenses":
            continue  # holds the libjuice license text (already listed)
        full = os.path.join(base, entry)
        rel = "third_party/" + entry
        name = entry
        if os.path.isdir(full):
            license_path = _find_license_file(full)
            text = _read_head_and_tail(license_path) if license_path else ""
            # Vendored trees may also declare their version in a header.
            version = None
        else:
            license_path = None
            text = _read_head_and_tail(full)
            version = None
            if entry == "miniaudio.h":
                m = re.search(r"miniaudio\s*-\s*(v[0-9][0-9.]*)", text)
                if m:
                    version = m.group(1)
                    name = "miniaudio"
                else:
                    name = "miniaudio"
            elif entry.endswith(".h"):
                name = entry[:-2]

        comp = {
            "type": "library",
            "name": name,
            "bom-ref": "pkg:voiceconnect/vendored/" + name,
            "properties": [
                {"name": "voiceconnect:vendored-path", "value": rel},
                {"name": "voiceconnect:vendored", "value": "true"},
            ],
        }
        if version:
            comp["version"] = version
        lic = _detect_license_id(text)
        if lic:
            comp["licenses"] = [{"license": {"name": lic}}]
        elif license_path:
            comp["licenses"] = [{
                "license": {
                    "name": "see " + os.path.relpath(license_path, REPO_ROOT)
                            .replace(os.sep, "/"),
                }
            }]
        components.append(comp)
    return components


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def artifact_components(paths):
    comps = []
    for path in paths:
        digest = sha256_file(path)
        name = os.path.relpath(path, REPO_ROOT).replace(os.sep, "/")
        if name.startswith(".."):
            name = os.path.basename(path)
        comps.append({
            "type": "file",
            "name": name,
            "hashes": [{"alg": "SHA-256", "content": digest}],
        })
    return comps


def generate(artifact_paths):
    components = parse_notices() + parse_vendored() + artifact_components(artifact_paths)
    components.sort(key=lambda c: (c["type"], c["name"]))
    seen = set()
    for comp in components:
        if comp["name"] in seen:
            raise SystemExit("duplicate component name: " + comp["name"])
        seen.add(comp["name"])

    metadata = {
        "component": {
            "type": "application",
            "name": "VoiceConnect-P2P",
            "version": project_version(),
            "externalReferences": [{"type": "vcs", "url": vcs_url()}],
        },
        "tools": {
            "components": [{
                "type": "application",
                "name": "gen_sbom.py",
                "version": "1.0.0",
            }]
        },
    }
    epoch = os.environ.get("SOURCE_DATE_EPOCH")
    if epoch and epoch.isdigit():
        import datetime
        ts = datetime.datetime.utcfromtimestamp(int(epoch)).isoformat() + "Z"
        metadata["timestamp"] = ts

    doc = {
        "bomFormat": "CycloneDX",
        "specVersion": "1.5",
        "version": 1,
        "metadata": metadata,
        "components": components,
    }
    return json.dumps(doc, indent=2, sort_keys=True, ensure_ascii=False) + "\n"


def validate(payload, expected_version):
    problems = []
    try:
        doc = json.loads(payload)
    except ValueError as exc:
        return ["invalid JSON: %s" % exc]
    if doc.get("bomFormat") != "CycloneDX":
        problems.append("bomFormat must be CycloneDX")
    if doc.get("specVersion") != "1.5":
        problems.append("specVersion must be 1.5")
    if doc.get("version") != 1:
        problems.append("bom version must be 1")
    if "timestamp" in doc.get("metadata", {}):
        problems.append("metadata.timestamp must be absent for determinism")
    comp = doc.get("metadata", {}).get("component", {})
    if comp.get("name") != "VoiceConnect-P2P":
        problems.append("metadata.component.name mismatch")
    if comp.get("version") != expected_version:
        problems.append("metadata.component.version %r != CMake version %r"
                        % (comp.get("version"), expected_version))
    components = doc.get("components")
    if not isinstance(components, list) or not components:
        problems.append("components must be a non-empty list")
        return problems
    names = set()
    for entry in components:
        if not entry.get("name") or not entry.get("type"):
            problems.append("component missing name/type: %r" % entry)
        if entry.get("name") in names:
            problems.append("duplicate component: %s" % entry.get("name"))
        names.add(entry.get("name"))
        for h in entry.get("hashes", []):
            if h.get("alg") != "SHA-256" or not SHA256_RE.match(
                    str(h.get("content", ""))):
                problems.append("bad SHA-256 hash on %s" % entry.get("name"))
    return problems


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", help="write SBOM JSON to this file")
    ap.add_argument("--check", action="store_true",
                    help="verify determinism and schema invariants")
    ap.add_argument("--artifact", action="append", default=[],
                    help="artifact file to hash (repeatable)")
    ap.add_argument("--sums", help="write SHA256SUMS for --artifact paths")
    args = ap.parse_args(argv)

    for path in args.artifact:
        if not os.path.isfile(path):
            raise SystemExit("artifact not found: " + path)

    first = generate(args.artifact)
    problems = []

    if args.check:
        second = generate(args.artifact)
        if first != second:
            problems.append("generation is not deterministic")
        problems.extend(validate(first, project_version()))
        if problems:
            for p in problems:
                print("SBOM CHECK FAILED: " + p, file=sys.stderr)
            return 1
        count = len(json.loads(first)["components"])
        print("SBOM CHECK PASSED (%d components, deterministic)" % count)
        return 0

    if args.sums:
        lines = []
        for path in args.artifact:
            lines.append("%s  %s" % (sha256_file(path),
                                     os.path.relpath(path, REPO_ROOT)
                                     .replace(os.sep, "/")))
        with open(args.sums, "w", encoding="utf-8", newline="\n") as fh:
            fh.write("\n".join(lines) + ("\n" if lines else ""))

    if args.out:
        with open(args.out, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(first)
    else:
        sys.stdout.write(first)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
