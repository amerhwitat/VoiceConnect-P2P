/**
 * Wait for ICE candidate gathering without mistaking a slow/unreachable STUN
 * service for a fatal WebRTC error. A partial description is usable when it
 * contains candidates; callers must tell users that later candidates may
 * update the description and can be re-copied.
 */
export async function waitForIceGathering(pc, { timeoutMs = 45000, candidateGraceMs = 1500 } = {}) {
  if (!pc || typeof pc.addEventListener !== "function") {
    throw new TypeError("A valid RTCPeerConnection is required.");
  }
  const candidatesInSdp = () => {
    const sdp = pc.localDescription?.sdp || "";
    return (sdp.match(/^a=candidate:/gm) || []).length;
  };
  const iceErrors = [];
  const safeServerLabel = value => {
    const match = String(value || "").trim().match(/^(stuns?|turns?):([^\s?]+)/i);
    if (!match) return "configured ICE server";
    // Never echo URI query parameters or user-info; TURN URLs may carry sensitive data.
    return (match[1].toLowerCase() + ":" + match[2].replace(/\/\/[^/@]+@/, "//[redacted]@")).slice(0, 120);
  };
  const noCandidatesError = () => {
    const details = iceErrors.length
      ? " ICE server errors: " + iceErrors.slice(0, 4).map(item =>
          "[" + item.code + "] " + item.server + (item.text ? " — " + item.text : "")
        ).join("; ") + "."
      : " No ICE server error event was reported by the browser.";
    return new Error(
      "ICE could not gather any usable network candidates. Check internet/DNS access, UDP egress, firewall/VPN rules, " +
      "and whether the configured STUN/TURN host and port are reachable. Unless TURN is configured, select “Best available” " +
      "instead of relay-only. Configure a reachable TURN/TLS server when direct UDP is blocked." + details
    );
  };
  if (pc.iceGatheringState === "complete") {
    const candidateCount = candidatesInSdp();
    if (!candidateCount) throw noCandidatesError();
    return { complete: true, timedOut: false, partial: false, candidateCount };
  }

  return new Promise((resolve, reject) => {
    let settled = false;
    let eventCandidateCount = 0;
    let partialTimer = null;
    const cleanup = () => {
      clearTimeout(timer);
      if (partialTimer !== null) clearTimeout(partialTimer);
      pc.removeEventListener("icecandidate", onCandidate);
      pc.removeEventListener("icecandidateerror", onCandidateError);
      pc.removeEventListener("icegatheringstatechange", onStateChange);
    };
    const finish = result => {
      if (settled) return;
      settled = true;
      cleanup();
      resolve(result);
    };
    const schedulePartialResult = () => {
      if (partialTimer !== null || candidateGraceMs < 0) return;
      partialTimer = setTimeout(() => {
        const candidateCount = Math.max(eventCandidateCount, candidatesInSdp());
        if (candidateCount > 0 && pc.iceGatheringState !== "complete") {
          finish({ complete: false, timedOut: false, partial: true, candidateCount });
        }
      }, candidateGraceMs);
    };
    const onCandidate = event => {
      if (!event.candidate) return;
      eventCandidateCount += 1;
      // A single usable candidate is enough to exchange an initial SDP. Do
      // not make users wait for a slow STUN server to exhaust the full timeout.
      // Later candidates continue to trickle into the refreshed SDP output.
      schedulePartialResult();
    };
    const onCandidateError = event => {
      if (iceErrors.length >= 8) return;
      iceErrors.push({
        code: Number.isFinite(event.errorCode) ? event.errorCode : "unknown",
        server: safeServerLabel(event.url),
        text: String(event.errorText || "").replace(/[\r\n\t]+/g, " ").slice(0, 160)
      });
    };
    const onStateChange = () => {
      if (pc.iceGatheringState === "complete") {
        const candidateCount = Math.max(eventCandidateCount, candidatesInSdp());
        if (!candidateCount) {
          if (!settled) { settled = true; cleanup(); reject(noCandidatesError()); }
          return;
        }
        finish({ complete: true, timedOut: false, partial: false, candidateCount });
      }
    };
    const timer = setTimeout(() => {
      const candidateCount = Math.max(eventCandidateCount, candidatesInSdp());
      if (pc.iceGatheringState === "complete" && candidateCount > 0) {
        finish({ complete: true, timedOut: false, partial: false, candidateCount });
      } else if (candidateCount > 0) {
        finish({ complete: false, timedOut: true, partial: true, candidateCount });
      } else {
        settled = true;
        cleanup();
        reject(noCandidatesError());
      }
    }, timeoutMs);

    pc.addEventListener("icecandidate", onCandidate);
    pc.addEventListener("icecandidateerror", onCandidateError);
    pc.addEventListener("icegatheringstatechange", onStateChange);
    // Existing SDP candidates can predate listener registration (for example,
    // when the caller creates an offer before invoking this helper).
    if (candidatesInSdp() > 0) schedulePartialResult();
    // Close the race where gathering completed between the initial check and
    // listener registration.
    onStateChange();
  });
}
