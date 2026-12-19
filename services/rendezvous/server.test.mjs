import test from "node:test";
import assert from "node:assert/strict";
import crypto from "node:crypto";
import WebSocket from "ws";
import { createRendezvousServer } from "./server.mjs";

const TOKEN = "test-token-with-more-than-thirty-two-bytes";
let app;
let address;
const clients = [];

test.before(async () => {
  app = createRendezvousServer({ token: TOKEN, host: "127.0.0.1", port: 0,
    turnSharedSecret: "turn-shared-secret-with-at-least-32-bytes",
    turnUrls: ["turn:relay.example.test:3478?transport=udp", "turns:relay.example.test:5349?transport=tcp"],
    allowedOrigins: ["https://aurora.example.test"] });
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


async function connectAurora(clientId, targetId) {
  const ticketResponse = await fetch(`http://127.0.0.1:${address.port}/v1/signaling-ticket`, {
    method: "POST",
    headers: {
      Authorization: `Bearer ${TOKEN}`,
      Origin: "https://aurora.example.test",
      "content-type": "application/json"
    },
    body: JSON.stringify({ clientId })
  });
  assert.equal(ticketResponse.status, 200);
  const { ticket } = await ticketResponse.json();
  const ws = new WebSocket(`ws://127.0.0.1:${address.port}/signal`,
    ["chm-vc-signal-1", `vc-ticket.${ticket}`],
    { headers: { Origin: "https://aurora.example.test" } });
  clients.push(ws);
  await new Promise((resolve, reject) => {
    ws.once("open", resolve);
    ws.once("error", reject);
  });
  const ack = nextMessage(ws);
  ws.send(JSON.stringify({
    v: 1, type: "hello", schema: "chm-vc-signal-1",
    from: clientId, target: targetId,
    display_name: clientId, capabilities: ["audio", "chat"]
  }));
  assert.equal((await ack).type, "hello-ack");
  return ws;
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


test("browser CORS preflight accepts only configured HTTPS origins", async () => {
  const allowed = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/rooms`, {
    method: "OPTIONS",
    headers: {
      Origin: "https://aurora.example.test",
      "Access-Control-Request-Method": "GET",
      "Access-Control-Request-Headers": "authorization"
    }
  });
  assert.equal(allowed.status, 204);
  assert.equal(allowed.headers.get("access-control-allow-origin"), "https://aurora.example.test");

  const denied = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/rooms`, {
    method: "OPTIONS",
    headers: { Origin: "https://untrusted.example.test" }
  });
  assert.equal(denied.status, 403);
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



test("one-time tickets authenticate and relay Aurora chm-vc-signal-1 messages", async () => {
  const denied = await fetch(`http://127.0.0.1:${address.port}/v1/signaling-ticket`, {
    method: "POST",
    headers: { "content-type": "application/json" },
    body: JSON.stringify({ clientId: "client-a" })
  });
  assert.equal(denied.status, 401);

  const alice = await connectAurora("client-a", "client-b");
  const bob = await connectAurora("client-b", "client-a");

  const offerReceived = nextMessage(bob);
  alice.send(JSON.stringify({ v: 1, type: "offer", sdp: "offer-sdp" }));
  assert.deepEqual(await offerReceived, {
    v: 1, type: "offer", sdp: "offer-sdp", from: "client-a"
  });

  const answerReceived = nextMessage(alice);
  bob.send(JSON.stringify({ v: 1, type: "answer", sdp: "answer-sdp" }));
  assert.deepEqual(await answerReceived, {
    v: 1, type: "answer", sdp: "answer-sdp", from: "client-b"
  });

  const iceReceived = nextMessage(bob);
  alice.send(JSON.stringify({ v: 1, type: "ice", candidate: { candidate: "candidate:1" } }));
  assert.deepEqual(await iceReceived, {
    v: 1, type: "ice", candidate: { candidate: "candidate:1" }, from: "client-a"
  });
});


test("peer directory publishes the observed IP only after explicit discovery opt-in", async () => {
  const denied = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/peers`);
  assert.equal(denied.status, 401);

  const publish = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/peers`, {
    method: "POST",
    headers: { Authorization: `Bearer ${TOKEN}`, "content-type": "application/json" },
    body: JSON.stringify({
      peerId: "peer-a", clientId: "peer-a", displayName: "Peer A", discoverable: true,
      shareLocation: true, latitude: 50.85, longitude: 4.35
    })
  });
  assert.equal(publish.status, 200);
  const response = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/peers`, {
    headers: { Authorization: `Bearer ${TOKEN}` }
  });
  const directory = await response.json();
  assert.equal(directory.version, 1);
  assert.equal(directory.peers.length, 1);
  assert.equal(directory.peers[0].peerId, "peer-a");
  assert.equal(directory.peers[0].displayName, "Peer A");
  assert.equal(directory.peers[0].endpoint, "127.0.0.1");
  assert.equal(directory.peers[0].latitude, 50.85);
  assert.equal(directory.peers[0].longitude, 4.35);
  assert.equal(typeof directory.peers[0].lastSeenAt, "number");

  const invalidLocation = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/peers`, {
    method: "POST", headers: { Authorization: `Bearer ${TOKEN}`, "content-type": "application/json" },
    body: JSON.stringify({ peerId: "peer-b", clientId: "peer-b", discoverable: true,
      shareLocation: true, latitude: 120, longitude: 0 })
  });
  assert.equal(invalidLocation.status, 400);

  const withdraw = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/peers`, {
    method: "POST",
    headers: { Authorization: `Bearer ${TOKEN}`, "content-type": "application/json" },
    body: JSON.stringify({ peerId: "peer-a", clientId: "peer-a", discoverable: false })
  });
  assert.equal(withdraw.status, 200);
  const after = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/peers`, {
    headers: { Authorization: `Bearer ${TOKEN}` }
  });
  assert.deepEqual((await after.json()).peers, []);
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

  const publish = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/rooms`, {
    method: "POST",
    headers: { Authorization: `Bearer ${TOKEN}`, "content-type": "application/json" },
    body: JSON.stringify({ room: "shared-room", clientId: "client-a", discoverable: true })
  });
  assert.equal(publish.status, 200);
  const published = await publish.json();
  assert.equal(published.room, "shared-room");
  assert.ok(published.expiresAt > Date.now());

  const withPublished = await fetch(
    `http://127.0.0.1:${address.port}/v1/discovery/rooms`,
    { headers: { Authorization: `Bearer ${TOKEN}` } }
  );
  const listing = await withPublished.json();
  assert.deepEqual(listing.rooms.map(room => room.room), ["public-room", "shared-room"]);

  const unpublish = await fetch(`http://127.0.0.1:${address.port}/v1/discovery/rooms`, {
    method: "POST",
    headers: { Authorization: `Bearer ${TOKEN}`, "content-type": "application/json" },
    body: JSON.stringify({ room: "shared-room", clientId: "client-a", discoverable: false })
  });
  assert.equal(unpublish.status, 200);
  const afterUnpublish = await fetch(
    `http://127.0.0.1:${address.port}/v1/discovery/rooms`,
    { headers: { Authorization: `Bearer ${TOKEN}` } }
  );
  assert.deepEqual((await afterUnpublish.json()).rooms.map(room => room.room), ["public-room"]);
});


