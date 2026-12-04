// VoiceConnect P2P - string, time, path, base64, GUID and image helpers.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vc {

uint64_t nowMs();
int64_t nowSec();

std::string makeGuid();
std::string shortGuid(const std::string& guid);
uint64_t guidLow64(const std::string& guid);
std::string guidBytesToHex(const unsigned char* bytes, size_t n);

std::string toLower(std::string s);
std::string trim(const std::string& s);
bool startsWith(const std::string& s, const std::string& prefix);
std::vector<std::string> split(const std::string& s, char sep);
std::string join(const std::vector<std::string>& parts, const std::string& sep);
std::string sanitizeName(const std::string& s, size_t maxLen = 48);
std::string ellipsize(const std::string& s, size_t maxLen);

std::string base64Encode(const std::vector<uint8_t>& data);
std::vector<uint8_t> base64Decode(const std::string& text);

bool readFile(const std::string& path, std::string& out);
bool writeFileAtomic(const std::string& path, const std::string& data);
bool ensureDir(const std::string& path);
bool fileExists(const std::string& path);
std::string joinPath(const std::string& a, const std::string& b);
std::string exeDir();
std::string assetPath(const std::string& name);
std::string dataDir();
void setDataDir(const std::string& dir);

std::string formatTime(int64_t unixSeconds);
std::string formatRelative(int64_t unixSeconds);
std::string formatBytes(uint64_t bytes);
std::string formatDuration(uint64_t ms);

// Decodes PNG/JPEG bytes, center-crops to a square, scales to `size`, and
// re-encodes as PNG. Used for avatars so the store stays uniform.
bool normalizeAvatar(const std::vector<uint8_t>& input, int size, std::string& pngBytes, std::string* error = nullptr);
bool importAvatarFile(const std::string& path, std::string& pngBytes, std::string* error = nullptr);

// Stable 32-byte palette seed derived from a GUID (used by identicons).
void guidPalette(const std::string& guid, float out[3][3]);

}  // namespace vc
