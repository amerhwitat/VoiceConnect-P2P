#include "text.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vc {
namespace {

struct Entry {
    Str key;
    const char* en;
    const char* ar;
};

const Entry kStrings[] = {
    {Str::AppName, "VoiceConnect P2P", "فويس كونكت نظير لنظير"},
    {Str::AppTagline, "Encrypted peer-to-peer voice", "مكالمات صوتية مشفرة بين الأقران"},
    {Str::NetworkConnection, "Network & connection", "الشبكة والاتصال"},
    {Str::LocalIp, "Local IP", "العنوان المحلي"},
    {Str::PublicIp, "Public IP", "العنوان العام"},
    {Str::NatType, "NAT", "ترجمة العناوين"},
    {Str::IceStatus, "ICE", "تجميع المرشحات"},
    {Str::Retry, "Retry", "إعادة المحاولة"},
    {Str::IceDiagnostics, "ICE diagnostics", "تشخيص الاتصال"},
    {Str::GlobalRoom, "Global room", "الغرفة العامة"},
    {Str::Peers, "Peers", "الأقران"},
    {Str::Online, "online", "متصل"},
    {Str::Contacts, "Contacts", "جهات الاتصال"},
    {Str::Rooms, "Rooms", "الغرف"},
    {Str::Join, "Join", "انضمام"},
    {Str::Leave, "Leave", "مغادرة"},
    {Str::Search, "Search", "بحث"},
    {Str::TypeMessage, "Message the room", "اكتب رسالة إلى الغرفة"},
    {Str::Send, "Send", "إرسال"},
    {Str::VoiceCall, "Voice call", "مكالمة صوتية"},
    {Str::VideoCall, "Video call", "مكالمة فيديو"},
    {Str::ScreenShare, "Share screen", "مشاركة الشاشة"},
    {Str::Settings, "Settings", "الإعدادات"},
    {Str::NetworkTab, "Network", "الشبكة"},
    {Str::AudioTab, "Audio", "الصوت"},
    {Str::AppearanceTab, "Appearance", "المظهر"},
    {Str::IpFamily, "IP family", "عائلة العناوين"},
    {Str::Ipv4Preferred, "IPv4 (preferred)", "IPv4 (المفضل)"},
    {Str::Ipv6, "IPv6 only", "IPv6 فقط"},
    {Str::Auto, "Automatic", "تلقائي"},
    {Str::VoicePort, "Voice port", "منفذ الصوت"},
    {Str::DiscoveryPort, "Discovery port", "منفذ الاستكشاف"},
    {Str::StunServers, "STUN servers", "خوادم STUN"},
    {Str::TurnServer, "TURN relay (optional)", "خادم TURN (اختياري)"},
    {Str::SignalingUrl, "Signaling URL (optional)", "عنوان الإشارة (اختياري)"},
    {Str::Proxy, "Proxy", "الوكيل"},
    {Str::ProxyType, "Proxy type", "نوع الوكيل"},
    {Str::ProxyHost, "Proxy host", "مضيف الوكيل"},
    {Str::ProxyPort, "Proxy port", "منفذ الوكيل"},
    {Str::ApplyRestart, "Apply & restart services", "تطبيق وإعادة تشغيل الخدمات"},
    {Str::Microphone, "Microphone", "الميكروفون"},
    {Str::Speaker, "Speaker", "مكبر الصوت"},
    {Str::PushToTalk, "Push to talk", "اضغط للتحدث"},
    {Str::NoiseGate, "Noise gate", "بوابة الضجيج"},
    {Str::Language, "Language", "اللغة"},
    {Str::Opacity, "Opacity", "الشفافية"},
    {Str::UiScale, "Interface scale", "مقياس الواجهة"},
    {Str::Accent, "Accent", "اللون المميز"},
    {Str::Status, "Status", "الحالة"},
    {Str::Candidates, "candidates", "مرشحًا"},
    {Str::Rtt, "RTT", "زمن الاستجابة"},
    {Str::Loss, "Loss", "الفقد"},
    {Str::Version, "Version", "الإصدار"},
    {Str::Platform, "Platform", "المنصة"},
    {Str::CopyDiagnostics, "Copy diagnostics", "نسخ التشخيص"},
    {Str::Close, "Close", "إغلاق"},
    {Str::Minimize, "Minimize", "تصغير"},
    {Str::NoPeers, "No peers yet", "لا يوجد أقران بعد"},
    {Str::NoPeersHint, "LAN discovery is running. Add a known peer or join a room.", "الاستكشاف المحلي قيد التشغيل. أضف قرينًا معروفًا أو انضم إلى غرفة."},
    {Str::NoMessages, "No messages yet", "لا توجد رسائل بعد"},
    {Str::NoMessagesHint, "Say hello to the room.", "أرسل تحية إلى الغرفة."},
    {Str::Ipv4Note, "IPv4 is used for discovery and public addresses. IPv6 is used only when no IPv4 route exists.", "يُستخدم IPv4 للاستكشاف والعناوين العامة، ولا يُستخدم IPv6 إلا عند غياب مسار IPv4."},
    {Str::RtlLayout, "Right-to-left layout", "تخطيط من اليمين إلى اليسار"},
    {Str::About, "About", "حول"},
    {Str::BuiltWith, "Built with C++17, OpenGL and ImGui", "مبني بلغة C++17 وOpenGL وImGui"},
    {Str::Encryption, "Encrypted", "مشفر"},
    {Str::Demonstration, "Demo data", "بيانات تجريبية"},
    {Str::Muted, "Muted", "مكتوم"},
    {Str::Unmuted, "Live", "مباشر"},
    {Str::Connected, "Connected", "متصل"},
    {Str::Searching, "Searching for peers", "جارٍ البحث عن أقران"},
    {Str::Offline, "Offline", "غير متصل"},
    {Str::Gathering, "Gathering", "جارٍ التجميع"},
    {Str::Ready, "Ready", "جاهز"},
    {Str::Degraded, "LAN / direct", "محلي / مباشر"},
    {Str::Failed, "Failed", "فشل"},
    {Str::TypeMessageHint, "Type a message and press Enter", "اكتب رسالة واضغط Enter"},
    {Str::AppLanguage, "English / العربية", "العربية / English"},
    {Str::ShowSettings, "Settings", "الإعدادات"},
    {Str::HideSettings, "Hide settings", "إخفاء الإعدادات"},
    {Str::Calling, "Calling…", "جارٍ الاتصال…"},
    {Str::Connecting, "Connecting…", "جارٍ تهيئة الاتصال…"},
    {Str::InCall, "In call", "في مكالمة"},
    {Str::CallEnded, "Call ended", "انتهت المكالمة"},
};

// Arabic letter table. forms = {isolated, final, initial, medial};
// a zero entry means the form does not exist for that letter.
struct Letter {
    uint32_t base;
    uint32_t forms[4];
    bool dual;      // connects to the following letter
    bool joinsPrev; // connects to the preceding letter
};

const Letter kLetters[] = {
    {0x0621, {0xFE80, 0, 0, 0}, false, false},
    {0x0622, {0xFE81, 0xFE82, 0, 0}, false, true},
    {0x0623, {0xFE83, 0xFE84, 0, 0}, false, true},
    {0x0624, {0xFE85, 0xFE86, 0, 0}, false, true},
    {0x0625, {0xFE87, 0xFE88, 0, 0}, false, true},
    {0x0626, {0xFE89, 0xFE8A, 0xFE8B, 0xFE8C}, true, true},
    {0x0627, {0xFE8D, 0xFE8E, 0, 0}, false, true},
    {0x0628, {0xFE8F, 0xFE90, 0xFE91, 0xFE92}, true, true},
    {0x0629, {0xFE93, 0xFE94, 0, 0}, false, true},
    {0x062A, {0xFE95, 0xFE96, 0xFE97, 0xFE98}, true, true},
    {0x062B, {0xFE99, 0xFE9A, 0xFE9B, 0xFE9C}, true, true},
    {0x062C, {0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0}, true, true},
    {0x062D, {0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4}, true, true},
    {0x062E, {0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, true, true},
    {0x062F, {0xFEA9, 0xFEAA, 0, 0}, false, true},
    {0x0630, {0xFEAB, 0xFEAC, 0, 0}, false, true},
    {0x0631, {0xFEAD, 0xFEAE, 0, 0}, false, true},
    {0x0632, {0xFEAF, 0xFEB0, 0, 0}, false, true},
    {0x0633, {0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4}, true, true},
    {0x0634, {0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, true, true},
    {0x0635, {0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC}, true, true},
    {0x0636, {0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, true, true},
    {0x0637, {0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4}, true, true},
    {0x0638, {0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8}, true, true},
    {0x0639, {0xFEC9, 0xFECA, 0xFECB, 0xFECC}, true, true},
    {0x063A, {0xFECD, 0xFECE, 0xFECF, 0xFED0}, true, true},
    {0x0641, {0xFED1, 0xFED2, 0xFED3, 0xFED4}, true, true},
    {0x0642, {0xFED5, 0xFED6, 0xFED7, 0xFED8}, true, true},
    {0x0643, {0xFED9, 0xFEDA, 0xFEDB, 0xFEDC}, true, true},
    {0x0644, {0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0}, true, true},
    {0x0645, {0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, true, true},
    {0x0646, {0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8}, true, true},
    {0x0647, {0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC}, true, true},
    {0x0648, {0xFEED, 0xFEEE, 0, 0}, false, true},
    {0x0649, {0xFEEF, 0xFEF0, 0, 0}, false, true},
    {0x064A, {0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4}, true, true},
    {0x0671, {0xFB50, 0xFB51, 0, 0}, false, true},
    {0x067E, {0xFB56, 0xFB57, 0xFB58, 0xFB59}, true, true},
    {0x0686, {0xFB7A, 0xFB7B, 0xFB7C, 0xFB7D}, true, true},
    {0x0698, {0xFB8A, 0xFB8B, 0, 0}, false, true},
    {0x06A9, {0xFB8E, 0xFB8F, 0xFB90, 0xFB91}, true, true},
    {0x06AF, {0xFB92, 0xFB93, 0xFB94, 0xFB95}, true, true},
    {0x06CC, {0xFBFC, 0xFBFD, 0xFBFE, 0xFBFF}, true, true},
};

const Letter* findLetter(uint32_t cp) {
    for (const auto& l : kLetters) {
        if (l.base == cp) return &l;
    }
    return nullptr;
}

bool isDiacritic(uint32_t cp) {
    return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 || (cp >= 0x06D6 && cp <= 0x06ED) || cp == 0x0640;
}

std::vector<uint32_t> decodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = 0;
        size_t n = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c >> 5) == 0x6 && i + 1 < s.size()) {
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
            n = 2;
        } else if ((c >> 4) == 0xE && i + 2 < s.size()) {
            cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(s[i + 2]) & 0x3F);
            n = 3;
        } else if ((c >> 3) == 0x1E && i + 3 < s.size()) {
            cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) | (static_cast<unsigned char>(s[i + 3]) & 0x3F);
            n = 4;
        } else {
            cp = 0xFFFD;
        }
        out.push_back(cp);
        i += n;
    }
    return out;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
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

