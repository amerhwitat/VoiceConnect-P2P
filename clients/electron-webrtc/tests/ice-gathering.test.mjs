import test from "node:test";
import assert from "node:assert/strict";
import { waitForIceGathering } from "../ice-gathering.js";

class FakePeerConnection extends EventTarget {
  constructor() {
    super();
    this.iceGatheringState = "gathering";
    this.localDescription = { sdp: "" };
  }
  complete() {
    this.iceGatheringState = "complete";
    this.dispatchEvent(new Event("icegatheringstatechange"));
  }
  addCandidate() {
    this.localDescription.sdp += "a=candidate:1 1 UDP 1 192.0.2.1 5000 typ host\r\n";
    const event = new Event("icecandidate");
    Object.defineProperty(event, "candidate", { value: { candidate: "candidate:1 1 UDP 1 192.0.2.1 5000 typ host" } });
    this.dispatchEvent(event);
  }
}

test("returns immediately when gathering already completed", async () => {
  const pc = new FakePeerConnection();
  pc.addCandidate();
  pc.complete();
  assert.deepEqual(await waitForIceGathering(pc), { complete: true, timedOut: false, partial: false, candidateCount: 1 });
});

test("waits for gathering completion and counts candidates", async () => {
  const pc = new FakePeerConnection();
  const result = waitForIceGathering(pc, { timeoutMs: 100 });
  pc.addCandidate();
  pc.complete();
  assert.deepEqual(await result, { complete: true, timedOut: false, partial: false, candidateCount: 1 });
});

test("returns a usable partial description when STUN gathering stalls but host candidates exist", async () => {
  const pc = new FakePeerConnection();
  pc.addCandidate();
  const result = await waitForIceGathering(pc, { timeoutMs: 100, candidateGraceMs: 5 });
  assert.deepEqual(result, { complete: false, timedOut: false, partial: true, candidateCount: 1 });
});

test("fails with actionable network guidance when no candidates can be gathered", async () => {
  const pc = new FakePeerConnection();
  await assert.rejects(waitForIceGathering(pc, { timeoutMs: 5 }), /could not gather any usable network candidates.*UDP egress/i);
});

test("rejects a completed gathering cycle with no usable candidates", async () => {
  const pc = new FakePeerConnection();
  pc.complete();
  await assert.rejects(waitForIceGathering(pc), /could not gather any usable network candidates/i);
});

test("does not wait for the full deadline after a usable candidate arrives", async () => {
  const pc = new FakePeerConnection();
  const started = Date.now();
  const resultPromise = waitForIceGathering(pc, { timeoutMs: 500, candidateGraceMs: 5 });
  pc.addCandidate();
  const result = await resultPromise;
  assert.equal(Date.now() - started < 250, true);
  assert.deepEqual(result, { complete: false, timedOut: false, partial: true, candidateCount: 1 });
});

test("includes browser ICE server diagnostics when gathering produces no candidates", async () => {
  const pc = new FakePeerConnection();
  const pending = waitForIceGathering(pc, { timeoutMs: 10 });
  const event = new Event("icecandidateerror");
  Object.defineProperties(event, {
    errorCode: { value: 701 },
    errorText: { value: "STUN host lookup received an error." },
    url: { value: "stun:stun.example.test:3478?token=must-not-leak" }
  });
  pc.dispatchEvent(event);
  await assert.rejects(pending, error => {
    assert.match(error.message, /\[701\].*stun:stun.example.test:3478/i);
    assert.match(error.message, /STUN host lookup/);
    assert.equal(error.message.includes("must-not-leak"), false);
    return true;
  });
});

test("removes ICE error listeners after a successful gather", async () => {
  const pc = new FakePeerConnection();
  const pending = waitForIceGathering(pc, { timeoutMs: 100 });
  pc.addCandidate();
  pc.complete();
  await pending;
  const event = new Event("icecandidateerror");
  Object.defineProperty(event, "errorText", { value: "late error" });
  pc.dispatchEvent(event);
});
