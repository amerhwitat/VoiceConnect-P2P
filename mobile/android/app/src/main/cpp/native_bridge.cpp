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
    vc::Json root = vc::Json::object();
    root.set("state", stats.conn_state);
    root.set("ip", stats.local_ip);
    root.set("online", stats.peers_online);
    root.set("known", stats.peers_known);
    vc::Json peers = vc::Json::array();
    for (const auto& peer : e->peers()) {
        vc::Json item = vc::Json::object();
        item.set("guid", peer.guid);
        item.set("name", peer.nickname);
        item.set("ip", peer.ip);
        item.set("online", peer.online);
        item.set("avatar", peer.avatar_b64);
        peers.push(item);
    }
    root.set("peers", peers);
    const std::string json = root.dump();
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

extern "C" JNIEXPORT jboolean JNICALL
Java_app_voiceconnect_p2p_NativeBridge_setAvatar(JNIEnv* env, jclass, jlong handle, jstring avatar) {
    auto* e = engine(handle);
    if (!e) return JNI_FALSE;
    vc::Account* account = e->store().activeAccount();
    if (!account) return JNI_FALSE;
    const std::string encoded = fromJString(env, avatar);
    if (encoded.size() > 2 * 1024 * 1024) return JNI_FALSE;
    account->avatar_b64 = encoded;
    return e->store().saveAccounts() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_app_voiceconnect_p2p_NativeBridge_threadMessages(JNIEnv* env, jclass, jlong handle, jstring guid) {
    auto* e = engine(handle);
    if (!e) return env->NewStringUTF("[]");
    const std::string target = fromJString(env, guid);
    const std::string thread = target.empty() ? "global" : "dm:" + target;
    const auto messages = e->threadMessages(thread);
    vc::Json result = vc::Json::array();
    for (const auto& message : messages) {
        vc::Json item = vc::Json::object();
        item.set("from", message.from_nick);
        item.set("text", message.text);
        item.set("time", message.ts);
        item.set("outgoing", message.outgoing);
        result.push(item);
    }
    const std::string json = result.dump();
    return env->NewStringUTF(json.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_app_voiceconnect_p2p_NativeBridge_callGroup(JNIEnv*, jclass, jlong handle) {
    if (auto* e = engine(handle)) return e->callGroup() ? JNI_TRUE : JNI_FALSE;
    return JNI_FALSE;
}
