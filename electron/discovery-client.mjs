// Electron main-process adapter for the shared VoiceConnect room-directory v1 protocol.
import { mkdir, readFile, rename, writeFile } from "node:fs/promises";
import { dirname } from "node:path";
import { randomUUID } from "node:crypto";

const MAX_BYTES = 1024 * 1024;
const validId = value => typeof value === "string" &&
  value.length > 0 && value.length <= 64 && /^[A-Za-z0-9_.-]+$/.test(value);

export async function discoverPeers({ url, bearerToken, fetchImpl = fetch }) {
  const parsed = new URL(url);
  if (parsed.protocol !== "https:" || parsed.username || parsed.password)
    throw new Error("Peer directory URL must be HTTPS without embedded credentials");
  if (typeof bearerToken !== "string" || bearerToken.length < 32 ||
      bearerToken.length > 4096 || /[\\r\\n]/.test(bearerToken))
    throw new Error("Invalid bearer token");
  parsed.pathname = "/v1/discovery/peers";
  parsed.search = "";
  parsed.hash = "";
  const response = await fetchImpl(parsed.href, {
    method: "GET", redirect: "error", cache: "no-store", signal: AbortSignal.timeout(8000),
    headers: { Authorization: `Bearer ${bearerToken}`, Accept: "application/json", "Cache-Control": "no-store" }
  });
  if (!response.ok) throw new Error(`Peer directory returned HTTP ${response.status}`);
  const text = await response.text();
  if (Buffer.byteLength(text, "utf8") > MAX_BYTES) throw new Error("Peer directory response exceeds 1 MiB");
  const document = JSON.parse(text);
  if (document?.version !== 1 || !Array.isArray(document.peers) || document.peers.length > 10000)
    throw new Error("Invalid peer directory response");
  return document.peers.map(peer => {
    if (!validId(peer?.peerId) || typeof peer.displayName !== "string" ||
        peer.displayName.length > 128 || !Number.isSafeInteger(peer.expiresAt) ||
        peer.expiresAt <= Date.now())
      throw new Error("Invalid peer directory entry");
    return {
      peerId: peer.peerId, displayName: peer.displayName,
      lastSeenAt: peer.lastSeenAt, expiresAt: peer.expiresAt,
      trustState: "pending"
    };
  });
}

export async function publishPeer({ url, bearerToken, peerId, displayName = "", discoverable = true, fetchImpl = fetch }) {
  const parsed = new URL(url);
  if (parsed.protocol !== "https:" || parsed.username || parsed.password)
    throw new Error("Peer registration endpoint must be HTTPS without embedded credentials");
  if (typeof bearerToken !== "string" || bearerToken.length < 32 ||
      bearerToken.length > 4096 || /[\\r\\n]/.test(bearerToken))
    throw new Error("Invalid bearer token");
  if (!validId(peerId)) throw new Error("Invalid peer ID");
  parsed.pathname = "/v1/discovery/peers";
  parsed.search = "";
  parsed.hash = "";
  const response = await fetchImpl(parsed.href, {
    method: "POST", redirect: "error", cache: "no-store", signal: AbortSignal.timeout(8000),
    headers: {
      Authorization: `Bearer ${bearerToken}`, Accept: "application/json",
      "Content-Type": "application/json", "Cache-Control": "no-store"
    },
    body: JSON.stringify({
      peerId, clientId: peerId, displayName: String(displayName).slice(0, 128),
      discoverable: discoverable === true
    })
  });
  if (!response.ok) throw new Error(`Peer publication returned HTTP ${response.status}`);
  const result = await response.json();
  if (result?.peerId !== peerId || !Number.isSafeInteger(result.expiresAt))
    throw new Error("Invalid peer publication response");
  return result;
}

export async function fetchRoomDirectory({ url, bearerToken, fetchImpl = fetch }) {
  const parsed = new URL(url);
  if (parsed.protocol !== "https:" || parsed.username || parsed.password)
    throw new Error("Room directory URL must be HTTPS and contain no embedded credentials");
  if (typeof bearerToken !== "string" || bearerToken.length < 32 ||
      bearerToken.length > 4096 || /[\r\n]/.test(bearerToken))
    throw new Error("Invalid bearer token");

  const response = await fetchImpl(parsed.href, {
    method: "GET",
    redirect: "error",
    cache: "no-store",
    signal: AbortSignal.timeout(8000),
    headers: {
      Authorization: `Bearer ${bearerToken}`,
      Accept: "application/json",
      "Cache-Control": "no-store"
    }
  });
  if (!response.ok) throw new Error(`Room directory returned HTTP ${response.status}`);
  const declared = Number(response.headers.get("content-length") || 0);
  if (declared > MAX_BYTES) throw new Error("Room directory response exceeds 1 MiB");
  const text = await response.text();
  if (Buffer.byteLength(text, "utf8") > MAX_BYTES)
    throw new Error("Room directory response exceeds 1 MiB");

  const document = JSON.parse(text);
  if (document?.version !== 1 || !Array.isArray(document.rooms) ||
      document.rooms.length > 4096)
    throw new Error("Invalid room directory response");
  const now = Date.now();
  return document.rooms.map(room => {
    if (!validId(room?.room) || !Number.isSafeInteger(room.updatedAt) ||
        room.updatedAt <= 0 || !Number.isInteger(room.peerCount) ||
        room.peerCount < 0 || room.peerCount > 65535)
      throw new Error("Invalid room directory entry");
    return {
      roomId: room.room,
      source: "authenticated-rendezvous",
      peerCount: Math.min(64, room.peerCount),
      updatedAt: room.updatedAt,
      lastSeenAt: now,
      expiresAt: now + 300000
    };
  });
}