test("issues short-lived TURN REST credentials only to authenticated clients", async () => {
  const url = `http://127.0.0.1:${address.port}/v1/turn-credentials`;
  const denied = await fetch(url, {
    method: "POST",
    headers: { "content-type": "application/json" },
    body: JSON.stringify({ clientId: "client-1" })
  });
  assert.equal(denied.status, 401);

  const response = await fetch(url, {
    method: "POST",
    headers: {
      Authorization: `Bearer ${TOKEN}`,
      "content-type": "application/json"
    },
    body: JSON.stringify({ clientId: "client-1" })
  });
  assert.equal(response.status, 200);
  assert.equal(response.headers.get("cache-control"), "no-store");
  const data = await response.json();
  assert.equal(data.iceServers.length, 1);
  assert.deepEqual(data.iceServers[0].urls, [
    "turn:relay.example.test:3478?transport=udp",
    "turns:relay.example.test:5349?transport=tcp"
  ]);
  const [expiry] = data.iceServers[0].username.split(":");
  assert.equal(Number(expiry), data.expiresAt);
  assert.ok(data.expiresAt > Math.floor(Date.now() / 1000));
  assert.ok(data.expiresAt <= Math.floor(Date.now() / 1000) + 601);
  const expected = crypto.createHmac("sha1", "turn-shared-secret-with-at-least-32-bytes")
    .update(data.iceServers[0].username).digest("base64");
  assert.equal(data.iceServers[0].credential, expected);
  assert.equal(JSON.stringify(data).includes("turn-shared-secret"), false);
});

test("rejects malformed or oversized signaling payloads", async () => {
  const peer = await connect();
  peer.send(JSON.stringify({ type: "join", room: "test-room-2", peerId: "peer" }));
  await nextMessage(peer);
  peer.send(JSON.stringify({ type: "offer", to: "peer", payload: { data: "x".repeat(13 * 1024) } }));
  assert.deepEqual(await nextMessage(peer), { type: "error", code: "signal_too_large" });
});
