// Electron main-process adapter for the shared VoiceConnect room-directory v1 protocol.
import { mkdir, readFile, rename, writeFile } from "node:fs/promises";
import { dirname } from "node:path";
import { randomUUID } from "node:crypto";

const MAX_BYTES = 1024 * 1024;
const validId = value => typeof value === "string" &&
  value.length > 0 && value.length <= 64 && /^[A-Za-z0-9_.-]+$/.test(value);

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
      peerCount: Math.min(64, room.peerCount),
      updatedAt: room.updatedAt,
      lastSeenAt: now,
      expiresAt: now + 300000
    };
  });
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
    const old = byId.get(room.roomId);
    byId.set(room.roomId, old ? {
      ...old, ...room,
      updatedAt: Math.max(old.updatedAt || 0, room.updatedAt || 0)
    } : room);
  }
  const cache = {
    schemaVersion: 1,
    updatedAt: now,
    peers: Array.isArray(previous.peers) ? previous.peers : [],
    rooms: [...byId.values()].slice(0, 4096),
    networkObservations: (Array.isArray(previous.networkObservations)
      ? previous.networkObservations : []).filter(item => item.userOptIn === true && item.expiresAt > now),
    modelFeatures: previous.modelFeatures || {
      sampleCount: 0, directSuccess: 0, relaySuccess: 0, discoveryLatencyBucket: "unknown"
    }
  };
  const temporary = `${cachePath}.tmp-${randomUUID()}`;
  await writeFile(temporary, JSON.stringify(cache, null, 2) + "\n", { mode: 0o600, flag: "wx" });
  await rename(temporary, cachePath);
  return cache;
}
