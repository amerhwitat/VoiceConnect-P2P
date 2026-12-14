import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { readStoredJson } from "../storage.js";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");

test("profile storage falls back safely when JSON is malformed", () => {
  const storage = { getItem: () => "{broken-json" };
  const fallback = {};
  assert.equal(readStoredJson(storage, "vc-profile", fallback), fallback);
});

test("profile storage returns parsed profile data", () => {
  const storage = { getItem: () => JSON.stringify({ nickname: "Tester" }) };
  assert.deepEqual(readStoredJson(storage, "vc-profile", {}), { nickname: "Tester" });
});

test("connect panels cannot sit above and intercept controls in later sections", () => {
  const css = fs.readFileSync(path.join(root, "styles.css"), "utf8");
  const rules = [...css.matchAll(/\.connect\s*\{([^}]*)\}/g)].map(match => match[1]);
  assert.ok(rules.length > 0, "connect panel styles should exist");
  for (const declarations of rules) {
    assert.doesNotMatch(declarations, /position\s*:\s*sticky/i);
    assert.doesNotMatch(declarations, /z-index\s*:\s*[1-9]/i);
  }
});

test("studio navigation links resolve to existing workspace sections", () => {
  const html = fs.readFileSync(path.join(root, "index.html"), "utf8");
  const anchors = [...html.matchAll(/href="#([^"]+)"/g)].map(match => match[1]);
  const ids = new Set([...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]));
  assert.ok(anchors.length >= 8, "all primary studio sections should be navigable");
  assert.ok(anchors.includes("aboutWorkspace"));
  assert.deepEqual(anchors.filter(id => !ids.has(id)), []);
});

test("studio navigation supports keyboard focus and reduced-motion preferences", () => {
  const css = fs.readFileSync(path.join(root, "styles.css"), "utf8");
  assert.ok(css.includes(".studio-nav a:focus-visible"));
  assert.ok(css.includes("prefers-reduced-motion:reduce"));
});

test("desktop workspace follows the dark cyan reference layout", () => {
  const css = fs.readFileSync(path.join(root, "styles.css"), "utf8");
  assert.ok(css.includes("@media (min-width: 1240px)"));
  assert.ok(css.includes("grid-template-columns: 230px"));
  assert.ok(css.includes("#profileWorkspace { grid-column: 1"));
  assert.ok(css.includes("#chatWorkspace { grid-column: 3"));
  assert.ok(css.includes("#networkWorkspace { grid-column: 4"));
  assert.ok(css.includes("flex-direction: column"));
});

test("signaling and room media have bounded reconnect and ICE restart recovery", () => {
  const app = fs.readFileSync(path.join(root, "app.js"), "utf8");
  const server = fs.readFileSync(path.join(root, "server.js"), "utf8");
  assert.ok(app.includes("scheduleSignalingReconnect"));
  assert.ok(app.includes("reconnectAttempts"));
  assert.ok(app.includes("sendPeerOffer(id, pc, { iceRestart: true })"));
  assert.ok(app.includes("pc.getStats()"));
  assert.ok(app.includes("refreshServerIceConfiguration"));
  assert.ok(app.includes("directPeerConnection.setConfiguration(rtcConfig)"));
  assert.ok(app.includes('value==="relay"?"relay":"all"'));
  assert.ok(app.includes("serverIceServers"));
  assert.ok(app.includes("setLocalDescription({type:\"rollback\"})"));
  assert.ok(server.includes("HEARTBEAT_INTERVAL_MS"));
  assert.ok(server.includes("ws.ping()"));
  assert.ok(server.includes("MAX_SOCKET_BUFFER_BYTES"));
});

test("peer directory search is handled by the server and federation is opt-in", () => {
  const app = fs.readFileSync(path.join(root, "app.js"), "utf8");
  const server = fs.readFileSync(path.join(root, "server.js"), "utf8");
  const federation = fs.readFileSync(path.join(root, "discovery", "federation.js"), "utf8");
  assert.ok(app.includes('send({type:"directory-search",query})'));
  assert.ok(server.includes('msg.type === "directory-search"'));
  assert.ok(server.includes('requestUrl.pathname === "/api/federation/peers"'));
  assert.ok(federation.includes('url.protocol !== "https:"'));
  assert.ok(federation.includes('Authorization: "Bearer " + token'));
});


