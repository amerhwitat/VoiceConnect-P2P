#include <jni.h>
#include <cstdint>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "engine.h"
#include "util.h"

namespace {
std::string g_last_error;
std::mutex g_error_mutex;

void setLastError(std::string value) {
    std::lock_guard<std::mutex> lock(g_error_mutex);
    g_last_error = std::move(value);
}

std::string getLastError() {
    std::lock_guard<std::mutex> lock(g_error_mutex);
    return g_last_error;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string fromJString(JNIEnv* env, jstring value) {
    if (!value) return {};
    const jsize length = env->GetStringLength(value);
    const jchar* chars = env->GetStringChars(value, nullptr);
    if (!chars) return {};
    std::string out;
    out.reserve(static_cast<size_t>(length) * 3);
    for (jsize i = 0; i < length; ++i) {
        uint32_t cp = chars[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < length &&
            chars[i + 1] >= 0xDC00 && chars[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (chars[++i] - 0xDC00);
        } else if (cp >= 0xD800 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        appendUtf8(out, cp);
    }
    env->ReleaseStringChars(value, chars);
    return out;
}

jstring toJString(JNIEnv* env, const std::string& value) {
    std::vector<jchar> utf16;
    utf16.reserve(value.size());
    for (size_t i = 0; i < value.size();) {
        const uint8_t lead = static_cast<uint8_t>(value[i++]);
        uint32_t cp = 0xFFFD;
        size_t continuation = 0;
        if (lead < 0x80) { cp = lead; continuation = 0; }
        else if ((lead & 0xE0) == 0xC0) { cp = lead & 0x1F; continuation = 1; }
        else if ((lead & 0xF0) == 0xE0) { cp = lead & 0x0F; continuation = 2; }
        else if ((lead & 0xF8) == 0xF0) { cp = lead & 0x07; continuation = 3; }
        bool valid = i + continuation <= value.size();
        for (size_t j = 0; valid && j < continuation; ++j) {
            const uint8_t next = static_cast<uint8_t>(value[i++]);
            if ((next & 0xC0) != 0x80) { valid = false; break; }
            cp = (cp << 6) | (next & 0x3F);
        }
        if (!valid || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        if (cp <= 0xFFFF) utf16.push_back(static_cast<jchar>(cp));
        else {
            cp -= 0x10000;
            utf16.push_back(static_cast<jchar>(0xD800 + (cp >> 10)));
            utf16.push_back(static_cast<jchar>(0xDC00 + (cp & 0x3FF)));
        }
    }
    return env->NewString(utf16.data(), static_cast<jsize>(utf16.size()));
}

std::string escapeJson(const std::string& value) {
    std::string out;
    for (unsigned char c : value) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: if (c >= 0x20) out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

vc::Engine* engine(jlong handle) {
    return reinterpret_cast<vc::Engine*>(static_cast<intptr_t>(handle));
}
}

extern "C" JNIEXPORT jlong JNICALL
Java_app_voiceconnect_p2p_NativeBridge_create(JNIEnv* env, jclass, jstring dataDir) {
    vc::setDataDir(fromJString(env, dataDir));
    auto* instance = new vc::Engine();
    std::string error;
    if (!instance->init(&error)) {
        setLastError(error);
        delete instance;
        return 0;
    }
    instance->startServices();
    setLastError(instance->lastError());
    return static_cast<jlong>(reinterpret_cast<intptr_t>(instance));
}

extern "C" JNIEXPORT void JNICALL
Java_app_voiceconnect_p2p_NativeBridge_destroy(JNIEnv*, jclass, jlong handle) {
    delete engine(handle);
}

extern "C" JNIEXPORT jstring JNICALL
Java_app_voiceconnect_p2p_NativeBridge_snapshot(JNIEnv* env, jclass, jlong handle) {
    auto* e = engine(handle);
    if (!e) return env->NewStringUTF("{}");
    const auto stats = e->stats();
    const auto peers = e->peers();
    std::ostringstream out;
    out << "{\"state\":\"" << escapeJson(stats.conn_state) << "\","
        << "\"ip\":\"" << escapeJson(stats.local_ip) << "\","
        << "\"online\":" << stats.peers_online << ",\"known\":" << stats.peers_known << ",\"peers\":[";
    bool first = true;
    for (const auto& peer : peers) {
        if (!first) out << ',';
        first = false;
        out << "{\"guid\":\"" << escapeJson(peer.guid) << "\","
            << "\"name\":\"" << escapeJson(peer.nickname) << "\","
            << "\"ip\":\"" << escapeJson(peer.ip) << "\","
            << "\"online\":" << (peer.online ? "true" : "false") << '}';
    }
    const auto discoveryCache = e->store().discoveryCacheSnapshot();
    out << R"(],"rooms":[)";
    bool firstRoom = true;
    for (const auto& room : discoveryCache.rooms) {
        if (!firstRoom) out << ',';
        firstRoom = false;
        out << R"({"id":")" << escapeJson(room.room_id) << R"(","peerCount":)"
            << room.peer_count << R"(,"updatedAt":)" << room.updated_at << '}';
    }
    out << R"(],"discoveredPeers":[)";
    bool firstDiscoveredPeer = true;
    for (const auto& peer : discoveryCache.peers) {
        if (peer.source != "authenticated-rendezvous") continue;
        if (!firstDiscoveredPeer) out << ',';
        firstDiscoveredPeer = false;
        out << R"({"peerId":")" << escapeJson(peer.peer_id)
            << R"(","displayName":")" << escapeJson(peer.display_name)
            << R"(","trustState":")" << discoveryTrustName(peer.trust)
            << R"(","expiresAt":)" << peer.expires_at << '}';
    }
    out << "]}";
    const std::string json = out.str();
    return toJString(env, json);
}

extern "C" JNIEXPORT void JNICALL
Java_app_voiceconnect_p2p_NativeBridge_discover(JNIEnv*, jclass, jlong handle) {
    if (auto* e = engine(handle)) e->discoverNow();
}

extern "C" JNIEXPORT void JNICALL
Java_app_voiceconnect_p2p_NativeBridge_sendText(JNIEnv* env, jclass, jlong handle, jstring guid, jstring text) {
    if (auto* e = engine(handle)) e->sendText(fromJString(env, text), fromJString(env, guid));
}

extern "C" JNIEXPORT jboolean JNICALL
Java_app_voiceconnect_p2p_NativeBridge_callPeer(JNIEnv* env, jclass, jlong handle, jstring guid) {
    if (auto* e = engine(handle)) return e->callPeer(fromJString(env, guid)) ? JNI_TRUE : JNI_FALSE;
    return JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_app_voiceconnect_p2p_NativeBridge_callGroup(JNIEnv*, jclass, jlong handle) {
    if (auto* e = engine(handle)) return e->callGroup() ? JNI_TRUE : JNI_FALSE;
    return JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_app_voiceconnect_p2p_NativeBridge_threadMessages(JNIEnv* env, jclass, jlong handle, jstring guid) {
    auto* e = engine(handle);
    vc::Json result = vc::Json::array();
    if (e) {
        const std::string target = fromJString(env, guid);
        const std::string thread = target.empty() ? "global" : "dm:" + target;
        for (const auto& message : e->threadMessages(thread)) result.push(message.toJson());
    }
    return toJString(env, result.dump());
}

extern "C" JNIEXPORT void JNICALL
Java_app_voiceconnect_p2p_NativeBridge_endCall(JNIEnv*, jclass, jlong handle) {
    if (auto* e = engine(handle)) e->endCall();
}

extern "C" JNIEXPORT jboolean JNICALL
Java_app_voiceconnect_p2p_NativeBridge_mergeRoomDirectory(JNIEnv* env, jclass, jlong handle, jstring responseJson) {
    auto* e = engine(handle);
    if (!e) {
        setLastError("native engine is unavailable");
        return JNI_FALSE;
    }
    std::string error;
    const bool ok = e->store().mergeRoomDirectory(fromJString(env, responseJson), &error);
    setLastError(ok ? std::string() : error);
    return ok ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_app_voiceconnect_p2p_NativeBridge_mergePeerDirectory(JNIEnv* env, jclass, jlong handle, jstring responseJson) {
    auto* e = engine(handle);
    if (!e) {
        setLastError("native engine is unavailable");
        return JNI_FALSE;
    }
    std::string error;
    const bool ok = e->store().mergePeerDirectory(fromJString(env, responseJson), &error);
    setLastError(ok ? std::string() : error);
    return ok ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_app_voiceconnect_p2p_NativeBridge_lastError(JNIEnv* env, jclass) {
    return toJString(env, getLastError());
}