export async function publishRoom({ url, bearerToken, roomId, clientId, discoverable = true, fetchImpl = fetch }) {
  const parsed = new URL(url);
  if (parsed.protocol !== "https:" || parsed.username || parsed.password)
    throw new Error("Room registration endpoint must be HTTPS without embedded credentials");
  if (typeof bearerToken !== "string" || bearerToken.length < 32 ||
      bearerToken.length > 4096 || /[\\r\\n]/.test(bearerToken))
    throw new Error("Invalid bearer token");
  if (!validId(roomId) || !validId(clientId)) throw new Error("Invalid room or client ID");
  parsed.pathname = "/v1/discovery/rooms";
  parsed.search = "";
  parsed.hash = "";
  const response = await fetchImpl(parsed.href, {
    method: "POST",
    redirect: "error",
    cache: "no-store",
    signal: AbortSignal.timeout(8000),
    headers: {
      Authorization: `Bearer ${bearerToken}`,
      Accept: "application/json",
      "Content-Type": "application/json",
      "Cache-Control": "no-store"
    },
    body: JSON.stringify({ room: roomId, clientId, discoverable: discoverable === true })
  });
  if (!response.ok) throw new Error(`Room publish service returned HTTP ${response.status}`);
  const result = await response.json();
  if (result?.room !== roomId || !Number.isSafeInteger(result.expiresAt))
    throw new Error("Invalid room publication response");
  return result;
}

export async function fetchSignalingTicket({ url, bearerToken, clientId, fetchImpl = fetch }) {
  const parsed = new URL(url);
  if (parsed.protocol !== "https:" || parsed.username || parsed.password)
    throw new Error("Signaling ticket endpoint must be HTTPS without embedded credentials");
  if (typeof bearerToken !== "string" || bearerToken.length < 32 ||
      bearerToken.length > 4096 || /[\\r\\n]/.test(bearerToken))
    throw new Error("Invalid bearer token");
  if (!validId(clientId)) throw new Error("Invalid signaling client ID");
  parsed.pathname = "/v1/signaling-ticket";
  parsed.search = "";
  parsed.hash = "";
  const response = await fetchImpl(parsed.href, {
    method: "POST", redirect: "error", cache: "no-store", signal: AbortSignal.timeout(8000),
    headers: {
      Authorization: `Bearer ${bearerToken}`, Accept: "application/json",
      "Content-Type": "application/json", "Cache-Control": "no-store"
    },
    body: JSON.stringify({ clientId })
  });
  if (!response.ok) throw new Error(`Signaling ticket service returned HTTP ${response.status}`);
  const result = await response.json();
  const now = Date.now();
  if (typeof result?.ticket !== "string" || !/^[A-Za-z0-9_-]{32,64}$/.test(result.ticket) ||
      !Number.isSafeInteger(result.expiresAt) || result.expiresAt <= now || result.expiresAt > now + 60000)
    throw new Error("Invalid or expired signaling ticket");
  return {
    ticket: result.ticket,
    expiresAt: result.expiresAt,
    subprotocols: ["chm-vc-signal-1", `vc-ticket.${result.ticket}`]
  };
}