uint32_t lamAlef(uint32_t alef, bool finalForm) {
    switch (alef) {
        case 0x0622: return finalForm ? 0xFEF6 : 0xFEF5;
        case 0x0623: return finalForm ? 0xFEF8 : 0xFEF7;
        case 0x0625: return finalForm ? 0xFEFA : 0xFEF9;
        case 0x0627: return finalForm ? 0xFEFC : 0xFEFB;
        default: return 0;
    }
}

}  // namespace

const char* tr(Str key, Lang lang) {
    for (const auto& e : kStrings) {
        if (e.key == key) return lang == Lang::Arabic ? e.ar : e.en;
    }
    return "";
}

bool hasArabic(const std::string& utf8) {
    for (uint32_t cp : decodeUtf8(utf8)) {
        if ((cp >= 0x0600 && cp <= 0x06FF) || (cp >= 0xFB50 && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF)) {
            return true;
        }
    }
    return false;
}

bool hasRtl(const std::string& utf8) { return hasArabic(utf8); }

std::string shapeArabic(const std::string& utf8) {
    if (!hasArabic(utf8)) return utf8;
    const auto in = decodeUtf8(utf8);
    std::string out;
    out.reserve(utf8.size() + 8);
    for (size_t i = 0; i < in.size(); ++i) {
        const uint32_t cp = in[i];
        // Lam + alef ligature (must not be split by the joiner).
        if (cp == 0x0644 && i + 1 < in.size()) {
            int before = static_cast<int>(i) - 1;
            while (before >= 0 && isDiacritic(in[static_cast<size_t>(before)])) --before;
            bool connectsBack = false;
            if (before >= 0) {
                if (const Letter* p = findLetter(in[static_cast<size_t>(before)])) connectsBack = p->dual;
            }
            const uint32_t lig = lamAlef(in[i + 1], connectsBack);
            if (lig) {
                appendUtf8(out, lig);
                ++i;
                continue;
            }
        }
        const Letter* l = findLetter(cp);
        if (!l) {
            appendUtf8(out, cp);
            continue;
        }
        // Find the nearest non-diacritic neighbours.
        int prev = static_cast<int>(i) - 1;
        while (prev >= 0 && isDiacritic(in[static_cast<size_t>(prev)])) --prev;
        size_t next = i + 1;
        while (next < in.size() && isDiacritic(in[next])) ++next;
        bool prevJoins = false;
        if (prev >= 0) {
            if (const Letter* p = findLetter(in[static_cast<size_t>(prev)])) prevJoins = p->dual;
        }
        bool nextJoins = false;
        if (next < in.size()) {
            if (const Letter* n = findLetter(in[next])) nextJoins = n->joinsPrev;
        }
        int form = 0;  // isolated
        if (l->dual) {
            if (prevJoins && nextJoins) form = 3;
            else if (prevJoins) form = 1;
            else if (nextJoins) form = 2;
        } else if (prevJoins && l->forms[1]) {
            form = 1;
        }
        uint32_t shaped = l->forms[form] ? l->forms[form] : l->forms[0];
        appendUtf8(out, shaped);
    }
    return out;
}

