import test from "node:test";
import assert from "node:assert/strict";
import { normalizeFederationHubs, sanitizeFederatedPeer, searchFederatedPeers } from "../discovery/federation.js";

const token = "f".repeat(64);
const shared = {
  peerId: "peer-a",
  userGuid: "123e4567-e89b-42d3-a456-426614174000",
  nickname: "Alice",
  avatar: "",
  addressShared: true,
  observedIp: "203.0.113.10",
  lastSeen: "2026-12-05T00:00:00.000Z"
};

test("federation accepts only unique HTTPS origin URLs and caps configured hubs", () => {
  assert.deepEqual(normalizeFederationHubs([
    "https://hub.example",
    "https://hub.example/",
    "http://insecure.example",
    "https://user:pass@credential.example",
    "https://hub.example/path",
    "not a URL"
  ]), ["https://hub.example"]);
  assert.equal(normalizeFederationHubs(Array.from({ length: 20 }, (_, i) => `https://hub${i}.example`)).length, 16);
});

test("federated peer sanitization enforces GUID identity and explicit address consent", () => {
  const privatePeer = sanitizeFederatedPeer({ ...shared, addressShared: false });
  assert.equal(privatePeer.addressShared, false);
  assert.equal(Object.hasOwn(privatePeer, "observedIp"), false);
  assert.equal(sanitizeFederatedPeer({ ...shared, userGuid: "not-a-guid" }), null);
  assert.equal(sanitizeFederatedPeer({ ...shared, observedIp: "not-an-ip" }).addressShared, false);
  assert.equal(sanitizeFederatedPeer(shared).observedIp, "203.0.113.10");
});

test("federated lookup queries only configured hubs, deduplicates GUIDs and fails closed", async () => {
  const requested = [];
  const fetchImpl = async (url, options) => {
    requested.push({ url: String(url), options });
    const hub = new URL(url).origin;
    return {
      ok: true,
      json: async () => ({
        peers: hub === "https://one.example"
          ? [shared, { ...shared, userGuid: "123e4567-e89b-42d3-a456-426614174001", nickname: "Private", addressShared: false, observedIp: "198.51.100.8" }]
          : [shared]
      })
    };
  };
  const peers = await searchFederatedPeers("ali", {
    hubs: ["https://one.example", "https://two.example", "http://untrusted.example"],
    token, fetchImpl
  });
  assert.equal(requested.length, 2);
  assert.ok(requested.every(item => item.options.headers.Authorization === "Bearer " + token));
  assert.equal(peers.length, 2);
  assert.equal(peers[0].userGuid, shared.userGuid);
  assert.equal(peers[1].addressShared, false);
  assert.equal(Object.hasOwn(peers[1], "observedIp"), false);
  assert.deepEqual(await searchFederatedPeers("al", { hubs: ["https://one.example"], token, fetchImpl }), []);
  assert.deepEqual(await searchFederatedPeers("ali", { hubs: ["https://one.example"], token: "short", fetchImpl }), []);
});