export async function fetchTurnCredentials({ url, bearerToken, clientId, fetchImpl = fetch }) {
  const parsed = new URL(url);
  if (parsed.protocol !== "https:" || parsed.username || parsed.password)
    throw new Error("TURN credential endpoint must be HTTPS without embedded credentials");
  if (typeof bearerToken !== "string" || bearerToken.length < 32 ||
      bearerToken.length > 4096 || /[\\r\\n]/.test(bearerToken))
    throw new Error("Invalid bearer token");
  if (!validId(clientId)) throw new Error("Invalid TURN client ID");
  parsed.pathname = "/v1/turn-credentials";
  parsed.search = "";
  parsed.hash = "";
  const response = await fetchImpl(parsed.href, {
    method: "POST",
    redirect: "error",
    cache: "no-store",
    signal: AbortSignal.timeout(8000),
    headers: {
      Authorization: `Bearer ${bearerToken}`,
      Accept: "application/json",
      "Content-Type": "application/json",
      "Cache-Control": "no-store"
    },
    body: JSON.stringify({ clientId })
  });
  if (!response.ok) throw new Error(`TURN credential service returned HTTP ${response.status}`);
  const declared = Number(response.headers.get("content-length") || 0);
  if (declared > 65536) throw new Error("TURN credential response is too large");
  const document = await response.json();
  const now = Math.floor(Date.now() / 1000);
  if (!Number.isSafeInteger(document?.expiresAt) || document.expiresAt <= now ||
      document.expiresAt > now + 3600 || !Array.isArray(document.iceServers) ||
      document.iceServers.length === 0)
    throw new Error("Invalid or expired TURN credentials");
  const iceServers = document.iceServers.filter(server => {
    const urls = typeof server?.urls === "string" ? [server.urls] : server?.urls;
    return Array.isArray(urls) && urls.some(url => /^turns?:/i.test(url)) &&
      typeof server.username === "string" && typeof server.credential === "string";
  });
  if (!iceServers.length) throw new Error("No valid TURN relay was returned");
  return { expiresAt: document.expiresAt, iceServers };
}

export async function persistDiscoveredPeers(cachePath, peers, now = Date.now()) {
  if (!Array.isArray(peers) || peers.length > 10000) throw new Error("Invalid peer cache");
  await mkdir(dirname(cachePath), { recursive: true });
  let previous = {};
  try { previous = JSON.parse(await readFile(cachePath, "utf8")); }
  catch (error) { if (error.code !== "ENOENT") throw error; }
  const byId = new Map();
  for (const peer of [...(Array.isArray(previous.peers) ? previous.peers : []), ...peers]) {
    if (!peer || typeof peer !== "object") continue;
    const id = peer.peerId || peer.peer_id;
    const expiry = peer.expiresAt || peer.expires_at;
    if (!validId(id) || !Number.isSafeInteger(expiry) || expiry <= now) continue;
    byId.set(id, {
      peerId: id,
      displayName: String(peer.displayName || peer.display_name || id).slice(0, 128),
      endpoint: typeof peer.endpoint === "string" ? peer.endpoint.slice(0, 256) : "",
      source: ["lan", "configured-peer", "authenticated-rendezvous", "user-import"].includes(peer.source)
        ? peer.source : "authenticated-rendezvous",
      trustState: "pending",
      lastSeenAt: Number.isSafeInteger(peer.lastSeenAt || peer.last_seen_at)
        ? (peer.lastSeenAt || peer.last_seen_at) : now,
      expiresAt: expiry
    });
  }
  const cache = {
    schemaVersion: 1,
    updatedAt: now,
    peers: [...byId.values()].slice(0, 8192),
    rooms: (Array.isArray(previous.rooms) ? previous.rooms : [])
      .filter(room => validId(room?.roomId) && Number.isSafeInteger(room.expiresAt) && room.expiresAt > now)
      .slice(0, 4096)
      .map(room => ({ roomId: room.roomId, source: "authenticated-rendezvous",
        peerCount: Number.isInteger(room.peerCount) ? Math.max(0, Math.min(64, room.peerCount)) : 0,
        updatedAt: Number.isSafeInteger(room.updatedAt) ? room.updatedAt : 0,
        lastSeenAt: Number.isSafeInteger(room.lastSeenAt) ? room.lastSeenAt : now,
        expiresAt: room.expiresAt })),
    networkObservations: (Array.isArray(previous.networkObservations) ? previous.networkObservations : [])
      .filter(item => item && item.userOptIn === true && Number.isSafeInteger(item.expiresAt) && item.expiresAt > now)
      .slice(0, 128)
      .map(item => ({ method: ["stun", "configured-diagnostic-endpoint"].includes(item.method) ? item.method : "stun",
        address: typeof item.address === "string" ? item.address.slice(0, 64) : "",
        addressFamily: item.addressFamily === "ipv6" ? "ipv6" : "ipv4",
        observedAt: Number.isSafeInteger(item.observedAt) ? item.observedAt : now,
        expiresAt: item.expiresAt, userOptIn: true })),
    modelFeatures: {
      sampleCount: Number.isInteger(previous.modelFeatures?.sampleCount) ? Math.max(0, previous.modelFeatures.sampleCount) : 0,
      directSuccess: Number.isInteger(previous.modelFeatures?.directSuccess) ? Math.max(0, previous.modelFeatures.directSuccess) : 0,
      relaySuccess: Number.isInteger(previous.modelFeatures?.relaySuccess) ? Math.max(0, previous.modelFeatures.relaySuccess) : 0,
      discoveryLatencyBucket: ["under-100ms", "100-500ms", "500-2000ms", "over-2000ms", "unknown"]
        .includes(previous.modelFeatures?.discoveryLatencyBucket) ? previous.modelFeatures.discoveryLatencyBucket : "unknown"
    }
  };
  const temporary = `${cachePath}.tmp-${randomUUID()}`;
  await writeFile(temporary, JSON.stringify(cache, null, 2) + "\n", { mode: 0o600, flag: "wx" });
  await rename(temporary, cachePath);
  return cache;
}

