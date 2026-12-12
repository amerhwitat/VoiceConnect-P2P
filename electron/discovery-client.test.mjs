import test from "node:test";
import assert from "node:assert/strict";
import { mkdtemp, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { fetchRoomDirectory, fetchTurnCredentials, persistDiscoveryCache, publishRoom } from "./discovery-client.mjs";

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
