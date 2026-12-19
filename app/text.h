// VoiceConnect P2P - bilingual (English/Arabic) text: UTF-8 helpers, Arabic
// contextual shaping (Unicode presentation forms) and visual reordering.
//
// ImGui has no text shaper, so Arabic would otherwise render as isolated,
// left-to-right letters. This module maps each letter to its isolated/final/
// initial/medial form, builds lam-alef ligatures, keeps Latin/number runs in
// logical order, and reverses the RTL run for display.
#pragma once

#include <string>

namespace vc {

enum class Lang { English = 0, Arabic = 1 };

enum class Str {
    AppName,
    AppTagline,
    NetworkConnection,
    LocalIp,
    PublicIp,
    NatType,
    IceStatus,
    Retry,
    IceDiagnostics,
    GlobalRoom,
    Peers,
    Online,
    Contacts,
    Rooms,
    Join,
    Leave,
    Search,
    TypeMessage,
    Send,
    VoiceCall,
    VideoCall,
    ScreenShare,
    Settings,
    NetworkTab,
    AudioTab,
    AppearanceTab,
    IpFamily,
    Ipv4Preferred,
    Ipv6,
    Auto,
    VoicePort,
    DiscoveryPort,
    StunServers,
    TurnServer,
    SignalingUrl,
    Proxy,
    ProxyType,
    ProxyHost,
    ProxyPort,
    ApplyRestart,
    Microphone,
    Speaker,
    PushToTalk,
    NoiseGate,
    Language,
    Opacity,
    UiScale,
    Accent,
    Status,
    Candidates,
    Rtt,
    Loss,
    Version,
    Platform,
    CopyDiagnostics,
    Close,
    Minimize,
    NoPeers,
    NoPeersHint,
    NoMessages,
    NoMessagesHint,
    Ipv4Note,
    RtlLayout,
    About,
    BuiltWith,
    Encryption,
    Demonstration,
    Muted,
    Unmuted,
    Connected,
    Searching,
    Offline,
    Gathering,
    Ready,
    Degraded,
    Failed,
    TypeMessageHint,
    AppLanguage,
    ShowSettings,
    HideSettings,
    Calling,
    Connecting,
    InCall,
    CallEnded,
};

const char* tr(Str key, Lang lang);
// Shaped + visually ordered UTF-8 ready for ImGui (identity for English).
std::string uiText(Str key, Lang lang);
// Shaping/reordering for dynamic UTF-8 content (names, chat lines).
std::string uiText(const std::string& logical, Lang lang);
// Shaping only (keeps logical order); exposed for tests and tooling.
std::string shapeArabic(const std::string& utf8);
// Logical -> visual order for a single RTL line (reverse + LTR run handling).
std::string reorderVisual(const std::string& utf8);
bool hasArabic(const std::string& utf8);
bool hasRtl(const std::string& utf8);

const char* langCode(Lang lang);
Lang langFromCode(const std::string& code);

}  // namespace vc
