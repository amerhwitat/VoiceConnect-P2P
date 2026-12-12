import test from "node:test";
import assert from "node:assert/strict";
import WebSocket from "ws";
import { createRendezvousServer } from "./server.mjs";

const TOKEN = "test-token-with-more-than-thirty-two-bytes";
let app;
let address;
const clients = [];

test.before(async () => {
  app = createRendezvousServer({ token: TOKEN, host: "127.0.0.1", port: 0 });
  address = await app.listen();
});

test.after(async () => {
  for (const client of clients) client.close();
  await app.close();
});

function connect() {
  const ws = new WebSocket(`ws://127.0.0.1:${address.port}/signal`, {
    headers: { Authorization: `Bearer ${TOKEN}` }
  });
  clients.push(ws);
  return new Promise((resolve, reject) => {
    ws.once("open", () => resolve(ws));
    ws.once("error", reject);
  });
}

function nextMessage(ws) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error("message timeout")), 5000);
    ws.once("message", data => {
      clearTimeout(timer);
      resolve(JSON.parse(data.toString()));
    });
  });
}

test("requires a long authentication token", () => {
  assert.throws(() => createRendezvousServer({ token: "short" }), /at least 32 bytes/);
});

test("health endpoint reports service readiness", async () => {
  const response = await fetch(`http://127.0.0.1:${address.port}/healthz`);
  assert.equal(response.status, 200);
  assert.equal((await response.json()).status, "ok");
});

test("authenticated peers join and exchange bounded signaling messages", async () => {
  const alice = await connect();
  const bob = await connect();

  const aliceJoined = nextMessage(alice);
  alice.send(JSON.stringify({ type: "join", room: "test-room", peerId: "alice" }));
  assert.deepEqual((await aliceJoined).peers, []);

  const bobJoined = nextMessage(bob);
  const alicePeerJoined = nextMessage(alice);
  bob.send(JSON.stringify({ type: "join", room: "test-room", peerId: "bob" }));
  assert.deepEqual((await bobJoined).peers, ["alice"]);
  assert.deepEqual(await alicePeerJoined, { type: "peer-joined", peerId: "bob" });

  const bobOffer = nextMessage(bob);
  alice.send(JSON.stringify({ type: "offer", to: "bob", payload: { sdp: "test-offer" } }));
  assert.deepEqual(await bobOffer, {
    type: "offer", from: "alice", payload: { sdp: "test-offer" }
  });

  const bobLeft = nextMessage(bob);
  const alicePeerLeft = nextMessage(alice);
  bob.send(JSON.stringify({ type: "leave" }));
  assert.deepEqual(await bobLeft, { type: "left" });
  assert.deepEqual(await alicePeerLeft, { type: "peer-left", peerId: "bob" });
});


test("authenticated room directory lists only rooms opted into discovery", async () => {
  const publicPeer = await connect();
  const privatePeer = await connect();
  publicPeer.send(JSON.stringify({
    type: "join", room: "public-room", peerId: "public-peer", discoverable: true
  }));
  const joined = await nextMessage(publicPeer);
  assert.equal(joined.discoverable, true);

  privatePeer.send(JSON.stringify({
    type: "join", room: "private-room", peerId: "private-peer"
  }));
  const privateJoined = await nextMessage(privatePeer);
  assert.equal(privateJoined.discoverable, false);

  const denied = await fetch(
    `http://127.0.0.1:${address.port}/v1/discovery/rooms`
  );
  assert.equal(denied.status, 401);

  const response = await fetch(
    `http://127.0.0.1:${address.port}/v1/discovery/rooms`,
    { headers: { Authorization: `Bearer ${TOKEN}` } }
  );
  assert.equal(response.status, 200);
  const directory = await response.json();
  assert.equal(directory.version, 1);
  assert.deepEqual(directory.rooms.map(room => room.room), ["public-room"]);
  assert.equal(directory.rooms[0].peerCount, 1);
  assert.equal(typeof directory.rooms[0].updatedAt, "number");
});

test("rejects malformed or oversized signaling payloads", async () => {
  const peer = await connect();
  peer.send(JSON.stringify({ type: "join", room: "test-room-2", peerId: "peer" }));
  await nextMessage(peer);
  peer.send(JSON.stringify({ type: "offer", to: "peer", payload: { data: "x".repeat(13 * 1024) } }));
  assert.deepEqual(await nextMessage(peer), { type: "error", code: "signal_too_large" });
});
