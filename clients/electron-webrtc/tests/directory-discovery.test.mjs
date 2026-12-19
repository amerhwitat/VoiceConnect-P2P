import test from "node:test";
import assert from "node:assert/strict";
import WebSocket from "ws";
import { randomUUID } from "node:crypto";
import { startServer } from "../server.js";

function waitForMessage(socket, predicate, timeoutMs = 5000) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      socket.off("message", onMessage);
      reject(new Error("Timed out waiting for VoiceConnect message"));
    }, timeoutMs);
    function onMessage(raw) {
      let message;
      try { message = JSON.parse(raw.toString()); } catch { return; }
      if (!predicate(message)) return;
      clearTimeout(timer);
      socket.off("message", onMessage);
      resolve(message);
    }
    socket.on("message", onMessage);
  });
}

async function connect(url) {
  const socket = new WebSocket(url);
  await new Promise((resolve, reject) => {
    socket.once("open", resolve);
    socket.once("error", reject);
  });
  return socket;
}

async function closeSocket(socket) {
  if (!socket || socket.readyState === WebSocket.CLOSED) return;
  await new Promise(resolve => { socket.once("close", resolve); socket.close(); });
}

test("invited room members can search only consented directory profiles and revocation removes results", async () => {
  const { server, port } = await startServer({ host: "127.0.0.1", port: 0 });
  const httpUrl = "http://127.0.0.1:" + port;
  const denied = await fetch(httpUrl + "/api/federation/peers?query=abc");
  assert.equal(denied.status, 401, "federation API must reject unauthenticated callers");
  const url = "ws://127.0.0.1:" + port + "/signal";
  const room = "directory-" + randomUUID().slice(0, 8);
  const userGuid = randomUUID();
  const nickname = "Probe" + randomUUID().slice(0, 8);
  let alice, bob;
  try {
    alice = await connect(url);
    const aliceJoined = waitForMessage(alice, m => m.type === "joined");
    alice.send(JSON.stringify({ type: "join", room }));
    await aliceJoined;

    bob = await connect(url);
    const bobJoined = waitForMessage(bob, m => m.type === "joined");
    bob.send(JSON.stringify({ type: "join", room }));
    await bobJoined;

    const saved = waitForMessage(bob, m => m.type === "profile-saved" && m.saved === true);
    bob.send(JSON.stringify({
      type: "profile", userGuid, nickname, avatar: "",
      saveLocally: true, shareAddress: false
    }));
    await saved;

    const found = waitForMessage(alice, m => m.type === "directory-results");
    alice.send(JSON.stringify({ type: "directory-search", query: nickname.slice(0, 8) }));
    const result = await found;
    assert.equal(result.serverScoped, true);
    assert.equal(result.peers.length, 1);
    assert.equal(result.peers[0].userGuid, userGuid);
    assert.equal(result.peers[0].nickname, nickname);
    assert.equal(result.peers[0].addressShared, false);
    assert.equal(Object.hasOwn(result.peers[0], "observedIp"), false);

    const revoked = waitForMessage(bob, m => m.type === "profile-saved" && m.saved === false);
    bob.send(JSON.stringify({
      type: "profile", userGuid, nickname, avatar: "",
      saveLocally: false, shareAddress: false
    }));
    await revoked;

    const empty = waitForMessage(alice, m => m.type === "directory-results");
    alice.send(JSON.stringify({ type: "directory-search", query: nickname.slice(0, 8) }));
    assert.deepEqual((await empty).peers, []);
  } finally {
    await closeSocket(alice);
    await closeSocket(bob);
    await new Promise(resolve => server.close(resolve));
  }
});
