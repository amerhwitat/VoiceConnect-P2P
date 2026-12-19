import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const html = fs.readFileSync(path.join(root, "index.html"), "utf8");
const app = fs.readFileSync(path.join(root, "app.js"), "utf8");

test("outgoing camera filters are explicitly opt-in", () => {
  assert.match(html, /id="applyVideoFilterToOutgoing" type="checkbox"/);
  assert.match(app, /\$\("applyVideoFilterToOutgoing"\)\?\.checked/);
  assert.match(app, /addEventListener\("change", async \(\) => \{/);
});

test("outgoing filter pipeline captures a processed canvas track", () => {
  assert.ok(app.includes("nextCanvas.captureStream(fps)"));
  assert.ok(app.includes("nextContext.filter = selectedVideoFilter()"));
  assert.ok(app.includes("nextContext.drawImage(video, 0, 0, nextCanvas.width, nextCanvas.height)"));
  assert.ok(app.includes("requestAnimationFrame(draw)"));
});

test("camera filter track is used by direct and room peer senders", () => {
  assert.ok(app.includes("activeCameraTrack()"));
  assert.ok(app.includes("await sender.replaceTrack(nextTrack)"));
  assert.ok(app.includes("pc.addTrack(outboundVideoTrack, screenStream || localStream)"));
});

test("screen sharing remains a separate, user-selected capture path", () => {
  assert.ok(app.includes("navigator.mediaDevices.getDisplayMedia"));
  assert.ok(app.includes("screenStream.getVideoTracks()"));
  assert.ok(app.includes("sender.replaceTrack(track)"));
  assert.ok(app.includes("const cameraTrack = activeCameraTrack()"));
});

test("filter changes retain the local preview path and lifecycle cleanup", () => {
  assert.ok(app.includes("applyDisplayVideoEffect"));
  assert.ok(app.includes("window.addEventListener(\"pagehide\""));
  assert.ok(app.includes("cancelAnimationFrame(outgoingFilterFrame)"));
});

test("audio presets use Web Audio processing and retain browser capture enhancements", () => {
  assert.ok(html.includes('id="audioEffect"'));
  assert.ok(app.includes("new AudioContextType()"));
  assert.ok(app.includes("createMediaStreamDestination()"));
  for (const preset of ["voice-clarity", "warm", "telephone", "broadcast"]) assert.ok(app.includes('effect === "' + preset + '"'));
  for (const preference of ["echoCancellation", "noiseSuppression", "autoGainControl"]) assert.ok(app.includes(preference));
});

test("desktop sharing forwards available system audio separately from microphone audio", () => {
  assert.ok(app.includes('getDisplayMedia({ video: { frameRate: { ideal: 15, max: 30 } }, audio: true })'));
  assert.ok(app.includes("screenStream.getAudioTracks()"));
  assert.ok(app.includes("old.getAudioTracks().includes(sender.track)"));
  assert.ok(app.includes("Sharing screen with system audio"));
});

test("remote tracks from camera, screen and system audio are aggregated instead of overwriting one another", () => {
  assert.ok(app.includes("record.remoteStream = new MediaStream()"));
  assert.ok(app.includes("directRemoteStream = new MediaStream()"));
  assert.ok(app.includes("record.remoteStream.addTrack(event.track)"));
});