test("desktop deep link protocol is registered", async () => {
  const source = fs.readFileSync(path.join(root, "electron-main.cjs"), "utf8");
  assert.ok(source.includes('setAsDefaultProtocolClient("voiceconnect-p2p")'));
  assert.ok(source.includes('new URL(url).protocol !== "voiceconnect-p2p:"'));
});


test("Arabic and English chat content uses automatic text direction", () => {
  const html = fs.readFileSync(path.join(root, "index.html"), "utf8");
  const app = fs.readFileSync(path.join(root, "app.js"), "utf8");
  assert.match(html, /id="chatInput"[^>]*dir="auto"/);
  assert.match(html, /id="nickname"[^>]*dir="auto"/);
  assert.ok(app.includes('body.dir="auto"'));
  assert.ok(app.includes('who.dir="auto"'));
});
test("media workspace exposes capture quality, audio enhancements and honest local display filters", () => {
  const html = fs.readFileSync(path.join(root, "index.html"), "utf8");
  const app = fs.readFileSync(path.join(root, "app.js"), "utf8");
  for (const id of ["videoResolution", "videoFrameRate", "videoEffect", "echoCancellation", "noiseSuppression", "autoGainControl"]) {
    assert.ok(html.includes(`id="${id}"`), `missing media control: ${id}`);
  }
  assert.ok(app.includes("echoCancellation:$(\"echoCancellation\")?.checked!==false"));
  assert.ok(app.includes("noiseSuppression:$(\"noiseSuppression\")?.checked!==false"));
  assert.ok(app.includes("autoGainControl:$(\"autoGainControl\")?.checked!==false"));
  assert.ok(app.includes("applyDisplayVideoEffect"));
  assert.ok(html.includes("they are not encoded into outgoing video"));
});

test("Electron desktop sharing uses an explicit consent-gated native source picker", () => {
  const main = fs.readFileSync(path.join(root, "electron-main.cjs"), "utf8");
  const pkg = JSON.parse(fs.readFileSync(path.join(root, "package.json"), "utf8"));
  assert.ok(main.includes("setDisplayMediaRequestHandler"));
  assert.ok(main.includes("desktopCapturer.getSources"));
  assert.ok(main.includes('granted.has("screen")'));
  assert.ok(main.includes('callback(null)'));
  assert.ok(main.includes("useSystemPicker: true"));
  assert.ok(pkg.build.mac.extendInfo.NSAudioCaptureUsageDescription);
});

test("system audio is requested only when supported by the desktop host", () => {
  const main = fs.readFileSync(path.join(root, "electron-main.cjs"), "utf8");
  assert.ok(main.includes("supportsSystemAudioLoopback"));
  assert.ok(main.includes('process.platform === "win32"'));
  assert.ok(main.includes("macOS 14.2+"));
  assert.ok(main.includes('streams.audio = "loopback"'));
});

test("direct screen-audio renegotiation waits for a stable signaling state", () => {
  const app = fs.readFileSync(path.join(root, "app.js"), "utf8");
  assert.ok(app.includes("directRenegotiationPending"));
  assert.ok(app.includes('addEventListener("signalingstatechange", retry)'));
  assert.ok(app.includes('removeEventListener("signalingstatechange", retry)'));
});

test("workspace navigation and media actions use the shared accessible SVG icon sprite", () => {
  const html = fs.readFileSync(path.join(root, "index.html"), "utf8");
  const sprite = fs.readFileSync(path.resolve(root, "../../assets/brand/ui-icons.svg"), "utf8");
  assert.ok(html.includes('class="brand-mark"'));
  for (const symbol of ["video", "users", "shield", "camera", "chat", "settings", "help", "call-end", "mic", "screen"]) {
    assert.ok(sprite.includes(`id="${symbol}"`), `missing shared icon symbol: ${symbol}`);
    assert.ok(html.includes(`ui-icons.svg#${symbol}`), `missing UI icon use: ${symbol}`);
  }
});
