import { isIP } from "node:net";

const MAX_HUBS = 16;
const MAX_RESULTS = 50;
const UUID_RE = /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;

export function normalizeFederationHubs(value) {
  const values = Array.isArray(value) ? value : String(value || "").split(",");
  const hubs = [];
  for (const raw of values) {
    if (typeof raw !== "string" || !raw.trim()) continue;
    try {
      const url = new URL(raw.trim());
      if (url.protocol !== "https:" || url.username || url.password || url.pathname !== "/" || url.search || url.hash) continue;
      if (!hubs.includes(url.origin)) hubs.push(url.origin);
    } catch { /* ignore malformed operator configuration */ }
    if (hubs.length >= MAX_HUBS) break;
  }
  return hubs;
}

export function sanitizeFederatedPeer(peer) {
  if (!peer || typeof peer !== "object" || Array.isArray(peer)) return null;
  const userGuid = typeof peer.userGuid === "string" && UUID_RE.test(peer.userGuid) ? peer.userGuid.toLowerCase() : "";
  const peerId = typeof peer.peerId === "string" ? peer.peerId.slice(0, 128) : "";
  if (!userGuid || !peerId) return null;
  const nickname = String(peer.nickname || "Peer").replace(/[<>\u0000-\u001f]/g, "").slice(0, 32) || "Peer";
  const avatar = typeof peer.avatar === "string" && peer.avatar.length <= 48000 &&
    /^data:image\/webp;base64,[A-Za-z0-9+/]+={0,2}$/.test(peer.avatar) ? peer.avatar : "";
  const addressShared = peer.addressShared === true && typeof peer.observedIp === "string" && isIP(peer.observedIp) !== 0;
  return {
    peerId, userGuid, nickname, avatar, addressShared,
    ...(addressShared ? { observedIp: peer.observedIp } : {}),
    lastSeen: typeof peer.lastSeen === "string" ? peer.lastSeen.slice(0, 40) : ""
  };
}

export async function searchFederatedPeers(query, {
  hubs = [], token = "", fetchImpl = globalThis.fetch, timeoutMs = 2500, limit = MAX_RESULTS
} = {}) {
  const needle = String(query || "").trim().slice(0, 64);
  const trustedHubs = normalizeFederationHubs(hubs);
  if (needle.length < 3 || trustedHubs.length === 0 || typeof token !== "string" || token.length < 32 || typeof fetchImpl !== "function") return [];
  const max = Math.max(1, Math.min(MAX_RESULTS, Number(limit) || MAX_RESULTS));
  const results = await Promise.all(trustedHubs.map(async hub => {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), Math.max(250, Math.min(10000, timeoutMs)));
    timer.unref?.();
    try {
      const url = new URL("/api/federation/peers", hub);
      url.searchParams.set("query", needle);
      const response = await fetchImpl(url, {
        method: "GET",
        headers: { Authorization: "Bearer " + token, Accept: "application/json" },
        cache: "no-store",
        signal: controller.signal
      });
      if (!response.ok) return [];
      const body = await response.json();
      if (!Array.isArray(body?.peers)) return [];
      return body.peers.map(sanitizeFederatedPeer).filter(Boolean);
    } catch { return []; }
    finally { clearTimeout(timer); }
  }));
  const unique = new Map();
  for (const peer of results.flat()) {
    if (!unique.has(peer.userGuid)) unique.set(peer.userGuid, peer);
    if (unique.size >= max) break;
  }
  return [...unique.values()];
}

export { MAX_HUBS, MAX_RESULTS };
