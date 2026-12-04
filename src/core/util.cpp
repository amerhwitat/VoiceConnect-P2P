#include "util.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <unistd.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace vc {
namespace {

std::string g_data_dir;

const char* kBase64Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

uint64_t nowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

int64_t nowSec() {
    using namespace std::chrono;
    return static_cast<int64_t>(duration_cast<seconds>(system_clock::now().time_since_epoch()).count());
}

std::string makeGuid() {
    unsigned char b[16] = {0};
#if defined(_WIN32)
    GUID g;
    if (CoCreateGuid(&g) == S_OK) {
        std::memcpy(b, &g, 16);
    } else {
        std::random_device rd;
        for (auto& x : b) x = static_cast<unsigned char>(rd());
    }
#else
    std::random_device rd;
    for (auto& x : b) x = static_cast<unsigned char>(rd());
#endif
    b[6] = static_cast<unsigned char>((b[6] & 0x0F) | 0x40);
    b[8] = static_cast<unsigned char>((b[8] & 0x3F) | 0x80);
    char out[40];
    std::snprintf(out, sizeof(out), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(out);
}

std::string shortGuid(const std::string& guid) {
    std::string hex;
    for (char c : guid)
        if (c != '-') hex.push_back(c);
    return hex.substr(0, 8);
}

uint64_t guidLow64(const std::string& guid) {
    std::string hex;
    for (char c : guid)
        if (c != '-') hex.push_back(c);
    uint64_t v = 0;
    for (size_t i = 0; i < 16 && i < hex.size(); ++i) {
        int d = hexVal(hex[i]);
        if (d < 0) d = 0;
        v = (v << 4) | static_cast<uint64_t>(d);
    }
    return v;
}

std::string guidBytesToHex(const unsigned char* bytes, size_t n) {
    static const char* kHex = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(kHex[bytes[i] >> 4]);
        out.push_back(kHex[bytes[i] & 0xF]);
    }
    return out;
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool startsWith(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    out.push_back(cur);
    return out;
}

std::string join(const std::vector<std::string>& parts, const std::string& sep) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) out += sep;
        out += parts[i];
    }
    return out;
}

std::string sanitizeName(const std::string& s, size_t maxLen) {
    std::string out;
    for (unsigned char c : s) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || c < 0x20) {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    if (out.size() > maxLen) out.resize(maxLen);
    return out;
}

std::string ellipsize(const std::string& s, size_t maxLen) {
    if (s.size() <= maxLen) return s;
    if (maxLen < 4) return s.substr(0, maxLen);
    return s.substr(0, maxLen - 3) + "...";
}

std::string base64Encode(const std::vector<uint8_t>& data) {
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    size_t i = 0;
    while (i + 2 < data.size()) {
        uint32_t v = (static_cast<uint32_t>(data[i]) << 16) | (static_cast<uint32_t>(data[i + 1]) << 8) | data[i + 2];
        out.push_back(kBase64Chars[(v >> 18) & 0x3F]);
        out.push_back(kBase64Chars[(v >> 12) & 0x3F]);
        out.push_back(kBase64Chars[(v >> 6) & 0x3F]);
        out.push_back(kBase64Chars[v & 0x3F]);
        i += 3;
    }
    if (i + 1 == data.size()) {
        uint32_t v = static_cast<uint32_t>(data[i]) << 16;
        out.push_back(kBase64Chars[(v >> 18) & 0x3F]);
        out.push_back(kBase64Chars[(v >> 12) & 0x3F]);
        out += "==";
    } else if (i + 2 == data.size()) {
        uint32_t v = (static_cast<uint32_t>(data[i]) << 16) | (static_cast<uint32_t>(data[i + 1]) << 8);
        out.push_back(kBase64Chars[(v >> 18) & 0x3F]);
        out.push_back(kBase64Chars[(v >> 12) & 0x3F]);
        out.push_back(kBase64Chars[(v >> 6) & 0x3F]);
        out.push_back('=');
    }
    return out;
}

std::vector<uint8_t> base64Decode(const std::string& text) {
    std::vector<uint8_t> out;
    int val = 0, bits = -8;
    for (unsigned char c : text) {
        if (c == '=' || std::isspace(c)) continue;
        const char* p = std::strchr(kBase64Chars, c);
        if (!p || c == '\0') continue;
        int d = static_cast<int>(p - kBase64Chars);
        val = (val << 6) | d;
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<uint8_t>((val >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& data) {
    std::error_code ec;
    fs::path target(path);
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
    fs::path tmp = target;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(data.data(), static_cast<std::streamsize>(data.size()));
        f.flush();
        if (!f) return false;
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(target, ec);
        ec.clear();
        fs::rename(tmp, target, ec);
    }
    return !ec;
}

bool ensureDir(const std::string& path) {
    std::error_code ec;
    fs::create_directories(path, ec);
    return fs::is_directory(path);
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return fs::exists(path, ec);
}

std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    char last = a.back();
    if (last == '/' || last == '\\') return a + b;
    return a + "/" + b;
}

std::string exeDir() {
#if defined(_WIN32)
    char buf[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    return fs::path(buf).parent_path().string();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) {
        return fs::path(buf).parent_path().lexically_normal().string();
    }
    return ".";
#else
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return fs::path(buf).parent_path().string();
    }
    return ".";
#endif
}

