import { deriveChatKey, encryptChatPayload, decryptChatPayload } from "./chat-crypto.js";
import { isValidPublicIp, buildInvitationLink } from "./invitation.js";
import { MAX_FILE_BYTES, FILE_CHUNK_BYTES, encodeBase64, decodeBase64, validateFileOffer, assembleFileChunks } from "./file-transfer.js";
const $ = (id) => document.getElementById(id);
// Only accept the bounded WebP data URLs produced by the local avatar uploader.
// Remote profile data must never become an arbitrary navigation or script-capable URL.
function safeAvatarSrc(value) {
  return typeof value === "string" && value.length <= 48000 &&
    /^data:image\/webp;base64,[A-Za-z0-9+/]+={0,2}$/.test(value)
    ? value : "avatar.svg";
}
const roomInput = $("room"), joinBtn = $("joinBtn"), leaveBtn = $("leaveBtn");
const startMediaBtn = $("startMediaBtn"), muteBtn = $("muteBtn"), cameraBtn = $("cameraBtn");
const localVideo = $("localVideo"), peersNode = $("peers"), shareScreenBtn = $("shareScreenBtn");

const VIDEO_DISPLAY_FILTERS = Object.freeze({
  none: "none",
  vivid: "saturate(1.35) contrast(1.08)",
  soft: "brightness(1.06) saturate(0.88)",
  mono: "grayscale(1)",
  sepia: "sepia(0.82) saturate(0.9)",
  cool: "saturate(0.92) hue-rotate(12deg) contrast(1.04)",
  warm: "sepia(0.18) saturate(1.12)",
  "high-contrast": "contrast(1.28) saturate(1.08)",
  "soft-blur": "blur(1.2px) brightness(1.04)"
});
function selectedVideoFilter() {
  return VIDEO_DISPLAY_FILTERS[$("videoEffect")?.value] || "none";
}
function applyDisplayVideoEffect() {
  const filter = selectedVideoFilter();
  document.querySelectorAll("#localVideo, #localScreenPreview, #peers video")
    .forEach(video => { video.style.filter = filter; });
}
$("videoEffect")?.addEventListener("change", applyDisplayVideoEffect);
$("audioEffect")?.addEventListener("change", async () => { try { await rebuildOutgoingAudioTrack(); status("Outgoing audio effect updated", !!roomName); } catch (error) { $("audioEffect").value="none"; try { await rebuildOutgoingAudioTrack(); } catch {} status(error.message, !!roomName); } });
$("applyVideoFilterToOutgoing")?.addEventListener("change", async () => {
  try { await rebuildOutgoingVideoTrack(); status($("applyVideoFilterToOutgoing").checked ? "Outgoing video filter enabled" : "Outgoing video filter disabled", !!roomName); }
  catch (error) { $("applyVideoFilterToOutgoing").checked = false; try { await rebuildOutgoingVideoTrack(); } catch {} status(error.message, !!roomName); }
});
window.addEventListener("pagehide", () => { if (outgoingFilterFrame) cancelAnimationFrame(outgoingFilterFrame); if (outgoingVideoStream) outgoingVideoStream.getTracks().forEach(track => track.stop()); if (outgoingAudioStream) outgoingAudioStream.getTracks().forEach(track => track.stop()); if (outgoingAudioContext) outgoingAudioContext.close().catch(()=>{}); });
const peerConnections = new Map(), peerProfiles = new Map(), pendingCandidates = new Map();
let socket = null, myId = null, roomName = null, localStream = null, screenStream = null, avatarData = "";
let outgoingVideoTrack = null, outgoingVideoStream = null, outgoingFilterCanvas = null, outgoingFilterContext = null, outgoingFilterFrame = 0;
let outgoingAudioTrack = null, outgoingAudioContext = null, outgoingAudioStream = null;
function activeCameraTrack() { return outgoingVideoTrack || localStream?.getVideoTracks()[0] || null; }
function activeMicrophoneTrack() { return outgoingAudioTrack || localStream?.getAudioTracks()[0] || null; }
async function rebuildOutgoingAudioTrack() {
  const sourceTrack = localStream?.getAudioTracks()[0] || null;
  const oldContext = outgoingAudioContext;
  const oldStream = outgoingAudioStream;
  if (!sourceTrack) {
    if (oldStream) oldStream.getTracks().forEach(track => track.stop());
    if (oldContext) await oldContext.close().catch(()=>{});
    outgoingAudioTrack = null; outgoingAudioContext = null; outgoingAudioStream = null;
    return null;
  }
  let nextTrack = sourceTrack, nextContext = null, nextStream = null;
  const effect = $("audioEffect")?.value || "none";
  if (sourceTrack && effect !== "none") {
    const AudioContextType = window.AudioContext || window.webkitAudioContext;
    if (!AudioContextType) throw new Error("This browser does not support the Web Audio processing pipeline.");
    nextContext = new AudioContextType();
    await nextContext.resume();
    const source = nextContext.createMediaStreamSource(new MediaStream([sourceTrack]));
    const nodes = [];
    const highpass = (frequency) => { const node=nextContext.createBiquadFilter(); node.type="highpass"; node.frequency.value=frequency; nodes.push(node); };
    const lowpass = (frequency) => { const node=nextContext.createBiquadFilter(); node.type="lowpass"; node.frequency.value=frequency; nodes.push(node); };
    const shelf = (type, frequency, gain) => { const node=nextContext.createBiquadFilter(); node.type=type; node.frequency.value=frequency; node.gain.value=gain; nodes.push(node); };
    const compressor = (threshold, ratio) => { const node=nextContext.createDynamicsCompressor(); node.threshold.value=threshold; node.knee.value=18; node.ratio.value=ratio; node.attack.value=0.004; node.release.value=0.18; nodes.push(node); };
    if (effect === "voice-clarity") { highpass(85); const presence=nextContext.createBiquadFilter(); presence.type="peaking"; presence.frequency.value=2800; presence.Q.value=1.1; presence.gain.value=2.5; nodes.push(presence); compressor(-25,3); }
    else if (effect === "warm") { highpass(65); shelf("lowshelf",160,2.5); shelf("highshelf",6500,-1.5); compressor(-23,2.5); }
    else if (effect === "telephone") { highpass(300); lowpass(3400); compressor(-26,3); }
    else if (effect === "broadcast") { highpass(75); compressor(-19,4); }
    let previous=source; for (const node of nodes) { previous.connect(node); previous=node; }
    nextStream=nextContext.createMediaStreamDestination(); previous.connect(nextStream);
    nextTrack=nextStream.stream.getAudioTracks()[0] || sourceTrack;
  }
  const replace = async sender => { if (sender && (sender.track?.kind === "audio" || sender.track === null)) await sender.replaceTrack(nextTrack); };
  if (directPeerConnection) await replace(directPeerConnection.getSenders().find(sender => sender.track?.kind === "audio" || sender.track === null));
  for (const item of peerConnections.values()) await replace(item.pc.getSenders().find(sender => sender.track?.kind === "audio" || sender.track === null));
  if (oldStream) oldStream.getTracks().forEach(track => track.stop());
  if (oldContext && oldContext !== nextContext) await oldContext.close().catch(()=>{});
  outgoingAudioTrack = nextTrack !== sourceTrack ? nextTrack : null;
  outgoingAudioContext = nextContext; outgoingAudioStream = nextStream;
  return nextTrack;
}
function stopOutgoingFilterPipeline() {
  if (outgoingFilterFrame) cancelAnimationFrame(outgoingFilterFrame);
  outgoingFilterFrame = 0;
  if (outgoingVideoStream) outgoingVideoStream.getTracks().forEach(track => track.stop());
  outgoingVideoStream = null; outgoingFilterCanvas = null; outgoingFilterContext = null; outgoingVideoTrack = null;
}
async function rebuildOutgoingVideoTrack() {
  const sourceTrack = localStream?.getVideoTracks()[0] || null;
  const oldStream = outgoingVideoStream;
  const oldFrame = outgoingFilterFrame;
  let nextTrack = sourceTrack;
  let nextStream = null, nextCanvas = null, nextContext = null, nextFrame = 0;
  if (sourceTrack && $("applyVideoFilterToOutgoing")?.checked) {
    const video = $("localVideo");
    if (video.readyState < HTMLMediaElement.HAVE_CURRENT_DATA) {
      await new Promise(resolve => {
        const done = () => { video.removeEventListener("loadeddata", done); resolve(); };
        video.addEventListener("loadeddata", done, { once: true });
        setTimeout(done, 2500);
      });
    }
    if (!video.videoWidth || !video.videoHeight || typeof HTMLCanvasElement.prototype.captureStream !== "function") {
      throw new Error("Outgoing video filters require a ready camera preview and canvas capture support.");
    }
    nextCanvas = document.createElement("canvas");
    nextCanvas.width = video.videoWidth; nextCanvas.height = video.videoHeight;
    nextContext = nextCanvas.getContext("2d", { alpha: false });
    if (!nextContext) throw new Error("Could not create the outgoing video filter canvas.");
    const fps = Math.max(15, Math.min(60, Number($("videoFrameRate")?.value) || 30));
    nextStream = nextCanvas.captureStream(fps);
    nextTrack = nextStream.getVideoTracks()[0] || null;
    if (!nextTrack) { nextStream.getTracks().forEach(track => track.stop()); throw new Error("The filtered video track could not be created."); }
    const draw = () => {
      if (!nextTrack || nextTrack.readyState !== "live") return;
      if (video.readyState >= HTMLMediaElement.HAVE_CURRENT_DATA) {
        nextContext.filter = selectedVideoFilter();
        nextContext.drawImage(video, 0, 0, nextCanvas.width, nextCanvas.height);
      }
      nextFrame = requestAnimationFrame(draw);
    };
    draw();
  }
  const replace = async sender => { if (sender && (sender.track?.kind === "video" || sender.track === null)) await sender.replaceTrack(nextTrack); };
  if (!screenStream && directPeerConnection) await replace(directPeerConnection.getSenders().find(sender => sender.track?.kind === "video" || sender.track === null));
  if (!screenStream) for (const item of peerConnections.values()) await replace(item.pc.getSenders().find(sender => sender.track?.kind === "video" || sender.track === null));
  if (oldStream) oldStream.getTracks().forEach(track => track.stop());
  if (oldFrame) cancelAnimationFrame(oldFrame);
  outgoingVideoTrack = nextTrack !== sourceTrack ? nextTrack : null;
  outgoingVideoStream = nextStream; outgoingFilterCanvas = nextCanvas; outgoingFilterContext = nextContext; outgoingFilterFrame = nextFrame;
  return nextTrack;
}

