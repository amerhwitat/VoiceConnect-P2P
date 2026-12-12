#include <jni.h>
#include <memory>
#include <sstream>
#include <string>

#include "engine.h"
#include "util.h"

namespace {
std::string g_last_error;

std::string fromJString(JNIEnv* env, jstring value) {
    if (!value) return {};
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) return {};
    std::string out(chars);
    env->ReleaseStringUTFChars(value, chars);
    return out;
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
        g_last_error = error;
        delete instance;
        return 0;
    }
    instance->startServices();
    g_last_error = instance->lastError();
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
    return env->NewStringUTF(json.c_str());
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

extern "C" JNIEXPORT void JNICALL
Java_app_voiceconnect_p2p_NativeBridge_endCall(JNIEnv*, jclass, jlong handle) {
    if (auto* e = engine(handle)) e->endCall();
}

extern "C" JNIEXPORT jstring JNICALL
Java_app_voiceconnect_p2p_NativeBridge_lastError(JNIEnv* env, jclass) {
    return env->NewStringUTF(g_last_error.c_str());
}