std::string assetPath(const std::string& name) {
    std::vector<std::string> candidates;
    const std::string dir = exeDir();
    candidates.push_back(joinPath(dir, "assets/" + name));
    candidates.push_back(joinPath(dir, "../share/voiceconnect/assets/" + name));
    candidates.push_back(joinPath(dir, "../Resources/assets/" + name));
    candidates.push_back(joinPath(dir, "../assets/" + name));
    candidates.push_back(joinPath(dir, "../../assets/" + name));
    for (const auto& c : candidates)
        if (fileExists(c)) return c;
    return joinPath(dir, "assets/" + name);
}

std::string dataDir() {
    if (!g_data_dir.empty()) return g_data_dir;
#if defined(_WIN32)
    char buf[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, buf))) {
        return joinPath(buf, "VoiceConnect");
    }
    return joinPath(exeDir(), "data");
#elif defined(__APPLE__)
    const char* home = std::getenv("HOME");
    return home ? joinPath(home, "Library/Application Support/VoiceConnect") : "data";
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && *xdg) return joinPath(xdg, "voiceconnect");
    const char* home = std::getenv("HOME");
    return home ? joinPath(home, ".local/share/voiceconnect") : "data";
#endif
}

void setDataDir(const std::string& dir) { g_data_dir = dir; }

std::string formatTime(int64_t unixSeconds) {
    if (unixSeconds <= 0) return "--:--";
    std::time_t t = static_cast<std::time_t>(unixSeconds);
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%H:%M", &tmv);
    return buf;
}

std::string formatRelative(int64_t unixSeconds) {
    if (unixSeconds <= 0) return "never";
    int64_t delta = nowSec() - unixSeconds;
    if (delta < 0) delta = 0;
    if (delta < 60) return "just now";
    if (delta < 3600) return std::to_string(delta / 60) + "m ago";
    if (delta < 86400) return std::to_string(delta / 3600) + "h ago";
    if (delta < 86400 * 30) return std::to_string(delta / 86400) + "d ago";
    return std::to_string(delta / (86400 * 30)) + "mo ago";
}

std::string formatBytes(uint64_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB"};
    double v = static_cast<double>(bytes);
    int u = 0;
    while (v >= 1024.0 && u < 3) {
        v /= 1024.0;
        ++u;
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), v < 10 ? "%.1f %s" : "%.0f %s", v, units[u]);
    return buf;
}

std::string formatDuration(uint64_t ms) {
    uint64_t totalSec = ms / 1000;
    uint64_t h = totalSec / 3600, m = (totalSec % 3600) / 60, s = totalSec % 60;
    char buf[32];
    if (h) std::snprintf(buf, sizeof(buf), "%llu:%02llu:%02llu", static_cast<unsigned long long>(h),
                         static_cast<unsigned long long>(m), static_cast<unsigned long long>(s));
    else std::snprintf(buf, sizeof(buf), "%02llu:%02llu", static_cast<unsigned long long>(m),
                       static_cast<unsigned long long>(s));
    return buf;
}

bool normalizeAvatar(const std::vector<uint8_t>& input, int size, std::string& pngBytes, std::string* error) {
    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(input.data(), static_cast<int>(input.size()), &w, &h, &channels, 4);
    if (!pixels) {
        if (error) *error = std::string("unsupported image: ") + stbi_failure_reason();
        return false;
    }
    const int side = std::min(w, h);
    const int ox = (w - side) / 2, oy = (h - side) / 2;
    std::vector<unsigned char> out(static_cast<size_t>(size) * size * 4, 0);
    for (int y = 0; y < size; ++y) {
        float sy = oy + (y + 0.5f) * side / size;
        int y0 = std::min(side - 1, static_cast<int>(sy - oy));
        for (int x = 0; x < size; ++x) {
            float sx = ox + (x + 0.5f) * side / size;
            int x0 = std::min(side - 1, static_cast<int>(sx - ox));
            const unsigned char* src = pixels + (static_cast<size_t>(oy + y0) * w + (ox + x0)) * 4;
            unsigned char* dst = out.data() + (static_cast<size_t>(y) * size + x) * 4;
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
        }
    }
    stbi_image_free(pixels);
    int len = 0;
    unsigned char* enc = stbi_write_png_to_mem(out.data(), size * 4, size, size, 4, &len);
    if (!enc) {
        if (error) *error = "PNG encode failed";
        return false;
    }
    pngBytes.assign(reinterpret_cast<char*>(enc), static_cast<size_t>(len));
    STBIW_FREE(enc);
    return true;
}

bool importAvatarFile(const std::string& path, std::string& pngBytes, std::string* error) {
    std::string raw;
    if (!readFile(path, raw)) {
        if (error) *error = "cannot read " + path;
        return false;
    }
    return normalizeAvatar(std::vector<uint8_t>(raw.begin(), raw.end()), 256, pngBytes, error);
}

void guidPalette(const std::string& guid, float out[3][3]) {
    uint64_t h = guidLow64(guid);
    if (h == 0) h = 0x9E3779B97F4A7C15ull;
    static const float hueBase[6][3] = {{0.20f, 0.86f, 0.76f}, {0.36f, 0.62f, 1.00f}, {0.66f, 0.51f, 1.00f},
                                        {1.00f, 0.60f, 0.36f}, {0.30f, 0.83f, 0.50f}, {1.00f, 0.45f, 0.62f}};
    const int pick = static_cast<int>(h % 6);
    for (int i = 0; i < 3; ++i) out[0][i] = hueBase[pick][i];
    for (int i = 0; i < 3; ++i) out[1][i] = hueBase[(pick + 2) % 6][i];
    out[2][0] = 0.06f;
    out[2][1] = 0.09f;
    out[2][2] = 0.13f;
}

}  // namespace vc
