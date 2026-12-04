#include "protocol.h"

#include <cstring>

#include "util.h"

namespace vc {

PacketWriter::PacketWriter(uint8_t type, uint64_t srcGuidLow, uint32_t seq) {
    buf_.resize(kVchmHeaderSize, 0);
    buf_[4] = kVchmVersion;
    buf_[5] = type;
    // flags at 6..7 (0)
    uint32_t ts = static_cast<uint32_t>(nowSec() * 1000ull + (nowMs() % 1000ull));
    std::memcpy(&buf_[8], &seq, 4);
    std::memcpy(&buf_[12], &ts, 4);
    std::memcpy(&buf_[16], &srcGuidLow, 8);
    const uint32_t magic = kVchmMagic;
    std::memcpy(&buf_[0], &magic, 4);
}

void PacketWriter::u8(uint8_t v) { buf_.push_back(v); }

void PacketWriter::u16(uint16_t v) {
    buf_.push_back(static_cast<uint8_t>(v & 0xFF));
    buf_.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void PacketWriter::u32(uint32_t v) {
    for (int i = 0; i < 4; ++i) buf_.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
}

void PacketWriter::u64(uint64_t v) {
    for (int i = 0; i < 8; ++i) buf_.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
}

void PacketWriter::str8(const std::string& s) {
    const size_t n = std::min<size_t>(s.size(), 255);
    u8(static_cast<uint8_t>(n));
    buf_.insert(buf_.end(), s.begin(), s.begin() + static_cast<long>(n));
}

void PacketWriter::str16(const std::string& s) {
    const size_t n = std::min<size_t>(s.size(), 65535);
    u16(static_cast<uint16_t>(n));
    buf_.insert(buf_.end(), s.begin(), s.begin() + static_cast<long>(n));
}

void PacketWriter::bytes(const void* data, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    buf_.insert(buf_.end(), p, p + n);
}

uint8_t PacketReader::u8() {
    if (p_ >= end_) { ok_ = false; return 0; }
    return *p_++;
}

uint16_t PacketReader::u16() {
    if (end_ - p_ < 2) { ok_ = false; p_ = end_; return 0; }
    uint16_t v = static_cast<uint16_t>(p_[0] | (p_[1] << 8));
    p_ += 2;
    return v;
}

uint32_t PacketReader::u32() {
    if (end_ - p_ < 4) { ok_ = false; p_ = end_; return 0; }
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(p_[i]) << (8 * i);
    p_ += 4;
    return v;
}

uint64_t PacketReader::u64() {
    if (end_ - p_ < 8) { ok_ = false; p_ = end_; return 0; }
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(p_[i]) << (8 * i);
    p_ += 8;
    return v;
}

std::string PacketReader::bytes(size_t n) {
    if (static_cast<size_t>(end_ - p_) < n) { ok_ = false; p_ = end_; return {}; }
    std::string s(reinterpret_cast<const char*>(p_), n);
    p_ += n;
    return s;
}

std::string PacketReader::str8() { return bytes(u8()); }
std::string PacketReader::str16() { return bytes(u16()); }

bool parsePacket(const uint8_t* data, size_t size, Packet& out) {
    if (size < kVchmHeaderSize) return false;
    uint32_t magic = 0;
    std::memcpy(&magic, data, 4);
    if (magic != kVchmMagic) return false;
    if (data[4] != kVchmVersion) return false;
    out.type = data[5];
    out.flags = static_cast<uint16_t>(data[6] | (data[7] << 8));
    std::memcpy(&out.seq, data + 8, 4);
    std::memcpy(&out.src_guid_low, data + 16, 8);
    out.payload.assign(reinterpret_cast<const char*>(data + kVchmHeaderSize), size - kVchmHeaderSize);
    return true;
}

namespace {

void appendIdentity(PacketWriter& w, const Account& me, const Settings& s) {
    w.str8(me.guid);
    w.str8(me.uniqueName());
    w.u8(me.avatar_b64.empty() ? 0 : 1);
    w.u16(s.voice_port);
    w.u16(s.discovery_port);
}

}  // namespace

std::vector<uint8_t> buildDiscover(const Account& me, const Settings& s, uint32_t lobbyId, const std::string& lobbyName,
                                   int lobbyMembers, int lobbyMax, uint32_t seq, uint8_t type) {
    PacketWriter w(type, guidLow64(me.guid), seq);
    appendIdentity(w, me, s);
    w.u8(1);  // online
    w.u32(lobbyId);
    w.str8(lobbyName);
    w.u16(static_cast<uint16_t>(lobbyMembers));
    w.u16(static_cast<uint16_t>(lobbyMax));
    w.u8(1);
    return w.data();
}

std::vector<uint8_t> buildLobbyAnnounce(const Account& me, const Lobby& lobby, uint32_t seq) {
    PacketWriter w(PKT_LOBBY_ANNOUNCE, guidLow64(me.guid), seq);
    w.u32(lobby.id);
    w.str8(lobby.name);
    w.u16(static_cast<uint16_t>(lobby.members));
    w.u16(static_cast<uint16_t>(lobby.max_members));
    w.u8(lobby.open ? 1 : 0);
    w.str8(me.guid);
    w.str8(me.uniqueName());
    w.u16(lobby.port);
    return w.data();
}

std::vector<uint8_t> buildText(const Account& me, const std::string& text, uint32_t seq) {
    PacketWriter w(PKT_TEXT, guidLow64(me.guid), seq);
    w.str16(text);
    w.str8(me.guid);
    w.str8(me.uniqueName());
    return w.data();
}

std::vector<uint8_t> buildVoice(const Account& me, const int16_t* samples, int count, uint32_t seq) {
    PacketWriter w(PKT_VOICE, guidLow64(me.guid), seq);
    w.u16(kVoiceSampleRate);
    w.u16(1);
    w.u16(static_cast<uint16_t>(count));
    w.bytes(samples, static_cast<size_t>(count) * sizeof(int16_t));
    return w.data();
}

std::vector<uint8_t> buildContactCard(const Account& me, const Settings& s, uint32_t seq) {
    Json card = Json::object();
    card.set("guid", me.guid);
    card.set("nickname", me.uniqueName());
    card.set("has_avatar", !me.avatar_b64.empty());
    card.set("voice_port", s.voice_port);
    card.set("presence_port", s.discovery_port);
    card.set("signed_at", nowSec());
    PacketWriter w(PKT_CONTACT_CARD, guidLow64(me.guid), seq);
    w.str16(card.dump(0));
    return w.data();
}

std::vector<uint8_t> buildPing(const Account& me, uint32_t seq, uint8_t type) {
    PacketWriter w(type, guidLow64(me.guid), seq);
    w.u32(static_cast<uint32_t>(nowMs() & 0xFFFFFFFFu));
    return w.data();
}

std::vector<uint8_t> buildAvatarChunk(const Account& me, const std::string& data, size_t offset, uint32_t seq) {
    const size_t chunk = 1024;
    size_t n = data.size() > offset ? std::min(chunk, data.size() - offset) : 0;
    PacketWriter w(PKT_AVATAR_CHUNK, guidLow64(me.guid), seq);
    w.u16(static_cast<uint16_t>(std::min<size_t>(data.size(), 65535)));
    w.u16(static_cast<uint16_t>(offset));
    w.bytes(data.data() + offset, n);
    return w.data();
}

std::vector<uint8_t> buildAvatarRequest(const Account& me, uint32_t seq) {
    PacketWriter w(PKT_AVATAR_REQ, guidLow64(me.guid), seq);
    w.u32(static_cast<uint32_t>(nowMs() & 0xFFFFFFFFu));
    return w.data();
}

}  // namespace vc
