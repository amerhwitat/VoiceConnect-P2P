// VoiceConnect P2P - desktop UI (ImGui). Layout mirrors the approved
// showcase: top bar, left navigation (network / room / peers / contacts /
// rooms), center conversation, right settings panel, bottom status strip.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "engine.h"
#include "imgui.h"
#include "text.h"

namespace vc {

extern ImFont* gFontRegular;
extern ImFont* gFontBold;

struct UiPeer {
    std::string name;
    std::string guid;
    std::string detail;
    bool online = false;
    bool speaking = false;
    uint32_t tint = 0;
};

struct UiMessage {
    std::string author;
    std::string body;
    std::string time;
    bool mine = false;
    bool system = false;
};

struct AppUi {
    Lang lang = Lang::English;
    bool rtl = false;
    int tab = 0;              // 0 network, 1 audio, 2 appearance
    bool show_settings = true;
    bool show_globe = false;
    bool demo = false;
    bool diagnostics = false;
    bool about = false;
    float opacity = 1.0f;
    float ui_scale = 1.0f;
    int accent = 0;
    std::string draft;
    std::string toast;
    double toast_until = 0.0;
    std::vector<UiPeer> peers;
    std::vector<UiMessage> messages;
    std::string room_name = "Global Room";
    bool request_close = false;
    bool request_minimize = false;
    bool request_toggle_maximize = false;
    bool window_maximized = false;
    uint32_t room_id = 0;

    // Editable settings buffers (applied on demand).
    int ip_family = 0;  // 0 ipv4, 1 ipv6, 2 auto
    int voice_port = 43000;
    int discovery_port = 43100;
    char stun[512] = {0};
    char bootstrap_servers[512] = {0};
    char turn[256] = {0};
    char signaling[256] = {0};
    char proxy_host[128] = {0};
    int proxy_type = 0;
    int proxy_port = 8080;
    bool smart_learning_enabled = false;

    void loadFrom(const Settings& s);
};

void uiLoadDemo(AppUi& ui);
void uiSyncFromEngine(AppUi& ui, Engine& engine);
void uiDraw(Engine& engine, AppUi& ui);

}  // namespace vc