std::string reorderVisual(const std::string& utf8) {
    if (!hasArabic(utf8)) return utf8;
    const auto cps = decodeUtf8(utf8);
    // Build clusters: base character plus following combining marks (and any
    // Latin/number run kept intact as a single LTR cluster group).
    struct Cluster {
        std::vector<uint32_t> cps;
        bool ltr = false;
    };
    std::vector<Cluster> clusters;
    for (size_t i = 0; i < cps.size();) {
        const uint32_t cp = cps[i];
        const bool ltr = (cp < 0x0590) && !isDiacritic(cp);
        Cluster c;
        c.ltr = ltr;
        c.cps.push_back(cp);
        ++i;
        if (ltr) {
            while (i < cps.size()) {
                const uint32_t n = cps[i];
                if (n >= 0x0590 || n == 0x060C) break;
                c.cps.push_back(n);
                ++i;
            }
        } else {
            while (i < cps.size() && isDiacritic(cps[i])) {
                c.cps.push_back(cps[i]);
                ++i;
            }
        }
        clusters.push_back(std::move(c));
    }
    std::string out;
    out.reserve(utf8.size());
    for (auto it = clusters.rbegin(); it != clusters.rend(); ++it) {
        for (uint32_t cp : it->cps) appendUtf8(out, cp);
    }
    return out;
}

std::string uiText(Str key, Lang lang) {
    const char* raw = tr(key, lang);
    if (lang != Lang::Arabic) return std::string(raw);
    return reorderVisual(shapeArabic(raw));
}

std::string uiText(const std::string& logical, Lang lang) {
    if (lang != Lang::Arabic || !hasArabic(logical)) return logical;
    return reorderVisual(shapeArabic(logical));
}

const char* langCode(Lang lang) { return lang == Lang::Arabic ? "ar" : "en"; }

Lang langFromCode(const std::string& code) { return code == "ar" ? Lang::Arabic : Lang::English; }

}  // namespace vc
