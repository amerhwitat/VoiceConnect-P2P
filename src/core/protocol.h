// VoiceConnect P2P - VCHM v1 UDP framing (see docs/PROTOCOL.md).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "model.h"

namespace vc {

constexpr uint32_t kVchmMagic = 0x5643484D;  // "VCHM"
constexpr uint8_t kVchmVersion = 1;
constexpr uint16_t kVoiceSampleRate = 16000;
constexpr size_t kVchmHeaderSize = 24;

enum PacketType : uint8_t {
    PKT_VOICE = 1,
    PKT_PING = 2,
    PKT_PONG = 3,
    PKT_DISCOVER = 4,
    PKT_DISCOVER_REPLY = 5,
    PKT_LOBBY_ANNOUNCE = 6,
    PKT_LOBBY_QUERY = 7,
    PKT_CONTACT_REQ = 8,
    PKT_CONTACT_CARD = 9,
    PKT_TEXT = 10,
    PKT_BYE = 11,
    PKT_LOBBY_JOIN = 12,
    PKT_LOBBY_STATE = 13,
    PKT_AVATAR_REQ = 14,
    PKT_AVATAR_CHUNK = 15,
};

struct Packet {
    uint8_t type = 0;
    uint16_t flags = 0;
    uint32_t seq = 0;
    uint64_t src_guid_low = 0;
    std::string payload;
};

class PacketWriter {
public:
    explicit PacketWriter(uint8_t type, uint64_t srcGuidLow, uint32_t seq);
    void u8(uint8_t v);
    void u16(uint16_t v);
    void u32(uint32_t v);
    void u64(uint64_t v);
    void str8(const std::string& s);
    void str16(const std::string& s);
    void bytes(const void* data, size_t n);
    const std::vector<uint8_t>& data() const { return buf_; }

private:
    std::vector<uint8_t> buf_;
};

class PacketReader {
public:
    PacketReader(const uint8_t* data, size_t size) : p_(data), end_(data + size) {}
    bool ok() const { return ok_; }
    uint8_t u8();
    uint16_t u16();
    uint32_t u32();
    uint64_t u64();
    std::string str8();
    std::string str16();
    std::string bytes(size_t n);
    size_t remaining() const { return static_cast<size_t>(end_ - p_); }

private:
    const uint8_t* p_;
    const uint8_t* end_;
    bool ok_ = true;
};

bool parsePacket(const uint8_t* data, size_t size, Packet& out);

struct DiscoverInfo {
    uint16_t voice_port = 0;
    uint16_t presence_port = 0;
    std::string nickname;
    std::string guid;
    uint8_t status = 1;  // 1 = online
    uint32_t lobby_id = 0;
    std::string lobby_name;
    int lobby_members = 0;
    int lobby_max = 0;
    bool lobby_open = true;
    std::string ip;  // filled by receiver
    bool has_avatar = false;
};

std::vector<uint8_t> buildDiscover(const Account& me, const Settings& s, uint32_t lobbyId, const std::string& lobbyName,
                                   int lobbyMembers, int lobbyMax, uint32_t seq, uint8_t type = PKT_DISCOVER);

std::vector<uint8_t> buildLobbyAnnounce(const Account& me, const Lobby& lobby, uint32_t seq);
std::vector<uint8_t> buildText(const Account& me, const std::string& text, uint32_t seq);
std::vector<uint8_t> buildVoice(const Account& me, const int16_t* samples, int count, uint32_t seq);
std::vector<uint8_t> buildContactCard(const Account& me, const Settings& s, uint32_t seq);
std::vector<uint8_t> buildPing(const Account& me, uint32_t seq, uint8_t type = PKT_PING);
std::vector<uint8_t> buildAvatarChunk(const Account& me, const std::string& data, size_t offset, uint32_t seq);
std::vector<uint8_t> buildAvatarRequest(const Account& me, uint32_t seq);

}  // namespace vc