export async function persistDiscoveryCache(cachePath, rooms, now = Date.now()) {
  if (!Array.isArray(rooms) || rooms.length > 4096)
    throw new Error("Invalid room cache");
  await mkdir(dirname(cachePath), { recursive: true });
  let previous = { peers: [], rooms: [], networkObservations: [], modelFeatures: {
    sampleCount: 0, directSuccess: 0, relaySuccess: 0, discoveryLatencyBucket: "unknown"
  }};
  try {
    previous = JSON.parse(await readFile(cachePath, "utf8"));
  } catch (error) {
    if (error.code !== "ENOENT") throw error;
  }
  const byId = new Map();
  for (const room of [...(previous.rooms || []), ...rooms]) {
    if (!validId(room.roomId) || !Number.isSafeInteger(room.expiresAt) ||
        room.expiresAt <= now) continue;
    const clean = {
      roomId: room.roomId,
      source: "authenticated-rendezvous",
      peerCount: Number.isInteger(room.peerCount) ? Math.max(0, Math.min(64, room.peerCount)) : 0,
      updatedAt: Number.isSafeInteger(room.updatedAt) ? room.updatedAt : 0,
      lastSeenAt: Number.isSafeInteger(room.lastSeenAt) ? room.lastSeenAt : now,
      expiresAt: room.expiresAt
    };
    const old = byId.get(clean.roomId);
    byId.set(clean.roomId, old ? {
      ...old, ...clean, updatedAt: Math.max(old.updatedAt, clean.updatedAt)
    } : clean);
  }
  const peers = (Array.isArray(previous.peers) ? previous.peers : [])
    .filter(peer => validId(peer?.peerId) && Number.isSafeInteger(peer.expiresAt) && peer.expiresAt > now)
    .slice(0, 8192)
    .map(peer => ({
      peerId: peer.peerId,
      displayName: typeof peer.displayName === "string" ? peer.displayName.slice(0, 128) : "",
      endpoint: typeof peer.endpoint === "string" ? peer.endpoint.slice(0, 256) : "",
      source: ["lan", "configured-peer", "authenticated-rendezvous", "user-import"].includes(peer.source)
        ? peer.source : "user-import",
      trustState: ["unknown", "pending", "approved", "blocked"].includes(peer.trustState)
        ? peer.trustState : "pending",
      lastSeenAt: Number.isSafeInteger(peer.lastSeenAt) ? peer.lastSeenAt : 0,
      expiresAt: peer.expiresAt
    }));
  const networkObservations = (Array.isArray(previous.networkObservations)
    ? previous.networkObservations : [])
    .filter(item => item.userOptIn === true && Number.isSafeInteger(item.expiresAt) && item.expiresAt > now)
    .slice(0, 128)
    .map(item => ({
      method: ["stun", "configured-diagnostic-endpoint"].includes(item.method) ? item.method : "stun",
      address: typeof item.address === "string" ? item.address.slice(0, 64) : "",
      addressFamily: item.addressFamily === "ipv6" ? "ipv6" : "ipv4",
      observedAt: Number.isSafeInteger(item.observedAt) ? item.observedAt : now,
      expiresAt: item.expiresAt,
      userOptIn: true
    }));
  const features = previous.modelFeatures || {};
  const cache = {
    schemaVersion: 1,
    updatedAt: now,
    peers,
    rooms: [...byId.values()].slice(0, 4096),
    networkObservations,
    modelFeatures: {
      sampleCount: Number.isInteger(features.sampleCount) ? Math.max(0, features.sampleCount) : 0,
      directSuccess: Number.isInteger(features.directSuccess) ? Math.max(0, features.directSuccess) : 0,
      relaySuccess: Number.isInteger(features.relaySuccess) ? Math.max(0, features.relaySuccess) : 0,
      discoveryLatencyBucket: ["under-100ms", "100-500ms", "500-2000ms", "over-2000ms", "unknown"]
        .includes(features.discoveryLatencyBucket) ? features.discoveryLatencyBucket : "unknown"
    }
  };
  const temporary = `${cachePath}.tmp-${randomUUID()}`;
  await writeFile(temporary, JSON.stringify(cache, null, 2) + "\n", { mode: 0o600, flag: "wx" });
  await rename(temporary, cachePath);
  return cache;
}
