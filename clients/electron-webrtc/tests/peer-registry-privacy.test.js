import test from "node:test";
import assert from "node:assert/strict";
import { buildRegistryEntry, sanitizePersistedPeer, searchRegistryPeers, removeRegistryPeer } from "../server.js";

test("peer registry omits observed IP unless address sharing is explicitly enabled", () => {
  const base = {
    peerId: "peer-1",
    userGuid: "user-1",
    nickname: "Guest",
    avatar: "",
    observedIp: "192.0.2.10",
    firstSeen: "2026-10-30T00:00:00.000Z",
    lastSeen: "2026-10-30T00:00:00.000Z"
  };
  const privateEntry = buildRegistryEntry({ ...base, shareAddress: false });
  assert.equal(Object.hasOwn(privateEntry, "observedIp"), false);
  const sharedEntry = buildRegistryEntry({ ...base, shareAddress: true });
  assert.equal(sharedEntry.observedIp, "192.0.2.10");
  const unspecifiedEntry = buildRegistryEntry(base);
  assert.equal(Object.hasOwn(unspecifiedEntry, "observedIp"), false);
});

test("legacy peer registry migration removes previously persisted IP addresses", () => {
  const legacy = { peerId: "peer-2", nickname: "Old Guest", observedIp: "198.51.100.7" };
  const migrated = sanitizePersistedPeer(legacy);
  assert.equal(Object.hasOwn(migrated, "observedIp"), false);
  assert.equal(migrated.nickname, "Old Guest");
  assert.equal(sanitizePersistedPeer(null), null);
  assert.equal(sanitizePersistedPeer([]), null);
});


test("consented directory records retain an address while unconsented records never expose one", () => {
  const entry = buildRegistryEntry({
    peerId: "peer-3",
    userGuid: "11111111-1111-4111-8111-111111111111",
    nickname: "Amira",
    avatar: "",
    observedIp: "203.0.113.8",
    shareAddress: true,
    firstSeen: "2026-12-04T00:00:00.000Z",
    lastSeen: "2026-12-04T01:00:00.000Z"
  });
  const persisted = sanitizePersistedPeer(entry);
  assert.equal(persisted.addressShared, true);
  assert.equal(persisted.observedIp, "203.0.113.8");
  const privateEntry = sanitizePersistedPeer({ ...entry, addressShared: false });
  assert.equal(Object.hasOwn(privateEntry, "observedIp"), false);
  const results = searchRegistryPeers([persisted, privateEntry], "ami");
  assert.equal(results.length, 2);
  assert.equal(results[0].observedIp, "203.0.113.8");
  assert.equal(results[1].addressShared, false);
  assert.equal(Object.hasOwn(results[1], "observedIp"), false);
  assert.deepEqual(searchRegistryPeers([persisted], "am"), []);
});


test("revoking save consent removes the persisted directory profile", () => {
  const records = [
    { userGuid: "keep", nickname: "Keep" },
    { userGuid: "remove", nickname: "Remove", observedIp: "203.0.113.9", addressShared: true }
  ];
  const remaining = removeRegistryPeer(records, "remove");
  assert.deepEqual(remaining.map(peer => peer.userGuid), ["keep"]);
  assert.deepEqual(removeRegistryPeer(remaining, "missing"), remaining);
});
