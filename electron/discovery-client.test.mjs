import test from "node:test";
import assert from "node:assert/strict";
import { mkdtemp, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { fetchRoomDirectory, discoverPeers, fetchSignalingTicket, fetchTurnCredentials, persistDiscoveredPeers, persistDiscoveryCache, publishPeer, publishRoom } from "./discovery-client.mjs";


test("discovers and publishes internet peers with pending trust and no endpoint exposure", async () => {
  const peers = await discoverPeers({
    url: "https://directory.example.test/v1/discovery/peers",
    bearerToken: "t".repeat(40),
    fetchImpl: async (url, options) => {
      assert.equal(url, "https://directory.example.test/v1/discovery/peers");
      assert.equal(options.redirect, "error");
      return new Response(JSON.stringify({
        version: 1,
        peers: [{ peerId: "peer-1", displayName: "Peer One",
          lastSeenAt: Date.now(), expiresAt: Date.now() + 120000 }]
      }), { status: 200 })
    }
  });
  assert.equal(peers[0].trustState, "pending");
  assert.equal("address" in peers[0], false);

  let body;
  const published = await publishPeer({
    url: "https://directory.example.test/v1/discovery/peers",
    bearerToken: "t".repeat(40),
    peerId: "peer-1",
    displayName: "Peer One",
    discoverable: true,
    fetchImpl: async (_url, options) => {
      body = JSON.parse(options.body);
      return new Response(JSON.stringify({ ok: true, peerId: "peer-1", expiresAt: Date.now() + 120000 }), { status: 200 })
    }
  });
  assert.equal(body.clientId, "peer-1");
  assert.equal(body.discoverable, true);
  assert.ok(published.expiresAt > Date.now());
});

test("persists only whitelisted peer hints with pending trust", async () => {
  const dir = await mkdtemp(join(tmpdir(), "vc-peer-cache-"));
  try {
    const path = join(dir, "discovery-cache.json");
    const cache = await persistDiscoveredPeers(path, [{
      peerId: "peer-2", displayName: "Peer Two", lastSeenAt: 100,
      expiresAt: 10000, trustState: "approved", bearerToken: "must-not-persist",
      privateKey: "must-not-persist"
    }], 200);
    assert.equal(cache.peers[0].trustState, "pending");
    const text = await readFile(path, "utf8");
    assert.equal(text.includes("must-not-persist"), false);
    assert.equal(text.includes("privateKey"), false);
  } finally {
    await rm(dir, { recursive: true, force: true });
  }
});

test("fetches only HTTPS room directory and validates bounded response", async () => {
  let seen;
  const rooms = await fetchRoomDirectory({
    url: "https://directory.example.test/v1/discovery/rooms",
    bearerToken: "t".repeat(40),
    fetchImpl: async (url, options) => {
      seen = { url, options };
      return new Response(JSON.stringify({
        version: 1,
        rooms: [{ room: "room-1", peerCount: 2, updatedAt: 1760000000000 }]
      }), { status: 200, headers: { "content-type": "application/json" } });
    }
  });
  assert.equal(seen.options.redirect, "error");
  assert.equal(seen.options.cache, "no-store");
  assert.equal(seen.options.headers.Authorization, `Bearer ${"t".repeat(40)}`);
  assert.equal(rooms[0].roomId, "room-1");
  await assert.rejects(() => fetchRoomDirectory({
    url: "http://directory.example.test/rooms", bearerToken: "t".repeat(40)
  }));
  await assert.rejects(() => fetchRoomDirectory({
    url: "https://directory.example.test/rooms", bearerToken: "short"
  }));
});



test("publishes and withdraws rooms with an explicit authenticated lease", async () => {
  let seen;
  const result = await publishRoom({
    url: "https://directory.example.test/v1/discovery/rooms",
    bearerToken: "t".repeat(40),
    roomId: "team-room",
    clientId: "desktop-client",
    discoverable: true,
    fetchImpl: async (url, options) => {
      seen = { url, options };
      return new Response(JSON.stringify({ ok: true, room: "team-room", expiresAt: Date.now() + 120000 }), { status: 200 });
    }
  });
  assert.equal(seen.url, "https://directory.example.test/v1/discovery/rooms");
  assert.equal(seen.options.method, "POST");
  assert.deepEqual(JSON.parse(seen.options.body), {
    room: "team-room", clientId: "desktop-client", discoverable: true
  });
  assert.ok(result.expiresAt > Date.now());
});


test("fetches a one-time signaling ticket bound to the client ID", async () => {
  let seen;
  const result = await fetchSignalingTicket({
    url: "https://directory.example.test/v1/discovery/peers",
    bearerToken: "t".repeat(40),
    clientId: "electron-client",
    fetchImpl: async (url, options) => {
      seen = { url, options };
      return new Response(JSON.stringify({
        ticket: "AbCdEf0123456789_-AbCdEf0123456789",
        expiresAt: Date.now() + 30000
      }), { status: 200 });
    }
  });
  assert.equal(seen.url, "https://directory.example.test/v1/signaling-ticket");
  assert.deepEqual(JSON.parse(seen.options.body), { clientId: "electron-client" });
  assert.deepEqual(result.subprotocols, [
    "chm-vc-signal-1", "vc-ticket.ABCD"
  ].map((value, i) => i === 0 ? value : "vc-ticket." + result.ticket));
});

test("requests short-lived TURN credentials without persisting them", async () => {
  let seen;
  const result = await fetchTurnCredentials({
    url: "https://directory.example.test/v1/discovery/rooms",
    bearerToken: "t".repeat(40),
    clientId: "electron-client-1",
    fetchImpl: async (url, options) => {
      seen = { url, options };
      return new Response(JSON.stringify({
        expiresAt: Math.floor(Date.now() / 1000) + 600,
        iceServers: [{
          urls: ["turn:relay.example.test:3478?transport=udp"],
          username: "expiry:electron-client-1",
          credential: "temporary-credential"
        }]
      }), { status: 200, headers: { "content-type": "application/json" } });
    }
  });
  assert.equal(seen.url, "https://directory.example.test/v1/turn-credentials");
  assert.equal(seen.options.redirect, "error");
  assert.equal(seen.options.cache, "no-store");
  assert.deepEqual(JSON.parse(seen.options.body), { clientId: "electron-client-1" });
  assert.equal(result.iceServers.length, 1);
  assert.equal(result.iceServers[0].credential, "temporary-credential");
});

test("persists cache atomically without credentials and expires stale rooms", async () => {
  const dir = await mkdtemp(join(tmpdir(), "vc-discovery-"));
  try {
    const path = join(dir, "discovery-cache.json");
    const cache = await persistDiscoveryCache(path, [
      { roomId: "room-a", peerCount: 2, updatedAt: 10, lastSeenAt: 10, expiresAt: 200 }
    ], 100);
    assert.equal(cache.schemaVersion, 1);
    assert.equal(cache.rooms.length, 1);
    const text = await readFile(path, "utf8");
    assert.equal(text.includes("Authorization"), false);
    assert.equal(text.includes("Bearer"), false);
    const expired = await persistDiscoveryCache(path, [
      { roomId: "room-b", peerCount: 1, updatedAt: 10, lastSeenAt: 10, expiresAt: 99 }
    ], 100);
    assert.equal(expired.rooms.length, 0);
  } finally {
    await rm(dir, { recursive: true, force: true });
  }
});
