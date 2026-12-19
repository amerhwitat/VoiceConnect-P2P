import http from "node:http";
import { isIP } from "node:net";
import crypto from "node:crypto";
import { WebSocketServer, WebSocket } from "ws";

const ID = /^[A-Za-z0-9._-]{1,64}$/;
const SIGNAL_TYPES = new Set(["offer", "answer", "candidate", "renegotiate"]);
const CHM_SIGNAL_TYPES = new Set(["offer", "answer", "ice", "chat", "smart-model", "bye"]);
const MAX_ROOM_PEERS = 64;
const MAX_MESSAGES_PER_MINUTE = 60;

function equalSecret(actual, expected) {
  if (typeof actual !== "string" || !expected) return false;
  const a = Buffer.from(actual);
  const b = Buffer.from(expected);
  return a.length === b.length && crypto.timingSafeEqual(a, b);
}

async function readJsonBody(req, limit = 4096) {
  const chunks = [];
  let size = 0;
  for await (const chunk of req) {
    size += chunk.length;
    if (size > limit) throw new Error("request_too_large");
    chunks.push(chunk);
  }
  return JSON.parse(Buffer.concat(chunks).toString("utf8"));
}

function send(ws, value) {
  if (ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(value));
}

export function createRendezvousServer({ token, host = "0.0.0.0", port = 8080,
  turnSharedSecret = "", turnUrls = [], turnCredentialTtlSeconds = 600, allowedOrigins = [],
  signalingTicketTtlSeconds = 30 } = {}) {
  if (!token || Buffer.byteLength(token) < 32) {
    throw new Error("RENDEZVOUS_TOKEN must contain at least 32 bytes");
  }

  const rooms = new Map();
  const directoryRooms = new Map();
  const directoryPeers = new Map();
  const sockets = new Set();
  const signalingTickets = new Map();
  const signalPeers = new Map();
  const pendingSignals = new Map();
  const safeTurnUrls = Array.isArray(turnUrls) ? turnUrls.filter(url =>
    typeof url === "string" && /^(turn|turns):[^\s]+$/i.test(url)) : [];
  const turnTtl = Math.max(60, Math.min(3600, Number(turnCredentialTtlSeconds) || 600));
  const ticketTtl = Math.max(10, Math.min(60, Number(signalingTicketTtlSeconds) || 30));
  const corsOrigins = new Set(Array.isArray(allowedOrigins) ? allowedOrigins.filter(origin =>
    typeof origin === "string" && /^https:\/\/[^\s/]+$/.test(origin)) : []);
  const server = http.createServer(async (req, res) => {
    const origin = req.headers.origin;
    if (origin && corsOrigins.has(origin)) {
      res.setHeader("Access-Control-Allow-Origin", origin);
      res.setHeader("Vary", "Origin");
      res.setHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
      res.setHeader("Access-Control-Allow-Headers", "Authorization, Content-Type");
      res.setHeader("Access-Control-Max-Age", "600");
    }
    if (req.method === "OPTIONS") {
      if (!origin || !corsOrigins.has(origin)) {
        res.writeHead(403, { "cache-control": "no-store" });
        res.end();
        return;
      }
      res.writeHead(204, { "cache-control": "no-store" });
      res.end();
      return;
    }
    if (req.method === "GET" && req.url === "/healthz") {
      res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
      res.end(JSON.stringify({ status: "ok", rooms: rooms.size, connectedPeers: sockets.size }));
      return;
    }

    if (req.method === "GET" && req.url === "/v1/discovery/peers") {
      const authorization = req.headers.authorization ?? "";
      const supplied = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
      if (!equalSecret(supplied, token)) {
        res.writeHead(401, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "unauthorized" }));
        return;
      }
      const now = Date.now();
      for (const [peerId, peer] of directoryPeers.entries()) {
        if (peer.expiresAt <= now) directoryPeers.delete(peerId);
      }
      const peers = [...directoryPeers.values()]
        .map(peer => ({ peerId: peer.peerId, displayName: peer.displayName,
          ...(peer.endpoint ? { endpoint: peer.endpoint } : {}),
          ...(peer.shareLocation ? { latitude: peer.latitude, longitude: peer.longitude } : {}),
          lastSeenAt: peer.lastSeenAt, expiresAt: peer.expiresAt }))
        .sort((a, b) => a.peerId.localeCompare(b.peerId));
      res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
      res.end(JSON.stringify({ version: 1, peers }));
      return;
    }

    if (req.method === "GET" && req.url === "/v1/discovery/rooms") {
      const authorization = req.headers.authorization ?? "";
      const supplied = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
      if (!equalSecret(supplied, token)) {
        res.writeHead(401, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "unauthorized" }));
        return;
      }
      const now = Date.now();
      const directoryById = new Map();
      for (const [name, room] of rooms.entries()) {
        if (room.discoverable === true && room.size > 0) {
          directoryById.set(name, { room: name, peerCount: room.size, updatedAt: room.updatedAt ?? now });
        }
      }
      for (const [name, members] of directoryRooms.entries()) {
        for (const [clientId, expiresAt] of members.entries()) {
          if (expiresAt <= now) members.delete(clientId);
        }
        if (members.size === 0) { directoryRooms.delete(name); continue; }
        const current = directoryById.get(name);
        directoryById.set(name, {
          room: name,
          peerCount: Math.min(MAX_ROOM_PEERS, (current?.peerCount ?? 0) + members.size),
          updatedAt: now
        });
      }
      const directory = [...directoryById.values()].sort((a, b) => a.room.localeCompare(b.room));
      res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
      res.end(JSON.stringify({ version: 1, rooms: directory }));
      return;
    }


    if (req.method === "POST" && req.url === "/v1/discovery/peers") {
      const authorization = req.headers.authorization ?? "";
      const supplied = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
      if (!equalSecret(supplied, token)) {
        res.writeHead(401, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "unauthorized" }));
        return;
      }
      let body;
      try { body = await readJsonBody(req); }
      catch (error) {
        res.writeHead(error.message === "request_too_large" ? 413 : 400,
          { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: error.message === "request_too_large" ? "request_too_large" : "invalid_json" }));
        return;
      }
      if (!body || !ID.test(body.peerId ?? "") || body.peerId !== body.clientId ||
          typeof body.discoverable !== "boolean" ||
          (body.displayName !== undefined && (typeof body.displayName !== "string" || body.displayName.length > 128)) ||
          (body.shareLocation === true && (!Number.isFinite(body.latitude) || !Number.isFinite(body.longitude) ||
            body.latitude < -90 || body.latitude > 90 || body.longitude < -180 || body.longitude > 180))) {
        res.writeHead(400, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "invalid_peer_registration" }));
        return;
      }
      const now = Date.now();
      let expiresAt = 0;
      if (body.discoverable) {
        if (!directoryPeers.has(body.peerId) && directoryPeers.size >= 10000) {
          for (const [peerId, peer] of directoryPeers.entries()) if (peer.expiresAt <= now) directoryPeers.delete(peerId);
        }
        if (!directoryPeers.has(body.peerId) && directoryPeers.size >= 10000) {
          res.writeHead(429, { "content-type": "application/json", "cache-control": "no-store" });
          res.end(JSON.stringify({ error: "peer_directory_capacity" }));
          return;
        }
        expiresAt = now + 120000;
        directoryPeers.set(body.peerId, {
          peerId: body.peerId,
          displayName: (body.displayName || body.peerId).trim().slice(0, 128),
          // Observe the TCP source address; ignore forwarded headers so clients cannot
          // spoof another peer IP. This is disclosed only for opted-in directory entries.
          endpoint: isIP(req.socket.remoteAddress || "") === 6 && (req.socket.remoteAddress || "").startsWith("::ffff:")
            ? (req.socket.remoteAddress || "").slice(7) : (isIP(req.socket.remoteAddress || "") ? req.socket.remoteAddress : ""),
          shareLocation: body.shareLocation === true,
          latitude: body.shareLocation === true ? body.latitude : undefined,
          longitude: body.shareLocation === true ? body.longitude : undefined,
          lastSeenAt: now,
          expiresAt
        });
      } else {
        directoryPeers.delete(body.peerId);
      }
      res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
      res.end(JSON.stringify({ ok: true, peerId: body.peerId, expiresAt }));
      return;
    }

    if (req.method === "POST" && req.url === "/v1/discovery/rooms") {
      const authorization = req.headers.authorization ?? "";
      const supplied = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
      if (!equalSecret(supplied, token)) {
        res.writeHead(401, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "unauthorized" }));
        return;
      }
      let body;
      try { body = await readJsonBody(req); }
      catch (error) {
        res.writeHead(error.message === "request_too_large" ? 413 : 400,
          { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: error.message === "request_too_large" ? "request_too_large" : "invalid_json" }));
        return;
      }
      if (!body || !ID.test(body.room ?? "") || !ID.test(body.clientId ?? "") ||
          typeof body.discoverable !== "boolean") {
        res.writeHead(400, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "invalid_room_registration" }));
        return;
      }
      const now = Date.now();
      let expiresAt = 0;
      if (body.discoverable) {
        let members = directoryRooms.get(body.room);
        if (!members) { members = new Map(); directoryRooms.set(body.room, members); }
        for (const [clientId, expiry] of members.entries()) if (expiry <= now) members.delete(clientId);
        if (!members.has(body.clientId) && members.size >= MAX_ROOM_PEERS) {
          res.writeHead(409, { "content-type": "application/json", "cache-control": "no-store" });
          res.end(JSON.stringify({ error: "room_full" }));
          return;
        }
        expiresAt = now + 120000;
        members.set(body.clientId, expiresAt);
      } else {
        const members = directoryRooms.get(body.room);
        if (members) {
          members.delete(body.clientId);
          if (members.size === 0) directoryRooms.delete(body.room);
        }
      }
      res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
      res.end(JSON.stringify({ ok: true, room: body.room, expiresAt }));
      return;
    }


    if (req.method === "POST" && req.url === "/v1/signaling-ticket") {
      const authorization = req.headers.authorization ?? "";
      const supplied = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
      if (!equalSecret(supplied, token)) {
        res.writeHead(401, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "unauthorized" }));
        return;
      }
      let body;
      try { body = await readJsonBody(req); }
      catch (error) {
        res.writeHead(error.message === "request_too_large" ? 413 : 400,
          { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: error.message === "request_too_large" ? "request_too_large" : "invalid_json" }));
        return;
      }
      if (!body || !ID.test(body.clientId ?? "")) {
        res.writeHead(400, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "invalid_client_id" }));
        return;
      }
      const now = Date.now();
      for (const [key, value] of signalingTickets.entries()) if (value.expiresAt <= now) signalingTickets.delete(key);
      if (signalingTickets.size >= 10000) {
        res.writeHead(429, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "ticket_capacity" }));
        return;
      }
      const ticket = crypto.randomBytes(24).toString("base64url");
      const expiresAt = now + ticketTtl * 1000;
      signalingTickets.set(ticket, { clientId: body.clientId, expiresAt });
      res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
      res.end(JSON.stringify({ ticket, expiresAt }));
      return;
    }

    if (req.method === "POST" && req.url === "/v1/turn-credentials") {
      const authorization = req.headers.authorization ?? "";
      const supplied = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
      if (!equalSecret(supplied, token)) {
        res.writeHead(401, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "unauthorized" }));
        return;
      }
      if (Buffer.byteLength(turnSharedSecret) < 32 || safeTurnUrls.length === 0) {
        res.writeHead(503, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "turn_unavailable" }));
        return;
      }
      let body;
      try { body = await readJsonBody(req); }
      catch (error) {
        res.writeHead(error.message === "request_too_large" ? 413 : 400,
          { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: error.message === "request_too_large" ? "request_too_large" : "invalid_json" }));
        return;
      }
      if (!body || !ID.test(body.clientId ?? "")) {
        res.writeHead(400, { "content-type": "application/json", "cache-control": "no-store" });
        res.end(JSON.stringify({ error: "invalid_client_id" }));
        return;
      }
      const expiresAt = Math.floor(Date.now() / 1000) + turnTtl;
      const username = expiresAt + ":" + body.clientId;
      const credential = crypto.createHmac("sha1", turnSharedSecret).update(username).digest("base64");
      res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
      res.end(JSON.stringify({
        expiresAt,
        iceServers: [{ urls: safeTurnUrls, username, credential }]
      }));
      return;
    }
    res.writeHead(404, { "content-type": "application/json", "cache-control": "no-store" });
    res.end(JSON.stringify({ error: "not_found" }));
  });

  const wss = new WebSocketServer({
    noServer: true,
    maxPayload: 128 * 1024,
    perMessageDeflate: false,
    handleProtocols: protocols => protocols.has("chm-vc-signal-1") ? "chm-vc-signal-1" : false
  });

  function leave(ws, announce = true) {
    const roomName = ws.roomName;
    const peerId = ws.peerId;
    if (!roomName || !peerId) return;
    const room = rooms.get(roomName);
    if (room) {
      room.delete(peerId);
      if (announce) for (const peer of room.values()) send(peer, { type: "peer-left", peerId });
      if (room.size === 0) rooms.delete(roomName);
      else room.updatedAt = Date.now();
    }
    ws.roomName = undefined;
    ws.peerId = undefined;
  }

  server.on("upgrade", (req, socket, head) => {
    const origin = req.headers.origin;
    if (origin && !corsOrigins.has(origin)) {
      socket.write("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n");
      socket.destroy();
      return;
    }
    const url = new URL(req.url ?? "/", "http://localhost");
    if (url.pathname !== "/signal") {
      socket.write("HTTP/1.1 404 Not Found\r\nConnection: close\r\n\r\n");
      socket.destroy();
      return;
    }
    const authorization = req.headers.authorization ?? "";
    const supplied = authorization.startsWith("Bearer ") ? authorization.slice(7) : "";
    const offeredProtocols = (req.headers["sec-websocket-protocol"] ?? "").split(",").map(value => value.trim()).filter(Boolean);
    const ticketProtocol = offeredProtocols.find(value => value.startsWith("vc-ticket."));
    let ticketRecord = null;
    if (ticketProtocol) {
      const ticket = ticketProtocol.slice("vc-ticket.".length);
      ticketRecord = signalingTickets.get(ticket) ?? null;
      signalingTickets.delete(ticket);
      if (!ticketRecord || ticketRecord.expiresAt <= Date.now() ||
          !offeredProtocols.includes("chm-vc-signal-1")) {
        socket.write("HTTP/1.1 401 Unauthorized\r\nConnection: close\r\n\r\n");
        socket.destroy();
        return;
      }
    } else if (!equalSecret(supplied, token)) {
      socket.write("HTTP/1.1 401 Unauthorized\\r\\nConnection: close\\r\\n\\r\\n");
      socket.destroy();
      return;
    }
    req.vcTicket = ticketRecord;
    wss.handleUpgrade(req, socket, head, ws => {
      ws.vcTicket = ticketRecord;
      wss.emit("connection", ws, req);
    });
  });

  wss.on("connection", (ws, req) => {
    sockets.add(ws);
    ws.vcTicket = req.vcTicket ?? null;
    ws.messageWindow = Date.now();
    ws.messageCount = 0;
    ws.isAlive = true;
    ws.on("pong", () => { ws.isAlive = true; });
    ws.on("message", raw => {
      const now = Date.now();
      if (now - ws.messageWindow >= 60_000) {
        ws.messageWindow = now;
        ws.messageCount = 0;
      }
      ws.messageCount += 1;
      if (ws.messageCount > MAX_MESSAGES_PER_MINUTE) {
        send(ws, { type: "error", code: "rate_limited" });
        ws.close(1008, "rate limited");
        return;
      }

      let msg;
      try { msg = JSON.parse(raw.toString("utf8")); }
      catch { send(ws, { type: "error", code: "invalid_json" }); return; }


      if (ws.vcTicket) {
        if (!ws.peerId) {
          if (msg?.type !== "hello" || msg.v !== 1 || msg.schema !== "chm-vc-signal-1" ||
              msg.from !== ws.vcTicket.clientId || !ID.test(msg.target ?? "") ||
              msg.target === msg.from || signalPeers.has(msg.from)) {
            send(ws, { v: 1, type: "error", code: "invalid_hello" });
            ws.close(1008, "invalid hello");
            return;
          }
          ws.peerId = msg.from;
          ws.targetId = msg.target;
          ws.signalMode = "chm-vc-signal-1";
          signalPeers.set(ws.peerId, ws);
          send(ws, { v: 1, type: "hello-ack", peerId: ws.peerId });
          const queued = pendingSignals.get(ws.peerId) ?? [];
          pendingSignals.delete(ws.peerId);
          for (const item of queued) if (item.expiresAt > Date.now()) send(ws, item.message);
          return;
        }
        if (ws.signalMode === "chm-vc-signal-1") {
          if (!CHM_SIGNAL_TYPES.has(msg?.type)) {
            send(ws, { v: 1, type: "error", code: "unsupported_message" });
            return;
          }
          const encoded = JSON.stringify(msg);
          if (Buffer.byteLength(encoded) > 96 * 1024) {
            send(ws, { v: 1, type: "error", code: "signal_too_large" });
            return;
          }
          const forwarded = { ...msg, from: ws.peerId };
          const target = signalPeers.get(ws.targetId);
          if (target && target.readyState === WebSocket.OPEN) {
            send(target, forwarded);
          } else {
            const queue = pendingSignals.get(ws.targetId) ?? [];
            if (queue.length >= 16 || (!pendingSignals.has(ws.targetId) && pendingSignals.size >= 4096)) {
              send(ws, { v: 1, type: "error", code: "peer_unavailable" });
              return;
            }
            queue.push({ message: forwarded, expiresAt: Date.now() + 15000 });
            pendingSignals.set(ws.targetId, queue);
          }
          if (msg.type === "bye") ws.close(1000, "peer ended call");
          return;
        }
      }

      if (msg?.type === "join") {
        if (ws.roomName) { send(ws, { type: "error", code: "already_joined" }); return; }
        if (!ID.test(msg.room ?? "") || !ID.test(msg.peerId ?? "")) {
          send(ws, { type: "error", code: "invalid_identity" }); return;
        }
        let room = rooms.get(msg.room);
        if (!room) {
          room = new Map();
          room.discoverable = false;
          room.updatedAt = Date.now();
          rooms.set(msg.room, room);
        }
        if (room.size >= MAX_ROOM_PEERS) { send(ws, { type: "error", code: "room_full" }); return; }
        if (room.has(msg.peerId)) { send(ws, { type: "error", code: "peer_id_in_use" }); return; }
        ws.roomName = msg.room;
        ws.peerId = msg.peerId;
        if (msg.discoverable === true) room.discoverable = true;
        room.updatedAt = Date.now();
        const existing = [...room.keys()];
        room.set(msg.peerId, ws);
        send(ws, { type: "joined", room: msg.room, peerId: msg.peerId, peers: existing,
          discoverable: room.discoverable });
        for (const peer of room.values()) {
          if (peer !== ws) send(peer, { type: "peer-joined", peerId: msg.peerId });
        }
        return;
      }

      if (msg?.type === "leave") {
        leave(ws);
        send(ws, { type: "left" });
        return;
      }

      if (SIGNAL_TYPES.has(msg?.type)) {
        if (!ws.roomName || !ws.peerId) { send(ws, { type: "error", code: "join_required" }); return; }
        if (!ID.test(msg.to ?? "") || !msg.payload || typeof msg.payload !== "object" || Array.isArray(msg.payload)) {
          send(ws, { type: "error", code: "invalid_signal" }); return;
        }
        const encoded = JSON.stringify(msg.payload);
        if (Buffer.byteLength(encoded) > 12 * 1024) { send(ws, { type: "error", code: "signal_too_large" }); return; }
        const target = rooms.get(ws.roomName)?.get(msg.to);
        if (!target) { send(ws, { type: "error", code: "peer_not_found", peerId: msg.to }); return; }
        send(target, { type: msg.type, from: ws.peerId, payload: msg.payload });
        return;
      }

      send(ws, { type: "error", code: "unsupported_message" });
    });

    const cleanupSocket = () => {
      leave(ws);
      if (ws.peerId && signalPeers.get(ws.peerId) === ws) signalPeers.delete(ws.peerId);
      sockets.delete(ws);
    };
    ws.on("close", cleanupSocket);
    ws.on("error", cleanupSocket);
  });

  const heartbeat = setInterval(() => {
    for (const ws of sockets) {
      if (!ws.isAlive) { leave(ws); ws.terminate(); sockets.delete(ws); continue; }
      ws.isAlive = false;
      ws.ping();
    }
  }, 25_000);
  heartbeat.unref();

  return {
    server,
    rooms,
    listen: () => new Promise((resolve, reject) => {
      server.once("error", reject);
      server.listen(port, host, () => { server.off("error", reject); resolve(server.address()); });
    }),
    close: () => new Promise(resolve => {
      clearInterval(heartbeat);
      for (const ws of sockets) ws.close(1001, "server shutting down");
      wss.close(() => server.close(() => resolve()));
    })
  };
}

if (process.argv[1] && new URL(import.meta.url).pathname === process.argv[1]) {
  const token = process.env.RENDEZVOUS_TOKEN;
  const port = Number(process.env.PORT ?? 8080);
  const turnUrls = (process.env.TURN_URLS ?? "").split(",").map(value => value.trim()).filter(Boolean);
  const app = createRendezvousServer({ token, port,
    turnSharedSecret: process.env.TURN_SHARED_SECRET ?? "", turnUrls,
    allowedOrigins: (process.env.RENDEZVOUS_ALLOWED_ORIGINS ?? "").split(",").map(value => value.trim()).filter(Boolean) });
  await app.listen();
  process.stdout.write("VoiceConnect rendezvous listening on " + port + "\n");
  const stop = async () => { await app.close(); process.exit(0); };
  process.on("SIGINT", stop);
  process.on("SIGTERM", stop);
}
