import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";

const root = path.resolve(import.meta.dirname, "..");
const packageJson = JSON.parse(fs.readFileSync(path.join(root, "package.json"), "utf8"));
const main = fs.readFileSync(path.join(root, "electron-main.cjs"), "utf8");

test("desktop packages advertise the VoiceConnect URI scheme", () => {
  assert.ok(packageJson.build.mac.protocols.some(item => item.schemes.includes("voiceconnect-p2p")));
  assert.ok(packageJson.build.linux.protocols.schemes.includes("voiceconnect-p2p"));
  assert.ok(packageJson.build.linux.mimeTypes.includes("x-scheme-handler/voiceconnect-p2p"));
  assert.match(main, /setAsDefaultProtocolClient\(["']voiceconnect-p2p["']\)/);
});

test("URI activation only focuses the existing local client", () => {
  assert.match(main, /new URL\(url\)\.protocol !== "voiceconnect-p2p:"/);
  assert.match(main, /commandLine\.some\(argument => argument\.startsWith\("voiceconnect-p2p:"\)\)/);
});
