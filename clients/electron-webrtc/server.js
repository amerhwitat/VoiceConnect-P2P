import http from "node:http";
import { readFile, writeFile, mkdir } from "node:fs/promises";
import { extname, join, normalize, dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { createHmac, randomUUID, timingSafeEqual } from "node:crypto";
import { WebSocketServer, WebSocket } from "ws";
import { createRateLimiter } from "./rate-limit.js";
import { normalizeFederationHubs, searchFederatedPeers } from "./discovery/federation.js";

const root = fileURLToPath(new URL(".", import.meta.url));
const port = Number(process.env.PORT || 8787);
const rooms = new Map();
const registryPath = process.env.VOICECONNECT_REGISTRY || join(root, "data", "peers.json");
const trustProxy = process.env.TRUST_PROXY === "1";
const authSecret = process.env.VOICECONNECT_AUTH_SECRET || "";
const adminSecret = process.env.VOICECONNECT_ADMIN_SECRET || "";
const allowedOrigins = new Set((process.env.ALLOWED_ORIGINS || "").split(",").map(x => x.trim()).filter(Boolean));
const rateAllowed = createRateLimiter({ maxKeys: 10000, cleanupEvery: 256 });
const MAX_ACTIVE_ROOMS = 256;
const MAX_ACTIVE_WEBSOCKETS = 1000;
const production = process.env.NODE_ENV === "production";
const federationToken = process.env.VOICECONNECT_FEDERATION_TOKEN || "";
const federationHubs = normalizeFederationHubs(process.env.VOICECONNECT_FEDERATION_HUBS || "");
if (production && federationHubs.length && federationToken.length < 32) throw new Error("Federated discovery requires VOICECONNECT_FEDERATION_TOKEN (32+ chars).");
const HEARTBEAT_INTERVAL_MS = 25000;
const MAX_SOCKET_BUFFER_BYTES = 512 * 1024;

// Browser module scripts send Origin even for same-origin assets. Keep the
// configured production allowlist, while allowing the exact local origin for
// desktop/dev builds. Do not trust arbitrary origins or forwarded host values.
export function isAllowedRequestOrigin(req, origin, options = {}) {
  if (!origin) return true;
  const origins = options.allowedOrigins || allowedOrigins;
  const isProduction = options.production ?? production;
  if (origins.has(origin)) return true;
  if (isProduction) return false;
  try {
    const url = new URL(origin);
    const hostname = url.hostname.toLowerCase();
    // Only the explicit loopback names used by the packaged desktop app are
    // eligible for local-mode bypass. Exact Host matching alone is vulnerable
    // to DNS-rebinding origins that resolve an attacker-controlled name to loopback.
    if (!["localhost", "127.0.0.1", "[::1]", "::1"].includes(hostname)) return false;
    const protocol = req.socket?.encrypted ? "https:" : "http:";
    return url.origin === protocol + "//" + req.headers.host;
  } catch {
    return false;
  }
}
if (production && authSecret.length < 32) throw new Error("Production requires VOICECONNECT_AUTH_SECRET (32+ chars).");
if (production && allowedOrigins.size === 0) throw new Error("Production requires ALLOWED_ORIGINS.");
if (production && (!process.env.TURN_URL || !process.env.TURN_SHARED_SECRET || process.env.TURN_SHARED_SECRET.length < 32)) throw new Error("Production requires TURN_URL and TURN_SHARED_SECRET (32+ chars).");
if (production && !buildIceServerConfig().turnConfigured) throw new Error("Production TURN_URL must contain at least one valid turn: or turns: URL.");
function signInvite(room, expires, nonce) {
  const payload = Buffer.from(JSON.stringify({ room, exp: expires, nonce })).toString("base64url");
  return payload + "." + createHmac("sha256", authSecret).update(payload).digest("base64url");
}
function verifyInvite(token, room) {
  if (!authSecret) return !production;
  if (typeof token !== "string" || token.length > 2048) return false;
  const [payload, signature, extra] = token.split(".");
  if (!payload || !signature || extra) return false;
  const expected = createHmac("sha256", authSecret).update(payload).digest();
  const actual = Buffer.from(signature, "base64url");
  if (actual.length !== expected.length || !timingSafeEqual(actual, expected)) return false;
  try { const data = JSON.parse(Buffer.from(payload, "base64url").toString("utf8")); return data.room === room && Number.isInteger(data.exp) && data.exp > Math.floor(Date.now()/1000); } catch { return false; }
}
const mime = { ".html": "text/html; charset=utf-8", ".css": "text/css; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".json": "application/json; charset=utf-8", ".svg": "image/svg+xml" };
let registry = { version: 1, peers: [] };
let persistQueue = Promise.resolve();
let privacyMigrationPending = false;
try {
  const parsed = JSON.parse(await readFile(registryPath, "utf8"));
  if (parsed?.version === 1 && Array.isArray(parsed.peers)) {
    registry = {
      version: 1,
      peers: parsed.peers.map(peer => {
        if (peer && typeof peer === "object" && Object.hasOwn(peer, "observedIp") && peer.addressShared !== true) privacyMigrationPending = true;
        return sanitizePersistedPeer(peer);
      }).filter(Boolean)
    };
  }
} catch { /* first run: create registry on first consented profile */ }

function persistRegistry() {
  persistQueue = persistQueue.then(async () => {
    await mkdir(dirname(registryPath), { recursive: true });
    const temp = registryPath + ".tmp";
    await writeFile(temp, JSON.stringify(registry, null, 2), { mode: 0o600 });
    const { rename } = await import("node:fs/promises");
    await rename(temp, registryPath);
  });
  return persistQueue;
}
if (privacyMigrationPending) {
  persistRegistry().then(() => {
    console.log("VoiceConnect privacy migration: removed legacy persisted peer IP fields.");
  }).catch(() => {
    console.error("VoiceConnect privacy migration failed; legacy peer registry data requires operator attention.");
  });
}
function observedIp(req) {
  if (trustProxy) {
    const forwarded = req.headers["x-forwarded-for"];
    if (typeof forwarded === "string" && forwarded.length < 512) return forwarded.split(",")[0].trim();
  }
  return req.socket.remoteAddress || "unknown";
}
const server = http.createServer(async (req, res) => {
  try {
    const origin = req.headers.origin;
    if (!isAllowedRequestOrigin(req, origin)) { res.writeHead(403); res.end("Origin not allowed"); return; }
    const clientIp = observedIp(req);
    if (!rateAllowed("http:" + clientIp, 120)) { res.writeHead(429, { "Retry-After": "60" }); res.end("Rate limit exceeded"); return; }
    const requestUrl = new URL(req.url, "http://localhost");
    if (requestUrl.pathname === "/api/health" && req.method === "GET") {
      res.writeHead(200, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store" });
      res.end(JSON.stringify({ ok: true, service: "voiceconnect-signaling", rooms: rooms.size, turnConfigured: Boolean(process.env.TURN_URL && process.env.TURN_SHARED_SECRET), federationHubs: federationHubs.length }));
      return;
    }
    if (requestUrl.pathname === "/api/federation/peers" && req.method === "GET") {
      const supplied = req.headers.authorization?.startsWith("Bearer ") ? req.headers.authorization.slice(7) : "";
      const expectedBytes = Buffer.from(federationToken);
      const suppliedBytes = Buffer.from(supplied);
      if (!federationToken || expectedBytes.length !== suppliedBytes.length || !timingSafeEqual(expectedBytes, suppliedBytes)) {
        res.writeHead(401, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store" });
        res.end(JSON.stringify({ error: "Unauthorized federation hub" }));
        return;
      }
      if (!rateAllowed("federation-api:" + clientIp, 30, 60000)) {
        res.writeHead(429, { "Retry-After": "60", "Cache-Control": "no-store" });
        res.end(JSON.stringify({ error: "Federation rate limit exceeded" }));
        return;
      }
      const query = String(requestUrl.searchParams.get("query") || "").trim().slice(0, 64);
      const peers = query.length >= 3 ? searchRegistryPeers(registry.peers, query, 50) : [];
      res.writeHead(200, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store" });
      res.end(JSON.stringify({ peers, serverScoped: true }));
      return;
    }
    if (requestUrl.pathname === "/api/invitations" && req.method === "POST") {
      if (!authSecret || !adminSecret || req.headers.authorization !== "Bearer " + adminSecret) { res.writeHead(401); res.end("Unauthorized"); return; }
      let body = "";
      for await (const chunk of req) { body += chunk; if (body.length > 4096) { res.writeHead(413); res.end("Too large"); return; } }
      const input = JSON.parse(body || "{}"), room = String(input.room || "");
      if (!/^[a-zA-Z0-9_-]{3,64}$/.test(room)) { res.writeHead(400); res.end("Invalid room"); return; }
      const ttl = Math.min(86400, Math.max(60, Number(input.ttlSeconds) || 3600));
      const token = signInvite(room, Math.floor(Date.now()/1000) + ttl, randomUUID());
      res.writeHead(201, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store" });
      res.end(JSON.stringify({ room, token, expiresInSeconds: ttl })); return;
    }
    if (requestUrl.pathname === "/api/ice-servers" && req.method === "GET") {
      const config = buildIceServerConfig();
      res.writeHead(200, { "Content-Type": "application/json; charset=utf-8", "Cache-Control": "no-store" });
      res.end(JSON.stringify(config));
      return;
    }
    const pathname = decodeURIComponent(new URL(req.url, "http://localhost").pathname);
    const requested = pathname === "/" ? "/index.html" : pathname;
    const file = normalize(join(root, requested));
    if (!file.startsWith(root)) throw new Error("Invalid path");
    const data = await readFile(file);
    res.writeHead(200, { "Content-Type": mime[extname(file)] || "application/octet-stream", "X-Content-Type-Options": "nosniff", "Referrer-Policy": "no-referrer", "Cache-Control": "no-store" });
    res.end(data);
  } catch {
    res.writeHead(404, { "Content-Type": "text/plain; charset=utf-8" });
    res.end("Not found");
  }
});
const wss = new WebSocketServer({ noServer: true, maxPayload: 256 * 1024 });
const heartbeatTimer = setInterval(() => {
  for (const ws of wss.clients) {
    if (ws.isAlive === false) { ws.terminate(); continue; }
    ws.isAlive = false;
    try { ws.ping(); } catch { ws.terminate(); }
  }
}, HEARTBEAT_INTERVAL_MS);
heartbeatTimer.unref?.();
server.on("upgrade", (req, socket, head) => {
  const origin = req.headers.origin, ip = observedIp(req);
  if ((production && !origin) || !isAllowedRequestOrigin(req, origin)) { socket.write("HTTP/1.1 403 Forbidden\r\n\r\n"); socket.destroy(); return; }
  if (wss.clients.size >= MAX_ACTIVE_WEBSOCKETS || !rateAllowed("ws:" + ip, 20, 60000)) { socket.write("HTTP/1.1 429 Too Many Requests\r\nRetry-After: 60\r\n\r\n"); socket.destroy(); return; }
  if (new URL(req.url, "http://localhost").pathname !== "/signal") { socket.destroy(); return; }
  wss.handleUpgrade(req, socket, head, ws => wss.emit("connection", ws, req));
});
function send(ws, message) {
  if (ws.readyState !== WebSocket.OPEN) return false;
  if (ws.bufferedAmount > MAX_SOCKET_BUFFER_BYTES) {
    ws.close(1013, "Signaling consumer is too slow");
    return false;
  }
  try { ws.send(JSON.stringify(message)); return true; }
  catch { return false; }
}
export function sanitizePersistedPeer(peer) {
  if (!peer || typeof peer !== "object" || Array.isArray(peer)) return null;
  const { observedIp, ...privacySafePeer } = peer;
  const addressShared = peer.addressShared === true && typeof observedIp === "string" && observedIp.length <= 128;
  return { ...privacySafePeer, addressShared, ...(addressShared ? { observedIp } : {}) };
}
export function buildRegistryEntry({ peerId, userGuid, nickname, avatar, observedIp, shareAddress, firstSeen, lastSeen }) {
  return {
    peerId,
    userGuid,
    nickname,
    avatar,
    addressShared: shareAddress === true && typeof observedIp === "string" && observedIp.length <= 128,
    ...(shareAddress === true && typeof observedIp === "string" && observedIp.length <= 128 ? { observedIp } : {}),
    firstSeen,
    lastSeen
  };
}
export function removeRegistryPeer(peers, userGuid) {
  if (!Array.isArray(peers) || !userGuid) return Array.isArray(peers) ? peers : [];
  return peers.filter(peer => peer?.userGuid !== userGuid);
}

export function searchRegistryPeers(peers, query, limit = 25) {
  const needle = String(query || "").trim().toLocaleLowerCase();
  if (needle.length < 3 || !Array.isArray(peers)) return [];
  const max = Math.max(1, Math.min(50, Number(limit) || 25));
  return peers.filter(peer =>
    String(peer.nickname || "").toLocaleLowerCase().includes(needle) ||
    String(peer.userGuid || "").toLocaleLowerCase().includes(needle)
  ).slice(0, max).map(peer => ({
    peerId: String(peer.peerId || ""),
    userGuid: String(peer.userGuid || ""),
    nickname: String(peer.nickname || "Peer"),
    avatar: String(peer.avatar || ""),
    addressShared: peer.addressShared === true && typeof peer.observedIp === "string",
    ...(peer.addressShared === true && typeof peer.observedIp === "string" ? { observedIp: peer.observedIp } : {}),
    lastSeen: String(peer.lastSeen || "")
  }));
}

export function buildIceServerConfig(env = process.env, options = {}) {
  const now = Number.isFinite(options.now) ? options.now : Date.now();
  const makeId = typeof options.makeId === "function" ? options.makeId : randomUUID;
  const configuredStun = String(env.STUN_URL || "stun:stun.l.google.com:19302,stun:stun.cloudflare.com:3478")
    .split(",").map(value => value.trim()).filter(value => /^stuns?:[^\s,]+$/i.test(value));
  const iceServers = (configuredStun.length ? configuredStun : [
    "stun:stun.l.google.com:19302",
    "stun:stun.cloudflare.com:3478"
  ]).map(url => ({ urls: url }));
  const turnUrls = String(env.TURN_URL || "").split(",").map(value => value.trim())
    .filter(value => /^turns?:[^\s,]+$/i.test(value));
  const turnSecret = typeof env.TURN_SHARED_SECRET === "string" ? env.TURN_SHARED_SECRET : "";
  if (turnUrls.length && turnSecret.length >= 32) {
    const expiry = Math.floor(now / 1000) + 3600;
    const username = `${expiry}:${makeId()}`;
    const credential = createHmac("sha1", turnSecret).update(username).digest("base64");
    iceServers.push({ urls: turnUrls, username, credential });
  }
  return { iceServers, turnConfigured: turnUrls.length > 0 && turnSecret.length >= 32, credentialTtlSeconds: 3600 };
}

function profileFor(ws) {
  return { peerId: ws.id, userGuid: ws.profile?.userGuid || ws.id, nickname: ws.profile?.nickname || "Guest", avatar: ws.profile?.avatar || "", addressShared: Boolean(ws.shareAddress), ...(ws.shareAddress && ws.ip ? { observedIp: ws.ip } : {}) };
}
function leave(ws) {
  const room = rooms.get(ws.room);
  if (!room) return;
  room.delete(ws.id);
  for (const peer of room.values()) send(peer, { type: "peer-left", peerId: ws.id });
  if (!room.size) rooms.delete(ws.room);
  ws.room = null;
}
wss.on("connection", (ws, req) => {
  ws.id = randomUUID();
  ws.isAlive = true;
  ws.on("pong", () => { ws.isAlive = true; });
  ws.room = null;
  ws.ip = observedIp(req);
  ws.profile = { userGuid: ws.id, nickname: "Guest", avatar: "" };
  send(ws, { type: "welcome", peerId: ws.id });
  ws.on("message", async (raw) => {
    let msg;
    try { msg = JSON.parse(raw.toString()); } catch { return send(ws, { type: "error", message: "Invalid JSON" }); }
    if (msg.type === "join") {
      const roomName = String(msg.room || "").trim().slice(0, 64);
      if (!/^[a-zA-Z0-9_-]{3,64}$/.test(roomName)) return send(ws, { type: "error", message: "Room must be 3–64 letters, numbers, _ or -" });
      if (!rateAllowed("join:" + ws.ip, 10, 60000)) return send(ws, { type: "error", message: "Too many join attempts" });
      if (!verifyInvite(msg.inviteToken, roomName)) return send(ws, { type: "error", message: "A valid, unexpired room invitation is required" });
      if (!rooms.has(roomName) && rooms.size >= MAX_ACTIVE_ROOMS) return send(ws, { type: "error", message: "Server room capacity reached; try again later" });
      const existingRoom = rooms.get(roomName);
      if (existingRoom && existingRoom.size >= 8 && !existingRoom.has(ws.id)) return send(ws, { type: "error", message: "Room is full (maximum 8 peers)" });
      leave(ws);
      const room = rooms.get(roomName) || new Map();
      ws.room = roomName;
      const existing = [...room.values()].map(profileFor);
      room.set(ws.id, ws);
      rooms.set(roomName, room);
      send(ws, { type: "joined", room: roomName, peers: existing });
      for (const peer of room.values()) if (peer !== ws) send(peer, { type: "peer-joined", peer: profileFor(ws) });
      return;
    }
    if (msg.type === "profile" && ws.room) {
      if (!rateAllowed("profile:" + ws.id, 10, 60000)) return send(ws, { type: "error", message: "Profile update rate limit exceeded" });
      const nickname = String(msg.nickname || "Guest").trim().replace(/[<>\u0000-\u001f]/g, "").slice(0, 32) || "Guest";
      const avatar = typeof msg.avatar === "string" && (msg.avatar.length < 160000 && (/^https:\/\//i.test(msg.avatar) || /^data:image\/(png|jpeg|webp|gif);base64,/i.test(msg.avatar))) ? msg.avatar : "";
      const suppliedGuid = typeof msg.userGuid === "string" && /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.test(msg.userGuid) ? msg.userGuid.toLowerCase() : ws.id;
      ws.profile = { userGuid: suppliedGuid, nickname, avatar };
      ws.shareAddress = msg.shareAddress === true;
      const consent = msg.saveLocally === true;
      if (consent) {
        const now = new Date().toISOString();
        const previous = registry.peers.find(p => p.userGuid === suppliedGuid);
        const entry = buildRegistryEntry({ peerId: ws.id, userGuid: suppliedGuid, nickname, avatar, observedIp: ws.ip, shareAddress: ws.shareAddress, firstSeen: previous?.firstSeen || now, lastSeen: now });
        registry.peers = [entry, ...registry.peers.filter(p => p.userGuid !== suppliedGuid)].slice(0, 500);
        try { await persistRegistry(); send(ws, { type: "profile-saved", saved: true }); }
        catch (err) { send(ws, { type: "error", message: "Could not save local peer registry: " + err.message }); }
      } else {
        const before = registry.peers.length;
        registry.peers = removeRegistryPeer(registry.peers, suppliedGuid);
        try {
          if (registry.peers.length !== before) await persistRegistry();
          send(ws, { type: "profile-saved", saved: false, removed: registry.peers.length !== before });
        } catch (err) {
          send(ws, { type: "error", message: "Could not remove saved directory profile: " + err.message });
        }
      }
      for (const peer of rooms.get(ws.room)?.values() || []) if (peer !== ws) send(peer, { type: "peer-profile", peer: { ...profileFor(ws), profileUpdated: true } });
      send(ws, { type: "peer-exchange", peers: [...(rooms.get(ws.room)?.values() || [])].filter(peer => peer !== ws).map(profileFor) });
      return;
    }
    if (msg.type === "peer-exchange" && ws.room) {
      if (!rateAllowed("pex:" + ws.id, 10, 60000)) return send(ws, { type: "error", message: "Peer exchange rate limit exceeded" });
      const peers = [...(rooms.get(ws.room)?.values() || [])].filter(peer => peer !== ws).map(profileFor);
      send(ws, { type: "peer-exchange", peers });
      return;
    }
    if (msg.type === "directory-search" && ws.room) {
      if (!rateAllowed("directory:" + ws.id, 10, 60000)) return send(ws, { type: "error", message: "Directory search rate limit exceeded" });
      const query = typeof msg.query === "string" ? msg.query.trim().slice(0, 64) : "";
      if (query.length < 3) return send(ws, { type: "directory-results", query, peers: [], reason: "Enter at least three characters." });
      const localPeers = searchRegistryPeers(registry.peers, query, 25);
      const remotePeers = await searchFederatedPeers(query, { hubs: federationHubs, token: federationToken, limit: 50 });
      const unique = new Map();
      for (const peer of [...localPeers, ...remotePeers]) {
        if (!unique.has(peer.userGuid)) unique.set(peer.userGuid, peer);
        if (unique.size >= 50) break;
      }
      send(ws, { type: "directory-results", query, peers: [...unique.values()], serverScoped: federationHubs.length === 0, federated: federationHubs.length > 0, hubCount: federationHubs.length });
      return;
    }
    if (msg.type === "chat" && ws.room) {
      if (!rateAllowed("chat:" + ws.id, 20, 10000)) return send(ws, { type: "error", message: "Chat rate limit exceeded" });
      const encrypted = msg.encrypted === true;
      const text = encrypted ? "" : (typeof msg.text === "string" ? msg.text.normalize("NFC").slice(0, 4000) : "");
      const ciphertext = encrypted && typeof msg.ciphertext === "string" && msg.ciphertext.length <= 12000 ? msg.ciphertext : "";
      const iv = encrypted && typeof msg.iv === "string" && msg.iv.length <= 64 ? msg.iv : "";
      if (encrypted ? (!ciphertext || !iv) : !text.trim()) return;
      const message = { id: randomUUID(), peerId: ws.id, userGuid: ws.profile.userGuid, nickname: ws.profile.nickname, avatar: ws.profile.avatar || "", text, timestamp: new Date().toISOString(), encrypted };
      if (encrypted) { message.ciphertext = ciphertext; message.iv = iv; }
      const packet = { type: "chat", message };
      for (const peer of rooms.get(ws.room)?.values() || []) send(peer, packet);
      return;
    }
    if (msg.type === "signal" && ws.room) {
      if (!rateAllowed("signal:" + ws.id, 120, 10000)) return send(ws, { type: "error", message: "Signaling rate limit exceeded" });
      const target = rooms.get(ws.room)?.get(String(msg.to || ""));
      if (!target) return send(ws, { type: "error", message: "Peer is no longer in this room" });
      const value = msg.payload;
      if (!value || typeof value !== "object" || Array.isArray(value)) return send(ws, { type: "error", message: "Invalid signaling payload" });
      const hasDescription = value.description && ["offer", "answer"].includes(value.description.type) && typeof value.description.sdp === "string" && value.description.sdp.length <= 32768;
      const hasCandidate = value.candidate && typeof value.candidate.candidate === "string" && value.candidate.candidate.length <= 4096;
      if (!hasDescription && !hasCandidate) return send(ws, { type: "error", message: "Unsupported signaling payload" });
      const payload = JSON.stringify(value);
      if (payload.length > 48 * 1024) return send(ws, { type: "error", message: "Signaling message too large" });
      if (!send(target, { type: "signal", from: ws.id, payload: JSON.parse(payload) })) {
        return send(ws, { type: "error", message: "Peer signaling queue is unavailable; retry after reconnecting." });
      }
      send(ws, { type: "signal-accepted", to: target.id });
    }
    if (msg.type === "leave") leave(ws);
  });
  ws.on("close", () => leave(ws));
  ws.on("error", () => leave(ws));
});
export function resolveListenHost(options = {}, env = process.env) {
  // Default to IPv4 for predictable LAN/firewall behavior. IPv6 is an explicit
  // deployment choice via HOST=:: or startServer({ host: "::" }).
  return options.host || env.HOST || "0.0.0.0";
}

export function startServer(options = {}) {
  const host = resolveListenHost(options);
  const listenPort = Number.isInteger(options.port) ? options.port : port;
  return new Promise((resolve, reject) => {
    const onError = (error) => {
      server.off("listening", onListening);
      reject(error);
    };
    const onListening = () => {
      server.off("error", onError);
      const address = server.address();
      const actualPort = typeof address === "object" && address ? address.port : listenPort;
      console.log(`VoiceConnect P2P listening on http://${host}:${actualPort}; registry: ${registryPath}`);
      resolve({ server, host, port: actualPort });
    };
    server.once("error", onError);
    server.once("listening", onListening);
    server.listen(listenPort, host);
  });
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) startServer();
