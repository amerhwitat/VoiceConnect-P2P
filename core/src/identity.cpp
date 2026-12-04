#include "voiceconnect/identity.hpp"
#include <array>
#include <cctype>
#include <random>
#include <stdexcept>
namespace voiceconnect {
namespace { constexpr char hex[] = "0123456789abcdef"; }
std::string make_guid() {
    std::array<unsigned char, 16> bytes{};
    std::random_device rd;
    for (auto& byte : bytes) byte = static_cast<unsigned char>(rd());
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0fU) | 0x40U);
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3fU) | 0x80U);
    std::string out;
    out.reserve(36);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out.push_back('-');
        out.push_back(hex[bytes[i] >> 4U]);
        out.push_back(hex[bytes[i] & 0x0fU]);
    }
    return out;
}
bool is_guid(std::string_view value) noexcept {
    if (value.size() != 36) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-') return false;
        } else if (!((value[i] >= '0' && value[i] <= '9') ||
                     (value[i] >= 'a' && value[i] <= 'f'))) return false;
    }
    return value[14] == '4' && (value[19] == '8' || value[19] == '9' ||
           value[19] == 'a' || value[19] == 'b');
}
std::string unique_nickname(std::string_view nickname, std::string_view guid) {
    if (!is_guid(guid)) throw std::invalid_argument("guid must be canonical UUIDv4");
    std::string name;
    name.reserve(nickname.size());
    for (unsigned char c : nickname)
        if (c >= 0x20U && c != 0x7fU) name.push_back(static_cast<char>(c));
    while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back())))
        name.pop_back();
    if (name.empty()) name = "User";
    return name + "#" + std::string(guid.substr(0, 8));
}
}