let reconnectTarget = null, reconnectTimer = null, reconnectAttempts = 0, manualLeave = false;
import { readStoredJson } from "./storage.js";
import { waitForIceGathering } from "./ice-gathering.js";
const savedProfile = readStoredJson(localStorage, "vc-profile", {});
const inviteParams = new URLSearchParams(location.search);
if (inviteParams.get("room")) $("room").value = inviteParams.get("room");
if (inviteParams.get("invite")) $("inviteToken").value = inviteParams.get("invite");
const sharedInviteParams = new URLSearchParams(location.hash.replace(/^#/, ""));
const sharedInviteIp = sharedInviteParams.get("shared-ip");
if (sharedInviteIp && isValidPublicIp(sharedInviteIp)) {
  $("sharedInviteIp").textContent = "The inviter voluntarily included this public IP: " + sharedInviteIp;
}
let checkedPublicIp = "";
$("checkPublicIpBtn").addEventListener("click", async () => {
  const button = $("checkPublicIpBtn");
  button.disabled = true;
  $("publicIpStatus").textContent = "Checking public address…";
  try {
    const response = await fetch("https://api64.ipify.org?format=json", { cache: "no-store", mode: "cors" });
    if (!response.ok) throw new Error("Public IP lookup service returned HTTP " + response.status);
    const data = await response.json();
    if (!isValidPublicIp(data.ip)) throw new Error("The lookup service returned an invalid IP address.");
    checkedPublicIp = data.ip;
    $("publicIpValue").value = checkedPublicIp;
    $("publicIpStatus").textContent = "Public address checked successfully.";
  } catch (error) {
    checkedPublicIp = "";
    $("publicIpValue").value = "";
    $("publicIpStatus").textContent = "Could not check IP: " + error.message;
  } finally {
    button.disabled = false;
  }
});
$("createInviteLinkBtn").addEventListener("click", () => {
  const room = $("room").value.trim();
  const token = $("inviteToken").value.trim();
  if (!/^[a-zA-Z0-9_-]{3,64}$/.test(room)) { status("Enter a valid room name before creating an invitation."); return; }
  if (!token) { status("Paste a valid room invitation token before creating a shareable invitation link."); return; }
  if ($("includeIpInInvite").checked && !checkedPublicIp) { status("Check your public IP first, or turn off IP inclusion."); return; }
  try {
    $("inviteLinkOutput").value = buildInvitationLink(location.href, room, token, {
      includeIp: $("includeIpInInvite").checked,
      publicIp: checkedPublicIp
    });
  } catch (error) { status(error.message); return; }
  $("copyInviteLinkBtn").disabled = false;
  status($("includeIpInInvite").checked ? "Invitation created with your public IP. Review it before sharing." : "Invitation created without your public IP.");
});
$("copyInviteLinkBtn").addEventListener("click", async () => {
  const value = $("inviteLinkOutput").value;
  if (!value) return;
  try {
    await navigator.clipboard.writeText(value);
    status("Invitation link copied. Share it only with people you trust.");
  } catch {
    $("inviteLinkOutput").focus();
    $("inviteLinkOutput").select();
    status("Clipboard unavailable. Select and copy the invitation link manually.");
  }
});

const userGuid = savedProfile.userGuid || crypto.randomUUID();
localStorage.setItem("vc-profile", JSON.stringify({...savedProfile, userGuid}));
let muted = false, cameraOff = false, encryptionKey = null;
const defaultIceServers = [
  { urls: "stun:stun.l.google.com:19302" },
  { urls: "stun:stun.cloudflare.com:3478" }
];
let serverIceServers = defaultIceServers, manualIceServers = [], iceTransportPolicy = "all";
let rtcConfig = { iceServers: serverIceServers, iceTransportPolicy };
$("userGuid").textContent = userGuid;
$("nickname").value = savedProfile.nickname || "";
$("savePeer").checked = savedProfile.savePeer === true;
if (savedProfile.avatar) { avatarData = savedProfile.avatar; const preview=$("avatarPreview"); preview.src=safeAvatarSrc(avatarData); preview.hidden=false; }
if ($("shareAddress")) $("shareAddress").checked = savedProfile.shareAddress === true;
function status(text, online = false) { $("statusText").textContent = text; $("statusDot").parentElement.classList.toggle("online", online); }
function send(data) { if (socket?.readyState === WebSocket.OPEN) socket.send(JSON.stringify(data)); }
function signal(to, payload) { send({ type: "signal", to, payload }); }
async function sendPeerOffer(id, pc, options = {}) {
  const record = peerConnections.get(id);
  if (!record || pc.signalingState !== "stable") return false;
  try {
    record.makingOffer = true;
    const offer = await pc.createOffer(options);
    await pc.setLocalDescription(offer);
    signal(id, { description: pc.localDescription });
    return true;
  } finally {
    record.makingOffer = false;
  }
}

async function encryptChatText(text) {
  if (!encryptionKey) {
    if ($("encryptionEnabled").checked) throw new Error("Wait for chat-key derivation to finish.");
    return { text, encrypted: false };
  }
  return encryptChatPayload(text, encryptionKey);
}
async function receiveChatMessage(message) {
  if (!message?.encrypted) { renderChat(message); return; }
  if (!encryptionKey) {
    renderChat({...message,text:"🔒 Encrypted message — enable chat encryption and enter the shared passphrase.",encrypted:true});
    return;
  }
  try {
    renderChat({...message,text:await decryptChatPayload(message,encryptionKey),encrypted:true});
  } catch {
    renderChat({...message,text:"🔒 Could not decrypt — passphrase mismatch or message authentication failed.",encrypted:true});
  }
}

function profile() { return { userGuid, nickname: $("nickname").value.trim().slice(0,32) || "Guest", avatar: avatarData, saveLocally: $("savePeer").checked, shareAddress: $("shareAddress")?.checked === true }; }
function sendProfile() { const p = profile(); localStorage.setItem("vc-profile", JSON.stringify({ userGuid, nickname:p.nickname, avatar:p.avatar, savePeer:p.saveLocally, shareAddress:p.shareAddress })); send({ type:"profile", ...p }); }

const knownPeers = new Map();
function renderKnownPeers() {
  const host = $("knownPeers");
  if (!host) return;
  host.replaceChildren();
  $("knownPeerCount").textContent = knownPeers.size + (knownPeers.size === 1 ? " saved" : " saved");
  if (!knownPeers.size) { const p=document.createElement("p"); p.className="hint"; p.textContent="No remembered peers yet."; host.append(p); return; }
  for (const peer of knownPeers.values()) {
    const row=document.createElement("div"); row.className="known-peer-row";
    const label=document.createElement("span"); label.textContent=(peer.nickname||"Peer")+" · "+peer.observedIp;
    const remove=document.createElement("button"); remove.type="button"; remove.className="secondary"; remove.textContent="Forget";
    remove.addEventListener("click",async()=>{ if(window.voiceConnectDesktop?.forgetPeer) await window.voiceConnectDesktop.forgetPeer(peer.userGuid); else { const list=JSON.parse(localStorage.getItem("vc-known-peers")||"[]").filter(x=>x.userGuid!==peer.userGuid); localStorage.setItem("vc-known-peers",JSON.stringify(list)); } knownPeers.delete(peer.userGuid); renderKnownPeers(); });
    row.append(label,remove); host.append(row);
  }
}
async function forgetKnownPeer(userGuid) {
  if (!userGuid || !knownPeers.has(userGuid)) return;
  knownPeers.delete(userGuid);
  renderKnownPeers();
  if (window.voiceConnectDesktop?.forgetPeer) await window.voiceConnectDesktop.forgetPeer(userGuid);
  else {
    const list=JSON.parse(localStorage.getItem("vc-known-peers")||"[]").filter(peer=>peer.userGuid!==userGuid);
    localStorage.setItem("vc-known-peers",JSON.stringify(list));
  }
}
async function loadKnownPeers() {
  try {
    const list=window.voiceConnectDesktop?.listKnownPeers ? await window.voiceConnectDesktop.listKnownPeers() : JSON.parse(localStorage.getItem("vc-known-peers")||"[]");
    for(const peer of list) if(peer?.userGuid && peer?.observedIp) knownPeers.set(peer.userGuid,peer);
  } catch(error) { console.warn("Known peer cache unavailable",error); }
  renderKnownPeers();
}
async function rememberPeer(id) {
  const peer=peerProfiles.get(id);
  if(!peer?.addressShared || !peer.observedIp) { status("This participant has not consented to share an IP address."); return; }
  const record={peerId:id,userGuid:peer.userGuid||id,nickname:peer.nickname||"Peer",avatar:peer.avatar||"",observedIp:peer.observedIp,room:roomName||""};
  if(window.voiceConnectDesktop?.rememberPeer) {
    const result=await window.voiceConnectDesktop.rememberPeer(record);
    if(!result?.ok) throw new Error(result?.error||"Could not save this peer");
  } else {
    const list=JSON.parse(localStorage.getItem("vc-known-peers")||"[]").filter(x=>x.userGuid!==record.userGuid);
    list.unshift({...record,lastSeen:new Date().toISOString()}); localStorage.setItem("vc-known-peers",JSON.stringify(list.slice(0,500)));
  }
  knownPeers.set(record.userGuid,{...record,lastSeen:new Date().toISOString()}); renderKnownPeers();
  status("Saved consenting peer to your local known-peers JSON cache.");
}

function renderDirectoryResults(peers, meta = {}) {
  const host=$("directoryResults"); if(!host)return; host.replaceChildren();
  const scope=document.createElement("p");scope.className="hint";
  scope.textContent=meta.federated
    ? "Searching this server and "+Number(meta.hubCount||0)+" configured trusted HTTPS directory hub(s)."
    : "Searching this signaling server's opt-in directory.";
  host.append(scope);
  if(!peers.length){const p=document.createElement("p");p.className="hint";p.textContent="No opted-in profiles matched that search.";host.append(p);return;}
  for(const peer of peers){
    const row=document.createElement("div");row.className="known-peer-row";
    const avatar=document.createElement("img");avatar.className="peer-avatar";avatar.src=safeAvatarSrc(peer.avatar);avatar.alt=(peer.nickname||"Peer")+" avatar";avatar.width=36;avatar.height=36;row.append(avatar);
    const label=document.createElement("span");
    label.textContent=(peer.nickname||"Peer")+" · "+(peer.userGuid||"").slice(0,8)+(peer.addressShared&&peer.observedIp?" · "+peer.observedIp:" · IP not shared");
    row.append(label);
    const copy=document.createElement("button");copy.type="button";copy.className="secondary";copy.textContent="Copy GUID";
    copy.addEventListener("click",async()=>{try{await navigator.clipboard.writeText(peer.userGuid||"");status("Peer GUID copied.");}catch{status("Clipboard permission unavailable.");}});
    row.append(copy);
    if(peer.addressShared&&peer.observedIp&&peer.peerId){
      peerProfiles.set(peer.peerId,peer);
      const remember=document.createElement("button");remember.type="button";remember.className="secondary";remember.textContent="Remember IP";
      remember.addEventListener("click",()=>rememberPeer(peer.peerId).catch(error=>status(error.message)));
      row.append(remember);
    }
    host.append(row);
  }
}

function makePeerCard(id, data = {}) {
  const card = document.createElement("article"); card.className = "peer-card";
  const head = document.createElement("div"); head.className = "peer-head";
  const avatar = document.createElement("img"); avatar.className = "peer-avatar"; avatar.alt = ""; avatar.src = safeAvatarSrc(data.avatar);
  const label = document.createElement("div"); label.className = "peer-label"; label.textContent = (data.nickname || "Peer") + " · " + (data.userGuid || id).slice(0,8) + (knownPeers.has(data.userGuid) ? " · Known" : "") + (data.addressShared && data.observedIp ? " · " + data.observedIp : "");
  head.append(avatar,label);
  const state = document.createElement("span"); state.className = "peer-connection-state"; state.textContent = "Discovered · connecting";
  const video = document.createElement("video"); video.autoplay = true; video.playsInline = true; video.style.filter = selectedVideoFilter();
  const remember=document.createElement("button"); remember.type="button"; remember.className="secondary"; remember.textContent="Remember peer"; remember.disabled=!data.addressShared; remember.addEventListener("click",()=>rememberPeer(id).catch(error=>status(error.message)));
  card.append(head,state,video,remember); peersNode.append(card);
  return { card, video, label, avatar, remember, state };
}
function updatePeerCard(id, data) {
  peerProfiles.set(id,data);
  if (data.profileUpdated && data.addressShared === false && data.userGuid) {
    forgetKnownPeer(data.userGuid).catch(error => console.warn("Could not apply peer address-sharing revocation", error));
  }
  const item=peerConnections.get(id); if(item){ item.label.textContent=(data.nickname || "Peer") + " · " + (data.userGuid || id).slice(0,8) + (knownPeers.has(data.userGuid) ? " · Known" : "") + (data.addressShared && data.observedIp ? " · " + data.observedIp : ""); item.avatar.src=safeAvatarSrc(data.avatar); item.remember.disabled=!data.addressShared; }
}
async function recoverPeerConnection(id, record) {
  const pc = record.pc;
  if (!peerConnections.has(id) || pc.connectionState === "closed" || manualLeave) return;
  // A stable tie-breaker makes only one side initiate ICE restarts, avoiding
  // simultaneous restart offers and offer glare.
  if (myId && myId.localeCompare(id) > 0) {
    record.state.textContent = "WebRTC · waiting for peer ICE restart";
    return;
  }
  if (record.restartTimer || record.restartInProgress) return;
  if (record.restartAttempts >= 3) {
    record.state.textContent = "WebRTC · failed; rejoin the room to retry";
    return;
  }
  const delays = [500, 1800, 5000];
  const delay = delays[record.restartAttempts] ?? 5000;
  record.restartTimer = setTimeout(async () => {
    record.restartTimer = null;
    if (!peerConnections.has(id) || pc.connectionState === "closed") return;
    if (pc.signalingState !== "stable") {
      if (record.restartAttempts < 3) recoverPeerConnection(id, record);
      return;
    }
    record.restartInProgress = true;
    record.restartAttempts += 1;
    try {
      pc.restartIce?.();
      await sendPeerOffer(id, pc, { iceRestart: true });
      record.state.textContent = "WebRTC · recovering ICE (" + record.restartAttempts + "/3)";
    } catch (error) {
      console.warn("ICE restart failed", id, error);
      record.state.textContent = "WebRTC · ICE restart failed";
      record.restartInProgress = false;
      if (record.restartAttempts < 3) recoverPeerConnection(id, record);
    } finally {
      record.restartInProgress = false;
    }
  }, delay);
}
async function createPeer(id, initiator, data = {}) {
  if(peerConnections.has(id)) return peerConnections.get(id).pc;
  const ui=makePeerCard(id,data), pc=new RTCPeerConnection(rtcConfig);
  const record={pc,...ui,fileChannel:null,restartAttempts:0,restartTimer:null,disconnectTimer:null,restartInProgress:false,makingOffer:false,ignoreOffer:false,isSettingRemoteAnswerPending:false,polite:Boolean(myId&&myId.localeCompare(id)>0)};
  peerConnections.set(id,record);
  pc.ondatachannel=event=>{if(event.channel.label==="voiceconnect-files"){record.fileChannel=event.channel;attachFileChannel(event.channel,id,data.nickname||"Room peer");}};
  if(initiator){record.fileChannel=pc.createDataChannel("voiceconnect-files");attachFileChannel(record.fileChannel,id,data.nickname||"Room peer");}
  const outboundVideoTrack = screenStream?.getVideoTracks()[0] || activeCameraTrack();
  if(outboundVideoTrack) pc.addTrack(outboundVideoTrack, screenStream || localStream);
  const microphoneTrack = activeMicrophoneTrack();
  if(microphoneTrack) pc.addTrack(microphoneTrack, localStream);
  if(screenStream) for(const track of screenStream.getAudioTracks().filter(track=>track.readyState==="live")) pc.addTrack(track, screenStream);
  record.remoteStream = new MediaStream();
  pc.ontrack=(event)=>{ if(event.track && !record.remoteStream.getTracks().some(track=>track.id===event.track.id)) record.remoteStream.addTrack(event.track); record.video.srcObject=record.remoteStream; };
  pc.onicecandidate=(event)=>{if(event.candidate)signal(id,{candidate:event.candidate});};
  pc.onconnectionstatechange=()=>{
    const state=pc.connectionState;
    record.state.textContent="WebRTC · "+state;
    if(state==="connected"){
      clearTimeout(record.disconnectTimer);clearTimeout(record.restartTimer);
      record.disconnectTimer=null;record.restartTimer=null;record.restartAttempts=0;
      pc.getStats().then(stats=>{
        const pair=[...stats.values()].find(item=>item.type==="candidate-pair"&&item.state==="succeeded"&&(item.selected||item.nominated));
        if(!pair)return;
        const local=stats.get(pair.localCandidateId),remote=stats.get(pair.remoteCandidateId);
        const route=[local?.candidateType,remote?.candidateType].filter(Boolean).join(" ↔ ");
        record.state.textContent="WebRTC · connected"+(route?" · "+route:"");
      }).catch(()=>{});
    }else if(state==="disconnected"){
      clearTimeout(record.disconnectTimer);
      record.disconnectTimer=setTimeout(()=>{if(pc.connectionState==="disconnected")recoverPeerConnection(id,record);},5000);
    }else if(state==="failed"){
      clearTimeout(record.disconnectTimer);recoverPeerConnection(id,record);
    }else if(state==="closed"){
      removePeer(id);
    }
  };
  pc.oniceconnectionstatechange=()=>{
    if(pc.iceConnectionState==="failed")recoverPeerConnection(id,record);
  };
  pc.onicecandidateerror=(event)=>console.warn("ICE candidate error",event.errorText);
  updatePeerCount();
  if(initiator)await sendPeerOffer(id,pc);
  return pc;
}
function removePeer(id){const item=peerConnections.get(id);if(!item)return;clearTimeout(item.restartTimer);clearTimeout(item.disconnectTimer);item.pc.close();item.card.remove();peerConnections.delete(id);pendingCandidates.delete(id);updatePeerCount();}
function updatePeerCount(){const n=peerConnections.size;$("peerCount").textContent=n+(n===1?" peer":" peers");if(!n)peersNode.innerHTML='<div class="empty panel">No remote peers discovered yet.</div>';}
async function handleSignal(from,payload){
  const pc=await createPeer(from,false,peerProfiles.get(from)||{});
  const record=peerConnections.get(from);
  if(payload.description){
    const description=payload.description;
    const readyForOffer=!record.makingOffer&&(pc.signalingState==="stable"||record.isSettingRemoteAnswerPending);
    const offerCollision=description.type==="offer"&&!readyForOffer;
    record.ignoreOffer=!record.polite&&offerCollision;
    if(record.ignoreOffer)return;
    if(offerCollision&&record.polite)await pc.setLocalDescription({type:"rollback"});
    record.isSettingRemoteAnswerPending=description.type==="answer";
    await pc.setRemoteDescription(description);
    record.isSettingRemoteAnswerPending=false;
    const queued=pendingCandidates.get(from)||[];
    for(const candidate of queued){try{await pc.addIceCandidate(candidate);}catch(error){if(!record.ignoreOffer)console.warn("Queued ICE candidate rejected",error);}}
    pendingCandidates.delete(from);
    if(description.type==="offer"){
      const answer=await pc.createAnswer();
      await pc.setLocalDescription(answer);
      signal(from,{description:pc.localDescription});
    }
  }else if(payload.candidate){
    if(record.ignoreOffer)return;
    if(pc.remoteDescription)try{await pc.addIceCandidate(payload.candidate);}catch(err){console.warn("ICE candidate rejected",err);}
    else{
      const q=pendingCandidates.get(from)||[];
      if(q.length>=256)q.shift();
      q.push(payload.candidate);
      pendingCandidates.set(from,q);
    }
  }
}
let directPeerConnection = null;
let directRemoteStream = null;
let directDataChannel = null;
let directRemoteProfile = {nickname:"Peer",avatar:""};

const outgoingFiles = new Map(), incomingFiles = new Map(), completedFiles = new Map();
function fileStatus(message){ $("fileTransferStatus").textContent=message; }
let completedBytes=0;
const MAX_COMPLETED_FILE_BYTES=50*1024*1024;
const INCOMING_OFFER_TIMEOUT_MS=2*60*1000;
const INCOMING_TRANSFER_TIMEOUT_MS=5*60*1000;
const COMPLETED_FILE_RETENTION_MS=10*60*1000;
function armIncomingTimeout(id,state,timeoutMs){
  clearTimeout(state.timeout);
  state.timeout=setTimeout(()=>{
    if(incomingFiles.get(id)!==state)return;
    incomingFiles.delete(id);
    state.row?.remove();
    try{if(state.channel.readyState==="open")state.channel.send(JSON.stringify({type:"file-cancel",id}));}catch{}
    fileStatus("An inactive incoming file transfer expired and its reserved memory was released.");
  },timeoutMs);
}
function discardCompletedFile(id){
  const item=completedFiles.get(id);if(!item)return;
  clearTimeout(item.timeout);
  completedFiles.delete(id);
  completedBytes=Math.max(0,completedBytes-item.bytes.byteLength);
  item.row?.remove();
}
function fileRow(container, title, detail) {
  const row=document.createElement("div");row.className="file-transfer-row";
  const info=document.createElement("div"),name=document.createElement("strong"),meta=document.createElement("span");
  name.textContent=title;meta.className="hint";meta.textContent=detail;info.append(name,meta);row.append(info);
  container.append(row);return row;
}
function connectedFileChannels(){
  const list=[];
  for(const [id,item] of peerConnections){const channel=item.fileChannel;if(channel?.readyState==="open")list.push({id,channel,label:peerProfiles.get(id)?.nickname||"Room peer"});}
  if(directDataChannel?.readyState==="open")list.push({id:"direct",channel:directDataChannel,label:directRemoteProfile.nickname||"Direct peer"});
  return list;
}
function refreshFileRecipients(){
  const select=$("fileRecipient"),current=select.value,channels=connectedFileChannels();
  select.replaceChildren();
  const all=document.createElement("option");all.value="all";all.textContent="All connected room peers";select.append(all);
  for(const peer of channels){const option=document.createElement("option");option.value=peer.id;option.textContent=peer.label+(peer.id==="direct"?" (direct)":"");select.append(option);}
  if([...select.options].some(option=>option.value===current))select.value=current;
  $("sendFileBtn").disabled=channels.length===0;
}
function attachFileChannel(channel,peerId,label){
  channel.binaryType="arraybuffer";
  channel.addEventListener("close",()=>cleanupFileTransfersForChannel(channel));
  channel.onmessage=async event=>{
    try{if(typeof event.data!=="string"||event.data.length>20000)return;const message=JSON.parse(event.data);if(message.type?.startsWith("file-"))await handleFileProtocol(message,channel,peerId,label);}
    catch(error){console.warn("File transfer message rejected",error);fileStatus("A file transfer message was invalid.");}
  };
  channel.addEventListener("open",refreshFileRecipients);channel.addEventListener("close",refreshFileRecipients);refreshFileRecipients();
}
function cleanupFileTransfersForChannel(channel){
  for(const [id,state] of incomingFiles){if(state.channel===channel){clearTimeout(state.timeout);state.row?.remove();incomingFiles.delete(id);}}
  for(const [id,state] of outgoingFiles){if(state.channel===channel){state.row.querySelector(".hint").textContent="Transfer interrupted: peer connection closed.";outgoingFiles.delete(id);}}
}
async function handleFileProtocol(message,channel,peerId,label){
  if(message.type==="file-offer"){
    const reservedBytes=[...incomingFiles.values()].reduce((sum,item)=>sum+item.offer.size,0);
    if(!validateFileOffer(message.offer)||incomingFiles.has(message.offer.id)||incomingFiles.size>=4||reservedBytes+completedBytes+message.offer.size>50*1024*1024)return;
    const state={offer:message.offer,chunks:new Array(message.offer.totalChunks),received:0,channel,peerId,label,accepted:false};
    incomingFiles.set(message.offer.id,state);
    const row=fileRow($("incomingFiles"),message.offer.name,label+" · "+(message.offer.size/1024/1024).toFixed(2)+" MB · waiting for approval");
    const actions=document.createElement("div");actions.className="actions";
    const accept=document.createElement("button");accept.className="primary";accept.textContent="Accept";
    const reject=document.createElement("button");reject.className="secondary";reject.textContent="Reject";
    actions.append(accept,reject);row.append(actions);state.row=row;state.meta=row.querySelector(".hint");
    armIncomingTimeout(message.offer.id,state,INCOMING_OFFER_TIMEOUT_MS);
    accept.addEventListener("click",()=>{state.accepted=true;accept.disabled=true;reject.disabled=true;armIncomingTimeout(message.offer.id,state,INCOMING_TRANSFER_TIMEOUT_MS);channel.send(JSON.stringify({type:"file-accept",id:message.offer.id}));state.meta.textContent="Receiving from "+label+" · 0%";fileStatus("Receiving "+message.offer.name);});
    reject.addEventListener("click",()=>{clearTimeout(state.timeout);channel.send(JSON.stringify({type:"file-reject",id:message.offer.id}));incomingFiles.delete(message.offer.id);row.remove();});
    return;
  }
  if(message.type==="file-accept"){
    const state=outgoingFiles.get(message.id);if(!state||state.channel!==channel)return;
    state.accepted=true;sendFileChunks(message.id,state).catch(error=>{fileStatus("File transfer failed: "+error.message);try{channel.send(JSON.stringify({type:"file-cancel",id:message.id}));}catch{}});
    return;
  }
  if(message.type==="file-reject"){
    const state=outgoingFiles.get(message.id);if(state){state.row.querySelector(".hint").textContent="Recipient rejected the file.";outgoingFiles.delete(message.id);}
    return;
  }
  if(message.type==="file-received"){
    const state=outgoingFiles.get(message.id);if(state&&state.channel===channel){state.row.querySelector(".hint").textContent="Delivered and SHA-256 verified by "+state.label+".";outgoingFiles.delete(message.id);}
    return;
  }
  if(message.type==="file-chunk"){
    const state=incomingFiles.get(message.id);if(!state?.accepted||state.channel!==channel)return;
    if(!Number.isSafeInteger(message.index)||message.index<0||message.index>=state.offer.totalChunks||state.chunks[message.index])return;
    const bytes=decodeBase64(message.data),expected=Math.min(FILE_CHUNK_BYTES,state.offer.size-message.index*FILE_CHUNK_BYTES);
    if(bytes.length!==expected){clearTimeout(state.timeout);channel.send(JSON.stringify({type:"file-cancel",id:message.id}));incomingFiles.delete(message.id);state.row.remove();return;}
    state.chunks[message.index]=bytes;state.received+=bytes.length;armIncomingTimeout(message.id,state,INCOMING_TRANSFER_TIMEOUT_MS);
    state.meta.textContent="Receiving from "+label+" · "+Math.floor(state.received/state.offer.size*100)+"%";
    return;
  }
  if(message.type==="file-complete"){
    const state=incomingFiles.get(message.id);if(!state?.accepted||state.channel!==channel)return;
    let bytes;
    try{bytes=assembleFileChunks(state.chunks,state.offer.size);}catch(error){clearTimeout(state.timeout);fileStatus("File incomplete; refusing to save.");try{channel.send(JSON.stringify({type:"file-cancel",id:message.id}));}catch{}incomingFiles.delete(message.id);state.row.remove();return;}
    const digest=Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",bytes)),v=>v.toString(16).padStart(2,"0")).join("");
    if(digest!==state.offer.sha256){clearTimeout(state.timeout);fileStatus("File integrity check failed; file discarded.");try{channel.send(JSON.stringify({type:"file-cancel",id:message.id}));}catch{}incomingFiles.delete(message.id);state.row.remove();return;}
    clearTimeout(state.timeout);
    if(completedBytes+bytes.byteLength>MAX_COMPLETED_FILE_BYTES){fileStatus("Completed-file memory limit reached; refusing additional file.");try{channel.send(JSON.stringify({type:"file-cancel",id:message.id}));}catch{}incomingFiles.delete(message.id);state.row.remove();return;}
    incomingFiles.delete(message.id);completedBytes+=bytes.byteLength;const completed={offer:state.offer,bytes,row:state.row,channel:state.channel,timeout:null};completedFiles.set(message.id,completed);
    completed.timeout=setTimeout(()=>discardCompletedFile(message.id),COMPLETED_FILE_RETENTION_MS);
    channel.send(JSON.stringify({type:"file-received",id:message.id}));
    state.meta.textContent="Received and SHA-256 verified. Choose where to save.";
    const save=document.createElement("button");save.className="primary";save.textContent="Save as…";state.row.append(save);
    save.addEventListener("click",()=>saveReceivedFile(message.id).catch(error=>fileStatus("Could not save file: "+error.message)));
    fileStatus("Received "+state.offer.name+" · integrity verified.");return;
  }
  if(message.type==="file-cancel"){
    const state=incomingFiles.get(message.id);if(state){clearTimeout(state.timeout);state.row.remove();incomingFiles.delete(message.id);}
    const completed=completedFiles.get(message.id);if(completed?.channel===channel)discardCompletedFile(message.id);
    const sent=outgoingFiles.get(message.id);if(sent){sent.row.querySelector(".hint").textContent="Transfer cancelled by recipient.";outgoingFiles.delete(message.id);}
  }
}
async function sendFileChunks(id,state){
  const {file,channel,offer,row}=state;
  for(let index=0;index<offer.totalChunks;index++){
    if(channel.readyState!=="open"||!outgoingFiles.has(id))throw new Error("Connection closed or transfer cancelled");
    while(channel.bufferedAmount>256*1024)await new Promise(resolve=>setTimeout(resolve,30));
    const bytes=new Uint8Array(await file.slice(index*FILE_CHUNK_BYTES,Math.min(file.size,(index+1)*FILE_CHUNK_BYTES)).arrayBuffer());
    channel.send(JSON.stringify({type:"file-chunk",id,index,data:encodeBase64(bytes)}));
    row.querySelector(".hint").textContent="Sending to "+state.label+" · "+Math.floor((index+1)/offer.totalChunks*100)+"%";
  }
  channel.send(JSON.stringify({type:"file-complete",id}));row.querySelector(".hint").textContent="Transferred; awaiting receiver integrity confirmation.";
}
async function startFileSend(){
  const file=$("filePicker").files?.[0];if(!file){fileStatus("Choose a file first.");return;}
  if(file.size>MAX_FILE_BYTES){fileStatus("Files are limited to 25 MB.");return;}
  const channels=connectedFileChannels().filter(peer=>$("fileRecipient").value==="all"?peer.id!=="direct":peer.id===$("fileRecipient").value);
  if(!channels.length){fileStatus("No connected recipient is available.");return;}
  const bytes=new Uint8Array(await file.arrayBuffer()),sha256=Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",bytes)),v=>v.toString(16).padStart(2,"0")).join("");
  for(const peer of channels){
    const id=crypto.randomUUID(),offer={id,name:file.name.replace(/[\\/\\\\]/g,"_").slice(0,255),size:file.size,type:file.type.slice(0,128),totalChunks:Math.ceil(file.size/FILE_CHUNK_BYTES),sha256};
    const row=fileRow($("fileTransferProgress"),offer.name,"Waiting for "+peer.label+" to accept · "+(file.size/1024/1024).toFixed(2)+" MB");
    outgoingFiles.set(id,{file,channel:peer.channel,offer,row,label:peer.label,accepted:false});
    peer.channel.send(JSON.stringify({type:"file-offer",offer}));
  }
  fileStatus("File offer sent. Waiting for recipient approval.");
}
async function saveReceivedFile(id){
  const item=completedFiles.get(id);if(!item)return;
  const {offer,bytes}=item;
  if(window.voiceConnectDesktop?.saveReceivedFile){
    const data=encodeBase64(bytes),result=await window.voiceConnectDesktop.saveReceivedFile({name:offer.name,data});
    if(result?.canceled)return;if(!result?.ok)throw new Error(result?.error||"Native save failed");
  }else if(window.showSaveFilePicker){
    const handle=await window.showSaveFilePicker({suggestedName:offer.name});
    const writable=await handle.createWritable();await writable.write(new Blob([bytes],{type:offer.type||"application/octet-stream"}));await writable.close();
  }else{
    const url=URL.createObjectURL(new Blob([bytes],{type:offer.type||"application/octet-stream"}));
    const anchor=document.createElement("a");anchor.href=url;anchor.download=offer.name;anchor.click();setTimeout(()=>URL.revokeObjectURL(url),30000);
  }
  discardCompletedFile(id);fileStatus("Saved "+offer.name+".");
}
$("sendFileBtn").addEventListener("click",()=>startFileSend().catch(error=>fileStatus(error.message)));

function directStatus(message){ $("directStatus").textContent=message; }
function sendDirectProfile(){
  if(directDataChannel?.readyState==="open"){
    const p=profile();
    directDataChannel.send(JSON.stringify({type:"profile",nickname:p.nickname,avatar:p.avatar,userGuid:p.userGuid}));
  }
}
function attachDirectDataChannel(channel){
  directDataChannel=channel;
  channel.onopen=()=>{
    directStatus("Direct peer connection established. Media and chat travel peer-to-peer.");
    sendDirectProfile();refreshFileRecipients();
  };
  channel.onclose=()=>{cleanupFileTransfersForChannel(channel);directStatus("Direct data channel closed.");refreshFileRecipients();};
  channel.onmessage=async event=>{
    try{
      if(typeof event.data!=="string"||event.data.length>20000)return;
      const msg=JSON.parse(event.data);
      if(msg.type?.startsWith("file-")){await handleFileProtocol(msg,channel,"direct",directRemoteProfile.nickname);return;}
      if(msg.type==="profile"){
        directRemoteProfile={nickname:String(msg.nickname||"Peer").slice(0,32),avatar:typeof msg.avatar==="string"?msg.avatar:"",userGuid:msg.userGuid||""};
        $("directRemoteNickname").textContent=directRemoteProfile.nickname;
        $("directRemoteAvatar").src=safeAvatarSrc(directRemoteProfile.avatar);
      }
      if(msg.type==="chat")await receiveChatMessage({...msg,nickname:msg.nickname||directRemoteProfile.nickname,timestamp:msg.timestamp||new Date().toISOString(),avatar:msg.avatar||directRemoteProfile.avatar});
    }
    catch{console.warn("Invalid direct data-channel message");}
  };
}
async function refreshServerIceConfiguration() {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 3000);
  try {
    const response = await fetch("/api/ice-servers", { cache: "no-store", signal: controller.signal });
    if (response.ok) {
      const config = await response.json();
      if (Array.isArray(config.iceServers) && config.iceServers.length) serverIceServers = config.iceServers;
    }
  } catch (error) {
    // A standalone file/desktop build may have no signaling service. Keep
    // explicitly configured manual TURN entries and the public STUN fallback.
    console.warn("Server-issued ICE configuration is unavailable", error);
  } finally { clearTimeout(timeout); }
  rtcConfig = { iceServers: [...serverIceServers, ...manualIceServers], iceTransportPolicy };
  return rtcConfig;
}
async function makeDirectPeer(initiator){
  await refreshServerIceConfiguration();
  if(directPeerConnection)directPeerConnection.close();
  const pc=new RTCPeerConnection(rtcConfig);
  directPeerConnection=pc;
  watchDirectIceUpdates(pc);
  pc.addEventListener("icecandidateerror",event=>{
    const detail=String(event.errorText||"ICE server did not respond").slice(0,180);
    directStatus("ICE server error "+(event.errorCode||"")+": "+detail+". Check STUN/TURN reachability and firewall rules.");
    console.warn("Direct ICE candidate error",event.errorCode,event.url,event.errorText);
  });
  pc.addEventListener("iceconnectionstatechange",()=>{
    if(pc.iceConnectionState==="failed") directStatus("ICE connectivity checks failed. A TURN relay may be required; configure reachable TURN/TLS credentials and retry.");
    else if(pc.iceConnectionState==="checking") directStatus("ICE candidates gathered; testing direct and relay paths…");
  });
  directRemoteStream = new MediaStream();
  pc.ontrack=event=>{if(event.track && !directRemoteStream.getTracks().some(track=>track.id===event.track.id)) directRemoteStream.addTrack(event.track); $("directRemoteVideo").srcObject=directRemoteStream;};
  pc.onconnectionstatechange=()=>{
    directStatus("Direct connection: "+pc.connectionState);
    if(pc.connectionState==="connected")pc.getStats().then(stats=>{
      const pair=[...stats.values()].find(item=>item.type==="candidate-pair"&&item.state==="succeeded"&&(item.selected||item.nominated));
      if(!pair)return;
      const local=stats.get(pair.localCandidateId),remote=stats.get(pair.remoteCandidateId);
      const route=[local?.candidateType,remote?.candidateType].filter(Boolean).join(" ↔ ");
      directStatus("Direct connection: connected"+(route?" · "+route:""));
    }).catch(()=>{});
  };
  if(initiator)attachDirectDataChannel(pc.createDataChannel("voiceconnect-chat"));
  else pc.ondatachannel=event=>attachDirectDataChannel(event.channel);
  // Reserve a video media section up front so later screen sharing can replace
  // the track without a second signaling round-trip.
  const videoTransceiver=pc.addTransceiver("video",{direction:"sendrecv"});
  await videoTransceiver.sender.replaceTrack(screenStream?.getVideoTracks()[0] || activeCameraTrack());
  if(activeMicrophoneTrack())pc.addTrack(activeMicrophoneTrack(),localStream);
  if(screenStream)for(const track of screenStream.getAudioTracks().filter(track=>track.readyState==="live"))pc.addTrack(track,screenStream);
  return pc;
}
function watchDirectIceUpdates(pc){
  pc.addEventListener("icecandidate", event => {
    if(directPeerConnection!==pc) return;
    const output=$("directSignalOutput");
    if(output.value) output.value=JSON.stringify(pc.localDescription);
    if(!event.candidate && pc.iceGatheringState==="complete") {
      directStatus("ICE gathering completed. The connection text is up to date; copy it again before sending.");
    }
  });
}
async function gatherDirectDescription(pc, label){
  const result=await waitForIceGathering(pc);
  $("directSignalOutput").value=JSON.stringify(pc.localDescription);
  if(result.complete) {
    directStatus(label+" ready. "+result.candidateCount+" ICE candidate(s) gathered. Copy and send it privately.");
  } else {
    directStatus(label+" ready with "+result.candidateCount+" candidate(s), but STUN gathering is delayed. Keep this window open; the connection text updates as more candidates arrive. Copy it again before sending.");
  }
  return result;
}
let directRenegotiationPending = false;
async function renegotiateDirectPeer() {
  const pc=directPeerConnection;
  if(!pc) return;
  if(pc.signalingState!=="stable") {
    if(!directRenegotiationPending) {
      directRenegotiationPending = true;
      const retry = () => {
        if(pc.signalingState!=="stable") return;
        pc.removeEventListener("signalingstatechange", retry);
        directRenegotiationPending = false;
        renegotiateDirectPeer();
      };
      pc.addEventListener("signalingstatechange", retry);
    }
    directStatus("Media track added. Waiting for the current negotiation to finish before creating an updated offer…");
    return;
  }
  try { await pc.setLocalDescription(await pc.createOffer()); await gatherDirectDescription(pc,"Updated direct offer"); directStatus("Updated direct offer ready. Exchange the new connection text with your peer to apply the media change."); }
  catch(error) { directStatus("Could not renegotiate direct media: "+error.message); }
}
async function createDirectOffer(){
  const pc=await makeDirectPeer(true);
  await pc.setLocalDescription(await pc.createOffer());
  directStatus("Gathering connection candidates. Keep this window open…");
  await gatherDirectDescription(pc,"Offer");
}
async function createDirectAnswer(){
  const offerText=$("directOfferInput").value.trim();
  if(!offerText)throw new Error("Paste the caller's offer first.");
  const offer=JSON.parse(offerText);
  if(offer.type!=="offer"||!offer.sdp)throw new Error("The supplied text is not a valid WebRTC offer.");
  const pc=await makeDirectPeer(false);
  await pc.setRemoteDescription(offer);
  await pc.setLocalDescription(await pc.createAnswer());
  directStatus("Gathering connection candidates. Keep this window open…");
  await gatherDirectDescription(pc,"Answer");
}
async function applyDirectAnswer(){
  if(!directPeerConnection)throw new Error("Create an offer before applying an answer.");
  const answer=JSON.parse($("directOfferInput").value.trim());
  if(answer.type!=="answer"||!answer.sdp)throw new Error("The supplied text is not a valid WebRTC answer.");
  await directPeerConnection.setRemoteDescription(answer);
  directStatus("Answer applied. Establishing direct peer connection…");
}
function resetDirectConnection(){
  directDataChannel?.close();directDataChannel=null;
  directPeerConnection?.close();directPeerConnection=null;
  $("directRemoteVideo").srcObject=null;
  $("directOfferInput").value="";$("directSignalOutput").value="";
  directRemoteProfile={nickname:"Peer",avatar:""};$("directRemoteNickname").textContent="Waiting for participant";$("directRemoteAvatar").src="avatar.svg";directStatus("Direct connection reset.");
}
$("directCreateOffer").addEventListener("click",()=>createDirectOffer().catch(e=>directStatus(e.message)));
$("directCreateAnswer").addEventListener("click",()=>createDirectAnswer().catch(e=>directStatus(e.message)));
$("directApplyAnswer").addEventListener("click",()=>applyDirectAnswer().catch(e=>directStatus(e.message)));
$("directReset").addEventListener("click",resetDirectConnection);
$("directCopyOutput").addEventListener("click",async()=>{if(!$("directSignalOutput").value)return;try{await navigator.clipboard.writeText($("directSignalOutput").value);directStatus("Connection text copied.");}catch{directStatus("Clipboard unavailable; select and copy the text manually.");}});
function scheduleSignalingReconnect() {
  if (manualLeave || !reconnectTarget || reconnectTimer) return;
  const delays = [1000, 2000, 4000, 8000, 15000, 30000];
  const delay = delays[Math.min(reconnectAttempts, delays.length - 1)];
  reconnectAttempts += 1;
  status("Signaling interrupted · reconnecting in " + Math.ceil(delay / 1000) + "s");
  reconnectTimer = setTimeout(async () => {
    reconnectTimer = null;
    try {
      await connectSignaling();
      reconnectAttempts = 0;
      status("Reconnected · discovering peers", true);
    } catch (error) {
      console.warn("Signaling reconnect failed", error);
      scheduleSignalingReconnect();
    }
  }, delay);
}
async function connectSignaling(){
  await refreshServerIceConfiguration();
  return new Promise((resolve,reject)=>{
  const scheme=location.protocol==="https:"?"wss:":"ws:";
  const activeSocket=new WebSocket(scheme+"//"+location.host+"/signal");
  socket=activeSocket;
  const timeout=setTimeout(()=>{reject(new Error("Signaling server timed out"));activeSocket.close();},10000);
  activeSocket.onmessage=async(event)=>{
    let msg;
    try { msg=JSON.parse(event.data); }
    catch { console.warn("Ignoring malformed signaling message"); return; }
    if(msg.type==="welcome")myId=msg.peerId;
    if(msg.type==="joined"){
      clearTimeout(timeout);roomName=msg.room;
      reconnectTarget={room:msg.room,inviteToken:$("inviteToken").value.trim(),everJoined:true};
      reconnectAttempts=0;status("Discovering peers · "+roomName,true);joinBtn.disabled=true;leaveBtn.disabled=false;roomInput.disabled=true;shareScreenBtn.disabled=!localStream;$("saveProfileBtn").disabled=false;$("directorySearchBtn").disabled=false;
      for(const p of msg.peers){peerProfiles.set(p.peerId,p);await createPeer(p.peerId,true,p);}sendProfile();resolve();
    }
    if(msg.type==="peer-joined"){peerProfiles.set(msg.peer.peerId,msg.peer);status("Peer discovered · "+msg.peer.nickname,true);await createPeer(msg.peer.peerId,false,msg.peer);}
    if(msg.type==="peer-profile")updatePeerCard(msg.peer.peerId,msg.peer);
    if(msg.type==="peer-exchange"){for(const peer of msg.peers||[]){peerProfiles.set(peer.peerId,peer);updatePeerCard(peer.peerId,peer);}}
    if(msg.type==="directory-results")renderDirectoryResults(msg.peers||[],msg);
    if(msg.type==="peer-left"){removePeer(msg.peerId);peerProfiles.delete(msg.peerId);status("Peer left · "+roomName,true);}
    if(msg.type==="signal")await handleSignal(msg.from,msg.payload);
    if(msg.type==="chat")await receiveChatMessage(msg.message);
    if(msg.type==="profile-saved")$("profileStatus").textContent=msg.saved?"Profile saved to this host opt-in directory. IP is retained only if address sharing is enabled.":"Profile active for this session; server-side directory persistence is off.";
    if(msg.type==="error")status(msg.message);
  };
  activeSocket.onerror=()=>{clearTimeout(timeout);reject(new Error("Could not connect to signaling service"));};
  activeSocket.onclose=()=>{
    clearTimeout(timeout);
    if(socket===activeSocket)socket=null;
    if(reconnectTarget?.everJoined&&!manualLeave){
      const target={...reconnectTarget};cleanupRoom();
      reconnectTarget=target;roomInput.value=target.room;$("inviteToken").value=target.inviteToken||"";
      joinBtn.disabled=true;leaveBtn.disabled=false;roomInput.disabled=true;
      scheduleSignalingReconnect();
    }else if(roomName)cleanupRoom();
  };
  activeSocket.onopen=()=>send({type:"join",room:reconnectTarget?.room||roomInput.value.trim(),inviteToken:reconnectTarget?.inviteToken??$("inviteToken").value.trim()});
});}
async function startMedia(){
  if(!navigator.mediaDevices?.getUserMedia)throw new Error("Camera/microphone requires HTTPS or localhost.");
  const allowCamera=window.confirm("Allow VoiceConnect to access your CAMERA?\n\nYour camera turns on only after you approve this request and your operating system/browser grants access. Video is shared with participants in the room when you join. You can turn it off at any time.");
  const allowMicrophone=window.confirm("Allow VoiceConnect to access your MICROPHONE?\n\nYour microphone audio is shared with participants in the room when you join. You can mute it at any time.");
  if(!allowCamera&&!allowMicrophone)throw new Error("Camera and microphone access were not granted.");
  if(window.voiceConnectDesktop?.requestMediaConsent){
    if(allowCamera)await window.voiceConnectDesktop.requestMediaConsent("camera");
    if(allowMicrophone)await window.voiceConnectDesktop.requestMediaConsent("microphone");
  }
  const videoId=$("cameraSelect").value||undefined,audioId=$("micSelect").value||undefined;
  const audioPrefs={
    echoCancellation:$("echoCancellation")?.checked!==false,
    noiseSuppression:$("noiseSuppression")?.checked!==false,
    autoGainControl:$("autoGainControl")?.checked!==false
  };
  const audio=allowMicrophone?(audioId?{deviceId:{exact:audioId},...audioPrefs}:audioPrefs):false;
  const targetHeight=Math.max(480,Math.min(1080,Number($("videoResolution")?.value)||720));
  const targetFps=Math.max(15,Math.min(60,Number($("videoFrameRate")?.value)||30));
  const videoPrefs={width:{ideal:Math.round(targetHeight*16/9)},height:{ideal:targetHeight},frameRate:{ideal:targetFps,max:targetFps}};
  const video=allowCamera?(videoId?{deviceId:{exact:videoId},...videoPrefs}:videoPrefs):false;
  localStream=await navigator.mediaDevices.getUserMedia({audio,video});
  localVideo.srcObject=localStream;
  await localVideo.play().catch(()=>{});
  applyDisplayVideoEffect();
  await rebuildOutgoingVideoTrack();
  await rebuildOutgoingAudioTrack();
  if(directPeerConnection)for(const track of localStream.getTracks()){
    if(track.kind==="video"){
      const sender=directPeerConnection.getSenders().find(s=>s.track?.kind==="video"||s.track===null);
      if(sender)await sender.replaceTrack(activeCameraTrack());else if(activeCameraTrack())directPeerConnection.addTrack(activeCameraTrack(),localStream);
    }else if(track.kind==="audio")directPeerConnection.addTrack(activeMicrophoneTrack(),localStream);
  }
  for(const [id,{pc}] of peerConnections){for(const track of localStream.getTracks()){if(track.kind==="video"){if(activeCameraTrack())pc.addTrack(activeCameraTrack(),localStream);}else if(track.kind==="audio"){if(activeMicrophoneTrack())pc.addTrack(activeMicrophoneTrack(),localStream);}}await sendPeerOffer(id,pc);}
  $("mediaState").textContent=[allowCamera?"Camera":"",allowMicrophone?"microphone":""].filter(Boolean).join(" & ")+" active";muteBtn.disabled=!allowMicrophone;cameraBtn.disabled=!allowCamera;shareScreenBtn.disabled=false;startMediaBtn.disabled=true;await refreshDevices();
}
async function refreshDevices(){if(!navigator.mediaDevices?.enumerateDevices)return;const devices=await navigator.mediaDevices.enumerateDevices();for(const[kind,id]of[["videoinput","cameraSelect"],["audioinput","micSelect"]]){const select=$(id),selected=select.value;select.replaceChildren(new Option(kind==="videoinput"?"Default camera":"Default microphone",""));devices.filter(d=>d.kind===kind).forEach((d,i)=>select.add(new Option(d.label||kind+" "+(i+1),d.deviceId)));if([...select.options].some(o=>o.value===selected))select.value=selected;}}

async function renegotiatePeer(id, pc) {
  try { await sendPeerOffer(id, pc); }
  catch (err) { console.warn("Peer renegotiation failed", id, err); }
}
async function startScreenShare() {
  if (!navigator.mediaDevices?.getDisplayMedia) throw new Error("Screen sharing is not supported by this browser.");
  const approved=window.confirm("Allow VoiceConnect to share your DESKTOP or an application window?\n\nThe next system picker lets you choose exactly what to share. If offered, you may separately choose whether to include system audio. Nothing is captured until you approve and select a source. You can stop sharing at any time.");
  if(!approved)throw new Error("Desktop sharing was not approved.");
  if(window.voiceConnectDesktop?.requestMediaConsent){
    const granted=await window.voiceConnectDesktop.requestMediaConsent("screen");
    if(!granted)throw new Error("Desktop sharing permission was not granted by the application.");
  }
  try {
    screenStream = await navigator.mediaDevices.getDisplayMedia({ video: { frameRate: { ideal: 15, max: 30 } }, audio: true });
  } catch (error) {
    if(window.voiceConnectDesktop?.revokeMediaConsent)await window.voiceConnectDesktop.revokeMediaConsent("screen");
    throw error;
  }
  const track = screenStream.getVideoTracks()[0];
  if(!track) { screenStream.getTracks().forEach(item=>item.stop()); screenStream=null; throw new Error("The selected source did not provide a video track."); }
  $("localScreenPreview").srcObject = screenStream;
  $("localScreenPreview").hidden = false;
  if(directPeerConnection){const videoTransceiver=directPeerConnection.getTransceivers().find(t=>t.receiver.track.kind==="video");if(videoTransceiver)await videoTransceiver.sender.replaceTrack(track);else directPeerConnection.addTrack(track,screenStream);for(const audioTrack of screenStream.getAudioTracks().filter(track=>track.readyState==="live"))directPeerConnection.addTrack(audioTrack,screenStream);if(screenStream.getAudioTracks().length)await renegotiateDirectPeer();}
  for (const [id, item] of peerConnections) {
    const sender = item.pc.getSenders().find(s => s.track?.kind === "video");
    if (sender) await sender.replaceTrack(track);
    else item.pc.addTrack(track, screenStream);
    for(const audioTrack of screenStream.getAudioTracks().filter(track=>track.readyState==="live")) item.pc.addTrack(audioTrack,screenStream);
    await renegotiatePeer(id, item.pc);
  }
  track.addEventListener("ended", stopScreenShare, { once: true });
  shareScreenBtn.textContent = "Stop sharing";
  status(screenStream.getAudioTracks().some(track=>track.readyState==="live") ? "Sharing screen with system audio" : "Sharing screen (system audio unavailable or not selected)", true);
}
async function stopScreenShare() {
  if (!screenStream) return;
  const old = screenStream;
  screenStream = null;
  if(directPeerConnection) for(const sender of directPeerConnection.getSenders()) { if(old.getAudioTracks().includes(sender.track)) directPeerConnection.removeTrack(sender); else if(old.getVideoTracks().includes(sender.track)) await sender.replaceTrack(activeCameraTrack()); }
  for(const item of peerConnections.values()) for(const sender of item.pc.getSenders()) { if(old.getAudioTracks().includes(sender.track)) item.pc.removeTrack(sender); else if(old.getVideoTracks().includes(sender.track)) await sender.replaceTrack(activeCameraTrack()); }
  if(directPeerConnection && old.getAudioTracks().length) await renegotiateDirectPeer();
  old.getTracks().forEach(t => t.stop());
  if(window.voiceConnectDesktop?.revokeMediaConsent)await window.voiceConnectDesktop.revokeMediaConsent("screen");
  $("localScreenPreview").srcObject = null;
  $("localScreenPreview").hidden = true;
  const cameraTrack = activeCameraTrack();
  if(directPeerConnection){const videoTransceiver=directPeerConnection.getTransceivers().find(t=>t.receiver.track.kind==="video");if(videoTransceiver)await videoTransceiver.sender.replaceTrack(cameraTrack);}
  for (const [id, item] of peerConnections) {
    const sender = item.pc.getSenders().find(s => s.track?.kind === "video");
    if (sender && cameraTrack) await sender.replaceTrack(cameraTrack);
    else if (sender && !cameraTrack) { try { item.pc.removeTrack(sender); } catch {} }
    await renegotiatePeer(id, item.pc);
  }
  shareScreenBtn.textContent = "Share screen";
  status("Screen sharing stopped", !!roomName);
}
shareScreenBtn.addEventListener("click", async () => {
  try { if (screenStream) await stopScreenShare(); else await startScreenShare(); }
  catch (err) { status(err.message, !!roomName); }
});

function cleanupRoom(){for(const id of[...peerConnections.keys()])removePeer(id);peerProfiles.clear();if(screenStream){screenStream.getTracks().forEach(t=>t.stop());screenStream=null;}if(window.voiceConnectDesktop?.revokeMediaConsent)window.voiceConnectDesktop.revokeMediaConsent("screen").catch(error=>console.warn("Could not revoke screen-share consent",error)); $("localScreenPreview").srcObject=null;$("localScreenPreview").hidden=true;shareScreenBtn.disabled=true;shareScreenBtn.textContent="Share screen";roomName=null;joinBtn.disabled=false;leaveBtn.disabled=true;roomInput.disabled=false;$("saveProfileBtn").disabled=true;$("directorySearchBtn").disabled=true;$("directoryResults").replaceChildren(Object.assign(document.createElement("p"),{className:"hint",textContent:"Join a room to search the opt-in directory."}));status("Offline");updatePeerCount();}
function leaveRoom(){manualLeave=true;clearTimeout(reconnectTimer);reconnectTimer=null;reconnectTarget=null;reconnectAttempts=0;if(screenStream)stopScreenShare();send({type:"leave"});socket?.close();socket=null;cleanupRoom();}
joinBtn.addEventListener("click",async()=>{try{manualLeave=false;reconnectAttempts=0;reconnectTarget={room:roomInput.value.trim(),inviteToken:$("inviteToken").value.trim(),everJoined:false};joinBtn.disabled=true;status("Connecting…");await connectSignaling();}catch(err){status(err.message);if(!reconnectTarget?.everJoined)reconnectTarget=null;joinBtn.disabled=false;socket?.close();socket=null;}});
leaveBtn.addEventListener("click",leaveRoom);
startMediaBtn.addEventListener("click",async()=>{try{await startMedia();}catch(err){status(err.message);}});
muteBtn.addEventListener("click",()=>{muted=!muted;localStream?.getAudioTracks().forEach(t=>t.enabled=!muted);muteBtn.textContent=muted?"Unmute mic":"Mute mic";});
cameraBtn.addEventListener("click",()=>{cameraOff=!cameraOff;localStream?.getVideoTracks().forEach(t=>t.enabled=!cameraOff);cameraBtn.textContent=cameraOff?"Turn camera on":"Turn camera off";});
$("saveProfileBtn").addEventListener("click",()=>{sendProfile();sendDirectProfile();$("profileStatus").textContent="Profile updated. Your IP is shared only if you explicitly enabled address sharing.";});
$("shareAddress").addEventListener("change",()=>{const p=profile();localStorage.setItem("vc-profile",JSON.stringify({userGuid,nickname:p.nickname,avatar:p.avatar,savePeer:p.saveLocally,shareAddress:p.shareAddress}));if(roomName)sendProfile();});
$("nickname").addEventListener("change",()=>{const p=profile();localStorage.setItem("vc-profile",JSON.stringify({userGuid,nickname:p.nickname,avatar:p.avatar,savePeer:p.saveLocally,shareAddress:p.shareAddress}));if(roomName)sendProfile();sendDirectProfile();});
$("avatarFile").addEventListener("change",async(e)=>{const file=e.target.files?.[0];if(!file)return;
  if(file.size>12*1024*1024)return status("Choose an image smaller than 12 MB");
  if(!/^image\/(png|jpeg|webp|gif)$/.test(file.type))return status("Choose PNG, JPEG, WebP or GIF");
  try{
    const source=await createImageBitmap(file);
    const scale=Math.min(1,256/Math.max(source.width,source.height));
    const canvas=document.createElement("canvas");canvas.width=Math.max(1,Math.round(source.width*scale));canvas.height=Math.max(1,Math.round(source.height*scale));
    const ctx=canvas.getContext("2d");ctx.drawImage(source,0,0,canvas.width,canvas.height);source.close();
    let quality=0.72;avatarData=canvas.toDataURL("image/webp",quality);
    while(avatarData.length>48000&&quality>0.32){quality-=0.08;avatarData=canvas.toDataURL("image/webp",quality);}
    if(avatarData.length>48000)throw new Error("Image is too detailed to share safely; choose a smaller image.");
    const preview=$("avatarPreview");if(preview){preview.src=safeAvatarSrc(avatarData);preview.hidden=false;}
    const p=profile();localStorage.setItem("vc-profile",JSON.stringify({userGuid,nickname:p.nickname,avatar:avatarData,savePeer:p.saveLocally,shareAddress:p.shareAddress}));
    if(roomName)sendProfile();sendDirectProfile();status("Local avatar loaded and saved on this device",!!roomName);
  }catch(err){status("Could not read that image: "+err.message);}
});
$("clearAvatarBtn").addEventListener("click",()=>{avatarData="";$("avatarPreview").removeAttribute("src");$("avatarPreview").hidden=true;$("avatarFile").value="";const p=profile();localStorage.setItem("vc-profile",JSON.stringify({userGuid,nickname:p.nickname,avatar:"",savePeer:p.saveLocally,shareAddress:p.shareAddress}));if(roomName)sendProfile();sendDirectProfile();});
$("applyNetworkBtn").addEventListener("click",async()=>{
  const url=$("turnUrl").value.trim(),username=$("turnUser").value.trim(),credential=$("turnPass").value;
  if(url && !/^turns?:[^\s,]+$/i.test(url)) { directStatus("Enter a valid turn: or turns: URL."); return; }
  if(url && (!username || !credential)) { directStatus("A TURN URL requires its username and credential."); return; }
  manualIceServers=url?[{urls:url,username,credential}]:[];
  const requestedPolicy=$("icePolicy")?.value==="relay"?"relay":"all";
  const configuredTurn=[...serverIceServers,...manualIceServers].some(server=>(Array.isArray(server.urls)?server.urls:[server.urls]).some(value=>/^turns?:/i.test(String(value||""))));
  if(requestedPolicy==="relay"&&!configuredTurn) { directStatus("Relay-only mode needs a working TURN server. Add TURN credentials or choose Best available."); return; }
  iceTransportPolicy=requestedPolicy;
  rtcConfig={iceServers:[...serverIceServers,...manualIceServers],iceTransportPolicy};
  for(const[id,item]of peerConnections){try{await item.pc.setConfiguration(rtcConfig);await sendPeerOffer(id,item.pc,{iceRestart:true});}catch(err){console.warn(err);}}
  if(directPeerConnection){
    try{
      await directPeerConnection.setConfiguration(rtcConfig);
      if(directPeerConnection.signalingState==="stable"){
        await directPeerConnection.setLocalDescription(await directPeerConnection.createOffer({iceRestart:true}));
        await gatherDirectDescription(directPeerConnection,"Updated ICE offer");
      }
    }catch(error){directStatus("Could not restart direct ICE: "+error.message);}
  }
  status("ICE configuration applied",!!roomName);
});
if(navigator.mediaDevices?.addEventListener)navigator.mediaDevices.addEventListener("devicechange",refreshDevices);
refreshDevices().catch(()=>{});
window.addEventListener("beforeunload",()=>{send({type:"leave"});socket?.close();});

const emojiSet = [..."😀 😃 😄 😁 😆 😅 😂 🙂 🙃 😉 😊 😇 🥰 😍 🤩 😘 😗 😚 😙 🥲 😋 😛 😜 🤪 😝 🤑 🤗 🤭 🫢 🫣 🤫 🤔 🫡 🤐 🤨 😐 😑 😶 🫥 😏 😒 🙄 😬 😮‍💨 🤥 😌 😔 😪 🤤 😴 😷 🤒 🤕 🤢 🤮 🤧 🥵 🥶 🥴 😵 🤯 🤠 🥳 🥸 😎 🤓 🧐 😕 🫤 😟 🙁 ☹️ 😮 😯 😲 😳 🥺 🥹 😦 😧 😨 😰 😥 😢 😭 😱 😖 😣 😞 😓 😩 😫 🥱 😤 😡 😠 🤬 😈 👿 💀 ☠️ 💩 🤡 👻 👽 👾 🤖 🎃 😺 😸 😹 😻 😼 😽 🙀 😿 😾".split(" "),
..."👋 🤚 🖐️ ✋ 🖖 🫱 🫲 🫳 🫴 👌 🤌 🤏 ✌️ 🤞 🫰 🤟 🤘 🤙 👈 👉 👆 🖕 👇 ☝️ 👍 👎 ✊ 👊 🤛 🤜 👏 🙌 🫶 👐 🤲 🙏 ✍️ 💅 🤳 💪 🦾 🦿 🦵 🦶 👂 🦻 👃 🧠 🫀 🫁 🦷 🦴 👀 👁️ 👅 👄".split(" "),
..."❤️ 🧡 💛 💚 💙 💜 🖤 🤍 🤎 💔 ❣️ 💕 💞 💓 💗 💖 💘 💝 💟 ♥️ 💌 💋 💯 💢 💥 💫 💦 💨 🕳️ 💣 💬 👁️‍🗨️ 🗨️ 🗯️ 💭 💤".split(" "),
..."🐶 🐱 🐭 🐹 🐰 🦊 🐻 🐼 🐻‍❄️ 🐨 🐯 🦁 🐮 🐷 🐸 🐵 🙈 🙉 🙊 🐔 🐧 🐦 🐤 🦆 🦅 🦉 🦇 🐺 🐗 🐴 🦄 🐝 🪱 🦋 🐌 🐞 🐜 🪰 🪲 🦟 🦗 🕷️ 🦂 🐢 🐍 🦎 🦖 🦕 🐙 🦑 🦐 🦞 🦀 🐡 🐠 🐟 🐬 🐳 🦈 🐊 🐅 🐆 🦓 🦍 🦧 🐘 🦛 🦏 🐪 🐫 🦒 🦘 🦬 🐃 🐂 🐄 🐎 🐖 🐏 🐑 🦙 🐐 🦌 🐕 🐩 🦮 🐈 🐓 🦃 🦚 🦜 🦢 🦩 🕊️ 🐇 🦝 🦨 🦡 🦦 🦥 🐁 🐀 🐿️ 🦔".split(" "),
..."🍏 🍎 🍐 🍊 🍋 🍌 🍉 🍇 🍓 🫐 🍈 🍒 🍑 🥭 🍍 🥥 🥝 🍅 🍆 🥑 🥦 🥬 🥒 🌶️ 🫑 🌽 🥕 🫒 🧄 🧅 🥔 🍠 🥐 🥯 🍞 🥖 🥨 🧀 🥚 🍳 🧈 🥞 🧇 🥓 🥩 🍗 🍖 🌭 🍔 🍟 🍕 🫓 🥪 🥙 🧆 🌮 🌯 🫔 🥗 🥘 🫕 🍝 🍜 🍲 🍛 🍣 🍱 🥟 🦪 🍤 🍙 🍚 🍘 🍥 🥠 🥮 🍢 🍡 🍧 🍨 🍦 🥧 🧁 🍰 🎂 🍮 🍭 🍬 🍫 🍿 🍩 🍪 🌰 🥜 🍯 🥛 🍼 ☕ 🫖 🍵 🧃 🥤 🧋 🍶 🍺 🍻 🥂 🍷 🥃 🍸 🍹 🧉 🧊".split(" "),
..."⚽ 🏀 🏈 ⚾ 🥎 🎾 🏐 🏉 🎱 🏓 🏸 🥅 🏒 🏑 🥍 🏏 🪃 🥏 🎯 🪀 🪁 🎳 🎮 🕹️ 🎰 🎲 🧩 ♟️ 🃏 🀄 🎴 🎭 🎨 🧵 🪡 🎼 🎤 🎧 🎷 🪗 🎸 🎹 🎺 🎻 🥁 🪘 🎬 🎥 📷 📸 📹 📺 📻 🎙️ 🎚️ 🎛️ 🧭 ⏰ ⌚ 📱 💻 🖥️ 🖨️ ⌨️ 🖱️ 💾 💿 📀 🧮".split(" "),
..."🚗 🚕 🚙 🚌 🚎 🏎️ 🚓 🚑 🚒 🚐 🛻 🚚 🚛 🚜 🏍️ 🛵 🚲 🛴 🛹 🛼 🚂 🚆 🚇 🚊 🚉 ✈️ 🛫 🛬 🛩️ 🚀 🛸 🚁 ⛵ 🚤 🛥️ 🛳️ 🚢 ⚓ ⛽ 🚧 🚦 🚥 🗺️ 🏕️ 🏖️ 🏜️ 🏝️ 🏞️ 🏟️ 🏛️ 🏗️ 🏘️ 🏙️ 🌆 🌇 🌉 🌌 🌠 🎇 🎆 🌈 ☀️ 🌤️ ⛅ 🌥️ ☁️ 🌦️ 🌧️ ⛈️ 🌩️ 🌨️ ❄️ ☃️ ⛄ 🌬️ 💨 💧 💦 ☔ 🌊 🔥 🌪️ 🌫️".split(" "),
..."✅ ☑️ ✔️ ❌ ❎ ➕ ➖ ➗ ✖️ ♾️ ‼️ ⁉️ ❓ ❔ ❕ ❗ 💱 💲 🔱 ⚜️ 🔰 🔴 🟠 🟡 🟢 🔵 🟣 ⚫ ⚪ 🟤 🟥 🟧 🟨 🟩 🟦 🟪 ⬛ ⬜ 🟫 ⭐ 🌟 ✨ ⚡ ☄️ 💥 🎉 🎊 🎈 🏆 🥇 🥈 🥉 🏅 🎖️ 🏵️ 🎗️ 🎀 🧧 🎁".split(" ")];
const emojiPicker=$("emojiPicker");
for(const emoji of [...new Set(emojiSet)]){const b=document.createElement("button");b.type="button";b.textContent=emoji;b.title=emoji;b.addEventListener("click",()=>{$("chatInput").value+=emoji;$("chatInput").focus();});emojiPicker.append(b);}
$("emojiBtn").addEventListener("click",()=>{emojiPicker.hidden=!emojiPicker.hidden;});
$("chatForm").addEventListener("submit",async e=>{e.preventDefault();const text=$("chatInput").value.normalize("NFC").trim();if(!text)return;if(!roomName&&directDataChannel?.readyState!=="open")return;try{const payload=await encryptChatText(text);if(roomName){send({type:"chat",...payload});}else{directDataChannel.send(JSON.stringify({type:"chat",nickname:profile().nickname,avatar:profile().avatar,text:payload.text,encrypted:payload.encrypted,iv:payload.iv,ciphertext:payload.ciphertext,timestamp:new Date().toISOString()}));renderChat({nickname:profile().nickname,avatar:profile().avatar,text,encrypted:payload.encrypted,timestamp:new Date().toISOString()});} $("chatInput").value="";}catch(error){$("encryptionStatus").textContent="Could not encrypt message: "+error.message;}});

$("encryptionPassphrase").disabled=false;
$("encryptionEnabled").addEventListener("change",async()=>{
  if(!$("encryptionEnabled").checked){encryptionKey=null;$("encryptionPassphrase").disabled=false;$("encryptionState").textContent="Off";$("encryptionStatus").textContent="Chat encryption is off. WebRTC media and data channels remain encrypted in transit.";return;}
  const passphrase=$("encryptionPassphrase").value;
  if(passphrase.length<12){$("encryptionEnabled").checked=false;$("encryptionStatus").textContent="Enter a passphrase of at least 12 characters first.";return;}
  $("encryptionStatus").textContent="Deriving encryption key…";
  try{encryptionKey=await deriveChatKey(passphrase);$("encryptionPassphrase").disabled=true;$("encryptionState").textContent="AES-GCM on";$("encryptionStatus").textContent="Application-level chat encryption enabled. Share the exact passphrase privately with every participant.";}
  catch(error){encryptionKey=null;$("encryptionEnabled").checked=false;$("encryptionStatus").textContent="Encryption setup failed: "+error.message;}
});
$("encryptionPassphrase").addEventListener("change",()=>{if($("encryptionEnabled").checked){$("encryptionEnabled").checked=false;encryptionKey=null;$("encryptionPassphrase").disabled=false;$("encryptionState").textContent="Off";$("encryptionStatus").textContent="Passphrase changed. Enable encryption again to derive a new key."; }});
loadKnownPeers();
$("directorySearchBtn")?.addEventListener("click",()=>{
  const query=$("directoryQuery").value.trim();
  if(query.length<3){status("Enter at least three characters to search.");return;}
  $("directoryResults").replaceChildren(Object.assign(document.createElement("p"),{className:"hint",textContent:"Searching opt-in peer directory…"}));
  send({type:"directory-search",query});
});
$("directoryQuery")?.addEventListener("keydown",event=>{if(event.key==="Enter")$("directorySearchBtn").click();});
// Marker is set only after every static UI control has its event handler.
window.__voiceConnectRendererReady = true;
window.dispatchEvent(new Event("voiceconnect:renderer-ready"));

function renderChat(message){const row=document.createElement("article");row.className="chat-message";const meta=document.createElement("div");meta.className="meta";const avatar=document.createElement("img");avatar.className="chat-avatar";avatar.alt="";avatar.src=safeAvatarSrc(message.avatar);const who=document.createElement("span");who.dir="auto";who.textContent=message.nickname||"Guest";const when=document.createElement("time");when.textContent=new Date(message.timestamp).toLocaleTimeString();meta.append(avatar,who,when);const body=document.createElement("p");body.dir="auto";body.textContent=message.text;if(message.encrypted){const lock=document.createElement("span");lock.className="encrypted-indicator";lock.textContent=" · encrypted";meta.append(lock);}row.append(meta,body);$("chatMessages").append(row);$("chatMessages").scrollTop=$("chatMessages").scrollHeight;}
