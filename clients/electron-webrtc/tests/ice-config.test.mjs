import test from "node:test";
import assert from "node:assert/strict";
import { createHmac } from "node:crypto";
import { buildIceServerConfig } from "../server.js";

test("TURN credentials are short-lived, derived server-side and never expose the shared secret", () => {
  const secret = "s".repeat(48);
  const now = 1_800_000_000_000;
  const config = buildIceServerConfig({
    STUN_URL: "stun:stun.example.test:3478",
    TURN_URL: "turn:turn.example.test:3478?transport=udp,turns:turn.example.test:5349?transport=tcp",
    TURN_SHARED_SECRET: secret
  }, { now, makeId: () => "test-guid" });
  assert.equal(config.turnConfigured, true);
  assert.equal(config.credentialTtlSeconds, 3600);
  assert.deepEqual(config.iceServers[0], { urls: "stun:stun.example.test:3478" });
  const turn = config.iceServers[1];
  const expectedUser = String(Math.floor(now / 1000) + 3600) + ":test-guid";
  assert.deepEqual(turn.urls, [
    "turn:turn.example.test:3478?transport=udp",
    "turns:turn.example.test:5349?transport=tcp"
  ]);
  assert.equal(turn.username, expectedUser);
  assert.equal(turn.credential, createHmac("sha1", secret).update(expectedUser).digest("base64"));
  assert.equal(JSON.stringify(config).includes(secret), false);
});

test("invalid or short TURN secrets fail closed while STUN remains available", () => {
  const config = buildIceServerConfig({
    STUN_URL: "stun:stun.example.test:3478",
    TURN_URL: "turn:turn.example.test:3478",
    TURN_SHARED_SECRET: "short"
  }, { now: 1_800_000_000_000, makeId: () => "unused" });
  assert.equal(config.turnConfigured, false);
  assert.equal(config.iceServers.length, 1);
  assert.deepEqual(config.iceServers[0], { urls: "stun:stun.example.test:3478" });
  const invalidUrl = buildIceServerConfig({
    TURN_URL: "http://not-a-turn.example",
    TURN_SHARED_SECRET: "s".repeat(48)
  }, { now: 1_800_000_000_000, makeId: () => "unused" });
  assert.equal(invalidUrl.turnConfigured, false);
});

test("default ICE configuration includes independent public STUN endpoints", () => {
  const config = buildIceServerConfig({}, { now: 1_800_000_000_000, makeId: () => "unused" });
  assert.deepEqual(config.iceServers.slice(0, 2), [
    { urls: "stun:stun.l.google.com:19302" },
    { urls: "stun:stun.cloudflare.com:3478" }
  ]);
});

test("configured STUN endpoints are parsed and invalid entries are ignored", () => {
  const config = buildIceServerConfig({
    STUN_URL: "stun:stun.example.test:3478,https://not-stun.example,stuns:secure.example.test:5349"
  });
  assert.deepEqual(config.iceServers, [
    { urls: "stun:stun.example.test:3478" },
    { urls: "stuns:secure.example.test:5349" }
  ]);
});
