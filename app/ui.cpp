#include "ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

#include "util.h"

ImFont* vc::gFontRegular = nullptr;
ImFont* vc::gFontBold = nullptr;

namespace vc {
namespace {

// ---------------------------------------------------------------- palette --
const ImU32 kBg = IM_COL32(8, 11, 20, 255);
const ImU32 kBgTop = IM_COL32(12, 17, 30, 255);
const ImU32 kPanel = IM_COL32(14, 19, 33, 247);
const ImU32 kPanelAlt = IM_COL32(18, 25, 42, 255);
const ImU32 kCard = IM_COL32(22, 30, 49, 255);
const ImU32 kHover = IM_COL32(30, 41, 65, 255);
const ImU32 kStroke = IM_COL32(36, 48, 72, 255);
const ImU32 kStrokeSoft = IM_COL32(27, 37, 57, 255);
const ImU32 kText = IM_COL32(232, 239, 249, 255);
const ImU32 kTextDim = IM_COL32(146, 163, 189, 255);
const ImU32 kTextFaint = IM_COL32(101, 117, 143, 255);
const ImU32 kGreen = IM_COL32(52, 211, 153, 255);
const ImU32 kAmber = IM_COL32(245, 176, 65, 255);
const ImU32 kRed = IM_COL32(248, 113, 113, 255);
const ImU32 kWhite = IM_COL32(255, 255, 255, 255);

struct Accent {
    ImU32 c;
    ImU32 soft;
    const char* name;
};
const Accent kAccents[4] = {
    {IM_COL32(79, 141, 253, 255), IM_COL32(79, 141, 253, 46), "Azure"},
    {IM_COL32(34, 211, 238, 255), IM_COL32(34, 211, 238, 46), "Cyan"},
    {IM_COL32(167, 139, 250, 255), IM_COL32(167, 139, 250, 46), "Violet"},
    {IM_COL32(52, 211, 153, 255), IM_COL32(52, 211, 153, 46), "Emerald"},
};

ImU32 gAccent = kAccents[0].c;
ImU32 gAccentSoft = kAccents[0].soft;

ImU32 accentFor(int idx) { return kAccents[std::max(0, std::min(3, idx))].c; }

// ------------------------------------------------------------------ utils --
inline ImVec2 V(float x, float y) { return ImVec2(x, y); }

ImU32 alpha(ImU32 c, int a) { return (c & 0x00FFFFFFu) | (static_cast<ImU32>(a) << 24); }

float textW(ImFont* f, float size, const std::string& s) {
    if (!f) return 0.0f;
    return f->CalcTextSizeA(size, FLT_MAX, 0.0f, s.c_str()).x;
}

float textH(ImFont* f, float size, const std::string& s, float wrap = 0.0f) {
    if (!f) return 0.0f;
    return f->CalcTextSizeA(size, FLT_MAX, wrap, s.c_str()).y;
}

void text(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 c, const std::string& s, float wrap = 0.0f) {
    if (!f || s.empty()) return;
    dl->AddText(f, size, pos, c, s.c_str(), nullptr, wrap);
}

void ellipsized(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 c, const std::string& s, float maxw) {
    if (textW(f, size, s) <= maxw) {
        text(dl, f, size, pos, c, s);
        return;
    }
    std::string out = s;
    while (!out.empty() && textW(f, size, out + "…") > maxw) out.pop_back();
    text(dl, f, size, pos, c, out + "…");
}

bool hit(const char* id, ImVec2 a, ImVec2 b) {
    ImGui::SetCursorScreenPos(a);
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(std::max(1.0f, b.x - a.x), std::max(1.0f, b.y - a.y)));
    return pressed;
}

bool hovered(const char* id, ImVec2 a, ImVec2 b) {
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton(id, ImVec2(std::max(1.0f, b.x - a.x), std::max(1.0f, b.y - a.y)));
    return ImGui::IsItemHovered();
}

void panel(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 fill = kPanel, float radius = 16.0f) {
    dl->AddRectFilled(a, b, fill, radius);
    dl->AddRect(a, b, kStrokeSoft, radius, 0, 1.0f);
}

void sectionLabel(ImDrawList* dl, ImVec2 pos, const std::string& s) {
    text(dl, gFontBold, 10.5f, pos, kTextFaint, s);
}

void dot(ImDrawList* dl, ImVec2 c, ImU32 color, float r = 3.5f) {
    dl->AddCircleFilled(c, r + 2.5f, alpha(color, 40));
    dl->AddCircleFilled(c, r, color);
}

std::string initials(const std::string& name) {
    std::string out;
    bool start = true;
    for (char ch : name) {
        if (start && ch != ' ' && out.size() < 2) {
            out.push_back(static_cast<char>(toupper(static_cast<unsigned char>(ch))));
            start = false;
        }
        if (ch == ' ') start = true;
    }
    return out.empty() ? "VC" : out;
}

void avatar(ImDrawList* dl, ImVec2 center, float r, const std::string& name, uint32_t tint, bool ring = false) {
    const ImU32 base = tint ? IM_COL32((tint >> 16) & 0xFF, (tint >> 8) & 0xFF, tint & 0xFF, 255)
                            : IM_COL32(64, 96, 160, 255);
    dl->AddCircleFilled(center, r, base);
    dl->AddCircleFilled(V(center.x - r * 0.25f, center.y - r * 0.3f), r * 0.65f, alpha(kWhite, 16));
    const std::string ini = initials(name);
    ImVec2 sz = gFontBold->CalcTextSizeA(r * 0.9f, FLT_MAX, 0.0f, ini.c_str());
    text(dl, gFontBold, r * 0.9f, V(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), kWhite, ini);
    if (ring) dl->AddCircle(center, r + 2.0f, alpha(kGreen, 180), 0, 2.0f);
}

// -------------------------------------------------------------- controls --
struct ButtonStyle {
    ImU32 bg = kCard;
    ImU32 fg = kText;
    ImU32 border = 0;
    float radius = 9.0f;
    float font = 13.5f;
    bool bold = false;
};

bool uiButton(const char* id, ImVec2 a, float w, float h, const std::string& label, ButtonStyle st) {
    const ImVec2 b(a.x + w, a.y + h);
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton(id, ImVec2(w, h));
    const bool hov = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bg = st.bg;
    if (held) bg = alpha(kWhite, 30);
    else if (hov) bg = alpha(kWhite, 18);
    dl->AddRectFilled(a, b, bg, st.radius);
    if (st.border) dl->AddRect(a, b, st.border, st.radius, 0, 1.0f);
    ImFont* f = st.bold ? gFontBold : gFontRegular;
    ImVec2 sz = f->CalcTextSizeA(st.font, FLT_MAX, 0.0f, label.c_str());
    text(dl, f, st.font, V(a.x + (w - sz.x) * 0.5f, a.y + (h - sz.y) * 0.5f), st.fg, label);
    return ImGui::IsItemDeactivated() && hov;
}

bool iconButton(const char* id, ImVec2 a, float w, float h, const char* icon, bool active, bool danger = false) {
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton(id, ImVec2(w, h));
    const bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bg = active ? gAccentSoft : (hov ? alpha(kWhite, 14) : alpha(kWhite, 6));
    dl->AddRectFilled(a, V(a.x + w, a.y + h), bg, 10.0f);
    if (active) dl->AddRect(a, V(a.x + w, a.y + h), alpha(gAccent, 120), 10.0f, 0, 1.0f);
    const ImU32 fg = danger ? kRed : (active ? gAccent : kTextDim);
    ImVec2 sz = gFontBold->CalcTextSizeA(15.0f, FLT_MAX, 0.0f, icon);
    text(dl, gFontBold, 15.0f, V(a.x + (w - sz.x) * 0.5f, a.y + (h - sz.y) * 0.5f), fg, icon);
    return ImGui::IsItemDeactivated() && hov;
}

// Text input that keeps a std::string alive across frames.
int resizeCallback(ImGuiInputTextCallbackData* data) {
    auto* s = static_cast<std::string*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        s->resize(static_cast<size_t>(data->BufTextLen));
        data->Buf = s->data();
    }
    return 0;
}

bool uiInput(const char* id, std::string& value, const char* hint, float w, float h = 34.0f, bool multiline = false,
             int lines = 1, ImGuiInputTextFlags flags = 0) {
    ImGui::SetNextItemWidth(w);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(11, (h - ImGui::GetFontSize()) * 0.5f - 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, kCard);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, kHover);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, kHover);
    ImGui::PushStyleColor(ImGuiCol_Border, kStroke);
    ImGui::PushStyleColor(ImGuiCol_Text, kText);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, kTextFaint);
    ImGui::PushStyleColor(ImGuiCol_Button, kCard);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kHover);
    bool changed = false;
    if (multiline) {
        changed = ImGui::InputTextMultiline(id, value.data(), value.capacity() + 1, ImVec2(w, h), flags, resizeCallback,
                                            &value);
    } else {
        changed = ImGui::InputTextWithHint(id, hint, value.data(), value.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize,
                                           resizeCallback, &value);
    }
    ImGui::PopStyleColor(8);
    ImGui::PopStyleVar(2);
    return changed;
}

void formLabel(const std::string& s) {
    ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
    ImGui::TextUnformatted(s.c_str());
    ImGui::PopStyleColor();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 2.0f);
}

bool combo(const char* id, int* current, const char* const items[], int count, float w) {
    ImGui::SetNextItemWidth(w);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, kCard);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, kHover);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, kPanelAlt);
    ImGui::PushStyleColor(ImGuiCol_Border, kStroke);
    ImGui::PushStyleColor(ImGuiCol_Header, gAccentSoft);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, alpha(gAccent, 70));
    const bool changed = ImGui::Combo(id, current, items, count);
    ImGui::PopStyleColor(6);
    ImGui::PopStyleVar();
    return changed;
}

// ------------------------------------------------------------- components --
void brandMark(ImDrawList* dl, ImVec2 a, float size) {
    const ImVec2 b(a.x + size, a.y + size);
    dl->AddRectFilled(a, b, alpha(gAccent, 36), size * 0.28f);
    dl->AddRect(a, b, alpha(gAccent, 120), size * 0.28f, 0, 1.0f);
    const ImVec2 c(a.x + size * 0.5f, a.y + size * 0.5f);
    dl->AddCircle(c, size * 0.26f, gAccent, 0, 2.2f);
    dl->AddCircleFilled(V(c.x, c.y), size * 0.085f, gAccent);
    dl->AddCircleFilled(V(c.x + size * 0.26f, c.y - size * 0.2f), size * 0.055f, alpha(kGreen, 220));
}

void statusPill(ImDrawList* dl, ImVec2 a, const std::string& label, ImU32 color, float font = 12.5f) {
    const float w = textW(gFontBold, font, label) + 34.0f;
    dl->AddRectFilled(a, V(a.x + w, a.y + 26.0f), alpha(color, 26), 13.0f);
    dl->AddRect(a, V(a.x + w, a.y + 26.0f), alpha(color, 90), 13.0f, 0, 1.0f);
    dot(dl, V(a.x + 13.0f, a.y + 13.0f), color, 3.2f);
    text(dl, gFontBold, font, V(a.x + 23.0f, a.y + 13.0f - textH(gFontBold, font, label) * 0.5f), color, label);
}

ImU32 iceColor(const std::string& state) {
    if (state == "Ready") return kGreen;
    if (state == "Gathering") return kAmber;
    if (state == "Degraded") return kAmber;
    if (state == "Failed") return kRed;
    return kTextFaint;
}

std::string localizedIce(AppUi& ui, const std::string& state) {
    if (ui.lang != Lang::Arabic) return state;
    if (state == "Ready") return uiText(Str::Ready, ui.lang);
    if (state == "Gathering") return uiText(Str::Gathering, ui.lang);
    if (state == "Degraded") return uiText(Str::Degraded, ui.lang);
    if (state == "Failed") return uiText(Str::Failed, ui.lang);
    return state;
}

// ------------------------------------------------------------------ views --
struct Layout {
    ImVec2 display;
    float top = 56.0f;
    float status = 30.0f;
    float side = 274.0f;
    float settings = 348.0f;
    float gap = 12.0f;
    bool settings_open = true;
};

void drawTopBar(ImDrawList* dl, Layout& L, Engine& engine, AppUi& ui) {
    const float w = L.display.x;
    dl->AddRectFilled(V(0, 0), V(w, L.top), kBgTop, 0.0f);
    dl->AddLine(V(0, L.top), V(w, L.top), kStrokeSoft, 1.0f);

    brandMark(dl, V(20, 13), 30);

    text(dl, gFontBold, 16.5f, V(60, 12), kText, "VoiceConnect");
    text(dl, gFontBold, 10.0f, V(60, 32), gAccent, "P2P  ·  v0.2.0");

    // center: connection state
    const EngineStats st = engine.stats();
    const std::string state = st.conn_state == "Connected" ? tr(Str::Connected, ui.lang)
                             : st.conn_state == "Offline" ? tr(Str::Offline, ui.lang)
                                                          : tr(Str::Searching, ui.lang);
    const ImU32 color = st.conn_state == "Connected" ? kGreen : (st.conn_state == "Offline" ? kRed : kAmber);
    const std::string pill = state + "  ·  " + std::to_string(st.peers_online) + " " + tr(Str::Online, ui.lang);
    const float pw = textW(gFontBold, 12.5f, pill) + 46.0f;
    statusPill(dl, V(w * 0.5f - pw * 0.5f, 15), pill, color);

    // right: language, settings, window buttons
    float x = w - 20.0f;
    x -= 30.0f;
    const bool closeHover = hovered("##close", V(x, 14), V(x + 28, 42));
    dl->AddRectFilled(V(x, 14), V(x + 28, 42), closeHover ? alpha(kRed, 46) : alpha(kWhite, 5), 8.0f);
    text(dl, gFontBold, 15.0f, V(x + 9, 19), closeHover ? kRed : kTextDim, "×");

    x -= 36.0f;
    const bool maxHover = hovered("##maximize", V(x, 14), V(x + 28, 42));
    dl->AddRectFilled(V(x, 14), V(x + 28, 42), maxHover ? alpha(kWhite, 14) : alpha(kWhite, 5), 8.0f);
    text(dl, gFontBold, 13.0f, V(x + 7, 20), kTextDim, ui.window_maximized ? "❐" : "□");

    x -= 36.0f;
    const bool minHover = hovered("##min", V(x, 14), V(x + 28, 42));
    dl->AddRectFilled(V(x, 14), V(x + 28, 42), minHover ? alpha(kWhite, 14) : alpha(kWhite, 5), 8.0f);
    text(dl, gFontBold, 15.0f, V(x + 10, 22), kTextDim, "–");

    x -= 110.0f;
    const std::string langLabel = ui.lang == Lang::English ? "العربية" : "English";
    if (uiButton("##lang", V(x, 14), 100, 28, uiText(langLabel, Lang::English),
                 ButtonStyle{kCard, kText, kStrokeSoft, 8.0f, 12.5f, true})) {
        ui.lang = ui.lang == Lang::English ? Lang::Arabic : Lang::English;
        ui.rtl = ui.lang == Lang::Arabic;
    }

    x -= 104.0f;
    if (uiButton("##settingsToggle", V(x, 14), 94, 28, uiText(Str::Settings, ui.lang),
                 ButtonStyle{ui.show_settings ? gAccentSoft : kCard, ui.show_settings ? gAccent : kText, kStrokeSoft,
                             8.0f, 12.5f, true})) {
        ui.show_settings = !ui.show_settings;
    }
    x -= 78.0f;
    if (uiButton("##globeToggle", V(x, 14), 70, 28, "Globe",
                 ButtonStyle{ui.show_globe ? gAccentSoft : kCard, ui.show_globe ? gAccent : kText, kStrokeSoft,
                             8.0f, 12.0f, true})) ui.show_globe = !ui.show_globe;

    if (closeHover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ui.request_close = true;
    if (minHover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ui.request_minimize = true;
    if (maxHover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ui.request_toggle_maximize = true;
}

void drawSidebar(ImDrawList* dl, Layout& L, Engine& engine, AppUi& ui, ImVec2 a, ImVec2 b) {
    panel(dl, a, b);
    const float pad = 16.0f;
    float y = a.y + 14.0f;
    const float w = b.x - a.x;

    // -- network & connection -------------------------------------------------
    sectionLabel(dl, V(a.x + pad, y), uiText(Str::NetworkConnection, ui.lang));
    y += 18.0f;
    const EngineStats st = engine.stats();
    struct Row {
        const char* label;
        std::string value;
    };
    const Row rows[3] = {
        {tr(Str::LocalIp, ui.lang), st.local_ip.empty() ? "—" : st.local_ip},
        {tr(Str::PublicIp, ui.lang), st.public_ip.empty() ? "—" : st.public_ip},
        {tr(Str::NatType, ui.lang), st.nat_type.empty() ? "—" : st.nat_type},
    };
    for (const auto& r : rows) {
        text(dl, gFontRegular, 12.0f, V(a.x + pad, y), kTextFaint, uiText(r.label, Lang::English));
        ellipsized(dl, gFontRegular, 12.0f, V(a.x + 100.0f, y), kText, r.value, w - pad - 108.0f);
        y += 19.0f;
    }

    // ICE chip + detail
    y += 2.0f;
    const std::string iceState = localizedIce(ui, st.ice_state.empty() ? "Idle" : st.ice_state);
    const ImU32 iceC = iceColor(st.ice_state);
    dl->AddRectFilled(V(a.x + pad, y), V(a.x + pad + 104.0f, y + 24.0f), alpha(iceC, 26), 8.0f);
    dl->AddRect(V(a.x + pad, y), V(a.x + pad + 104.0f, y + 24.0f), alpha(iceC, 80), 8.0f, 0, 1.0f);
    dot(dl, V(a.x + pad + 12.0f, y + 12.0f), iceC, 3.0f);
    text(dl, gFontBold, 11.0f, V(a.x + pad + 22.0f, y + 6.5f), iceC, iceState);
    const std::string cand = std::to_string(st.ice_candidates) + " " + tr(Str::Candidates, ui.lang);
    text(dl, gFontRegular, 10.5f, V(a.x + pad + 112.0f, y + 7.5f), kTextFaint, cand);
    y += 28.0f;
    ellipsized(dl, gFontRegular, 10.8f, V(a.x + pad, y), kTextDim, uiText(st.ice_detail, ui.lang), w - pad * 2.0f);
    y += 16.0f;
    if (uiButton("##retryIce", V(a.x + pad, y), 92, 24, uiText(Str::Retry, ui.lang),
                 ButtonStyle{kCard, kText, kStrokeSoft, 7.0f, 11.5f, true})) {
        engine.retryIce();
        ui.toast = "ICE retry requested";
        ui.toast_until = ImGui::GetTime() + 3.0;
    }
    if (uiButton("##iceDiag", V(a.x + pad + 98, y), w - pad * 2.0f - 98.0f, 24, uiText(Str::IceDiagnostics, ui.lang),
                 ButtonStyle{alpha(kWhite, 0), kTextDim, 0, 7.0f, 11.5f, false})) {
        ui.diagnostics = true;
    }

    // Configured endpoints are deliberately distinguished from reachable ones;
    // the ICE status above is the live STUN probing result.
    const Settings endpointSettings = engine.settings();
    const std::string stunConfigured = std::to_string(endpointSettings.stun_servers.size()) + " STUN configured";
    const std::string turnConfigured = endpointSettings.turn_server.empty() ? "TURN not configured" : "TURN configured";
    const std::string signalConfigured = endpointSettings.signaling_url.empty() ? "Signaling: LAN discovery" : "Signaling configured";
    y += 30.0f;
    text(dl, gFontRegular, 10.5f, V(a.x + pad, y), kTextFaint, stunConfigured);
    y += 15.0f;
    text(dl, gFontRegular, 10.5f, V(a.x + pad, y), endpointSettings.turn_server.empty() ? kTextFaint : kTextDim, turnConfigured);
    y += 15.0f;
    text(dl, gFontRegular, 10.5f, V(a.x + pad, y), endpointSettings.signaling_url.empty() ? kTextFaint : kTextDim, signalConfigured);
    y += 18.0f;
    dl->AddLine(V(a.x + pad, y), V(b.x - pad, y), kStrokeSoft, 1.0f);
    y += 14.0f;

    // -- global room ----------------------------------------------------------
    sectionLabel(dl, V(a.x + pad, y), uiText(Str::GlobalRoom, ui.lang));
    y += 18.0f;
    const float cardH = 92.0f;
    dl->AddRectFilled(V(a.x + pad, y), V(b.x - pad, y + cardH), kCard, 12.0f);
    dl->AddRect(V(a.x + pad, y), V(b.x - pad, y + cardH), alpha(gAccent, 60), 12.0f, 0, 1.0f);
    // globe
    const ImVec2 gc(a.x + pad + 30.0f, y + 32.0f);
    dl->AddCircle(gc, 14.0f, alpha(gAccent, 220), 0, 1.6f);
    dl->AddLine(V(gc.x - 14, gc.y), V(gc.x + 14, gc.y), alpha(gAccent, 150), 1.2f);
    dl->AddLine(V(gc.x, gc.y - 14), V(gc.x, gc.y + 14), alpha(gAccent, 120), 1.2f);
    text(dl, gFontBold, 14.0f, V(a.x + pad + 52.0f, y + 14.0f), kText, uiText(ui.room_name, Lang::English));
    const std::string guidLine = "GUID: " + (engine.store().activeAccount() ? engine.store().activeAccount()->tag : "--------");
    text(dl, gFontRegular, 10.5f, V(a.x + pad + 52.0f, y + 33.0f), kTextFaint, guidLine);
    const std::string members = std::to_string(std::max(1, st.peers_online)) + " " + tr(Str::Peers, ui.lang);
    text(dl, gFontRegular, 11.0f, V(a.x + pad + 52.0f, y + 51.0f), kTextDim, members);
    dot(dl, V(b.x - pad - 16.0f, y + 20.0f), st.peers_online ? kGreen : kTextFaint, 3.0f);

    const bool joined = engine.myLobbyId() != 0;
    if (uiButton("##join", V(a.x + pad + 12, y + cardH - 34.0f), 88, 24,
                 uiText(joined ? Str::Leave : Str::Join, ui.lang),
                 ButtonStyle{joined ? kPanelAlt : gAccent, joined ? kText : kWhite, 0, 7.0f, 11.5f, true})) {
        bool ok = false;
        std::string msg;
        if (joined) {
            engine.leaveLobby();
            ok = true;
            msg = "Left the room";
        } else {
            const auto lobbies = engine.lobbies();
            if (!lobbies.empty()) {
                ok = engine.joinLobby(lobbies.front().id);
                msg = ok ? "Joined " + lobbies.front().name : "Room is locked";
            } else {
                ok = engine.hostLobby("Global Room", 16, true);
                msg = ok ? "Hosting the global room" : engine.lastError();
            }
        }
        ui.toast = msg;
        ui.toast_until = ImGui::GetTime() + 3.5;
        (void)ok;
    }

    y += cardH + 18.0f;

    // -- peers ---------------------------------------------------------------
    sectionLabel(dl, V(a.x + pad, y), uiText(Str::Peers, ui.lang) + "  ·  " + std::to_string(ui.peers.size()));
    y += 18.0f;
    const float listBottom = b.y - 16.0f;
    if (ui.peers.empty()) {
        text(dl, gFontBold, 12.0f, V(a.x + pad, y + 4.0f), kTextDim, uiText(Str::NoPeers, ui.lang));
        text(dl, gFontRegular, 10.5f, V(a.x + pad, y + 21.0f), kTextFaint, uiText(Str::NoPeersHint, ui.lang),
             w - pad * 2.0f);
        y += 52.0f;
    } else {
        int shown = 0;
        for (const auto& p : ui.peers) {
            if (y + 44.0f > listBottom) break;
            const ImVec2 rowA(a.x + pad - 6.0f, y - 4.0f);
            const ImVec2 rowB(b.x - pad + 6.0f, y + 38.0f);
            ImGui::SetCursorScreenPos(rowA);
            ImGui::InvisibleButton(("##peer" + p.guid).c_str(), V(rowB.x - rowA.x, rowB.y - rowA.y));
            if (ImGui::IsItemHovered()) dl->AddRectFilled(rowA, rowB, alpha(kWhite, 6), 10.0f);
            avatar(dl, V(rowA.x + 22.0f, rowA.y + 21.0f), 15.0f, p.name, p.tint, p.speaking);
            text(dl, gFontBold, 12.5f, V(rowA.x + 46.0f, rowA.y + 8.0f), kText, uiText(p.name, ui.lang));
            ellipsized(dl, gFontRegular, 10.5f, V(rowA.x + 46.0f, rowA.y + 24.0f), kTextFaint,
                       uiText(p.detail, ui.lang), rowB.x - rowA.x - 66.0f);
            dot(dl, V(rowB.x - 12.0f, rowA.y + 12.0f), p.online ? kGreen : kTextFaint, 3.0f);
            y += 44.0f;
            if (++shown >= 6) break;
        }
    }

    // -- contacts / rooms ----------------------------------------------------
    if (y + 26.0f < b.y) {
        sectionLabel(dl, V(a.x + pad, y), uiText(Str::Contacts, ui.lang));
        y += 18.0f;
        const auto& contacts = engine.store().contacts;
        if (contacts.empty()) {
            text(dl, gFontRegular, 10.5f, V(a.x + pad, y), kTextFaint, "—", w);
            y += 20.0f;
        } else {
            for (size_t i = 0; i < contacts.size() && y + 24.0f < b.y; ++i) {
                avatar(dl, V(a.x + pad + 11.0f, y + 10.0f), 10.0f, contacts[i].nickname, 0);
                text(dl, gFontRegular, 11.5f, V(a.x + pad + 28.0f, y + 3.0f), kTextDim,
                     uiText(contacts[i].nickname, ui.lang));
                y += 24.0f;
            }
        }
    }
    if (y + 24.0f < b.y) {
        sectionLabel(dl, V(a.x + pad, y), uiText(Str::Rooms, ui.lang));
        y += 18.0f;
        const auto lobbies = engine.lobbies();
        if (lobbies.empty()) {
            text(dl, gFontRegular, 10.5f, V(a.x + pad, y), kTextFaint, "—", w);
        } else {
            for (const auto& lb : lobbies) {
                if (y + 22.0f > b.y) break;
                dl->AddCircleFilled(V(a.x + pad + 4.0f, y + 8.0f), 3.0f, gAccent);
                text(dl, gFontRegular, 11.5f, V(a.x + pad + 14.0f, y + 1.0f), kTextDim,
                     uiText(lb.name, ui.lang) + "  ·  " + std::to_string(lb.members));
                y += 22.0f;
            }
        }
    }
}

void drawMessage(ImDrawList* dl, Layout& L, AppUi& ui, const UiMessage& m, float x0, float x1, float& y) {
    const float maxBubble = std::min(520.0f, (x1 - x0) * 0.72f);
    if (m.system) {
        const std::string t = uiText(m.body, ui.lang);
        const float w = textW(gFontRegular, 11.0f, t) + 26.0f;
        dl->AddRectFilled(V((x0 + x1) * 0.5f - w * 0.5f, y), V((x0 + x1) * 0.5f + w * 0.5f, y + 22.0f),
                          alpha(kWhite, 8), 11.0f);
        text(dl, gFontRegular, 11.0f, V((x0 + x1) * 0.5f - textW(gFontRegular, 11.0f, t) * 0.5f, y + 4.5f),
             kTextFaint, t);
        y += 32.0f;
        return;
    }
    const float bw = std::min(maxBubble, textW(gFontRegular, 13.0f, uiText(m.body, ui.lang)) + 28.0f);
    const float bh = textH(gFontRegular, 13.0f, uiText(m.body, ui.lang), bw - 24.0f) + 22.0f;
    const float avatarR = 14.0f;
    if (m.mine) {
        const float right = x1 - 6.0f;
        const ImVec2 a(right - bw, y);
        dl->AddRectFilled(a, V(right, y + bh), alpha(gAccent, 40), 12.0f);
        dl->AddRect(a, V(right, y + bh), alpha(gAccent, 90), 12.0f, 0, 1.0f);
        text(dl, gFontRegular, 13.0f, V(a.x + 12.0f, a.y + 10.0f), kText, uiText(m.body, ui.lang), bw - 24.0f);
        text(dl, gFontRegular, 9.8f, V(right - 46.0f, y + bh + 3.0f), kTextFaint, m.time);
        y += bh + 20.0f;
        return;
    }
    avatar(dl, V(x0 + 20.0f, y + 16.0f), avatarR, m.author, 0, false);
    text(dl, gFontBold, 11.5f, V(x0 + 42.0f, y + 1.0f), kTextDim, uiText(m.author, ui.lang));
    const ImVec2 a(x0 + 42.0f, y + 18.0f);
    dl->AddRectFilled(a, V(a.x + bw, a.y + bh), kPanelAlt, 12.0f);
    dl->AddRect(a, V(a.x + bw, a.y + bh), kStrokeSoft, 12.0f, 0, 1.0f);
    text(dl, gFontRegular, 13.0f, V(a.x + 12.0f, a.y + 10.0f), kText, uiText(m.body, ui.lang), bw - 24.0f);
    text(dl, gFontRegular, 9.8f, V(a.x + bw + 8.0f, a.y + bh - 12.0f), kTextFaint, m.time);
    y += bh + 24.0f;
}


void drawGlobeMap(ImDrawList* dl, Engine& engine, AppUi& ui, ImVec2 a, ImVec2 b) {
    const float pad = 22.0f;
    text(dl, gFontBold, 16.0f, V(a.x + pad, a.y + 16.0f), kText, "Peer globe");
    text(dl, gFontRegular, 10.8f, V(a.x + pad, a.y + 40.0f), kTextFaint,
         "Approximate positions shared by peers; IP addresses are routing hints, not geographic coordinates.");
    dl->AddLine(V(a.x + pad, a.y + 62.0f), V(b.x - pad, a.y + 62.0f), kStrokeSoft, 1.0f);

    const auto cache = engine.store().discoveryCacheSnapshot();
    size_t located = 0;
    for (const auto& peer : cache.peers) if (peer.has_location && peer.trust != DiscoveryTrust::Blocked) ++located;
    const float panelTop = a.y + 76.0f;
    const float panelBottom = b.y - 18.0f;
    const float mapCx = a.x + (b.x - a.x) * 0.43f;
    const float mapCy = (panelTop + panelBottom) * 0.5f + 4.0f;
    const float radius = std::max(54.0f, std::min((b.x - a.x) * 0.31f, (panelBottom - panelTop) * 0.43f));
    dl->AddCircleFilled(V(mapCx, mapCy), radius, IM_COL32(13, 34, 57, 255), 96);
    dl->AddCircle(V(mapCx, mapCy), radius, alpha(gAccent, 210), 96, 2.0f);
    for (int i = -2; i <= 2; ++i) {
        const float k = static_cast<float>(i) / 3.0f;
        const float rr = radius * std::sqrt(std::max(0.0f, 1.0f - k * k));
        dl->AddEllipse(V(mapCx, mapCy), V(radius, rr), alpha(gAccent, 48), 0.0f, 64, 1.0f);
        dl->AddEllipse(V(mapCx, mapCy), V(rr, radius), alpha(gAccent, 40), 0.0f, 64, 1.0f);
    }
    // Approximate continent silhouettes are deliberately schematic, not a navigation map.
    dl->AddBezierCubic(V(mapCx - radius * 0.78f, mapCy - radius * 0.28f),
        V(mapCx - radius * 0.54f, mapCy - radius * 0.70f), V(mapCx - radius * 0.12f, mapCy - radius * 0.48f),
        V(mapCx - radius * 0.18f, mapCy - radius * 0.12f), alpha(kGreen, 45), 5.0f);
    dl->AddBezierCubic(V(mapCx - radius * 0.18f, mapCy + radius * 0.02f),
        V(mapCx - radius * 0.04f, mapCy + radius * 0.26f), V(mapCx - radius * 0.26f, mapCy + radius * 0.52f),
        V(mapCx - radius * 0.10f, mapCy + radius * 0.78f), alpha(kGreen, 45), 5.0f);
    dl->AddBezierCubic(V(mapCx + radius * 0.08f, mapCy - radius * 0.48f),
        V(mapCx + radius * 0.64f, mapCy - radius * 0.72f), V(mapCx + radius * 0.76f, mapCy - radius * 0.18f),
        V(mapCx + radius * 0.46f, mapCy + radius * 0.10f), alpha(kGreen, 45), 5.0f);

    const float listX = a.x + (b.x - a.x) * 0.72f;
    text(dl, gFontBold, 12.0f, V(listX, panelTop + 8.0f), kText, "Discovered peers");
    text(dl, gFontRegular, 10.0f, V(listX, panelTop + 27.0f), kTextFaint,
         std::to_string(cache.peers.size()) + " saved  ·  " + std::to_string(located) + " mapped");
    float rowY = panelTop + 52.0f;
    int row = 0;
    for (const auto& peer : cache.peers) {
        if (peer.trust == DiscoveryTrust::Blocked || row >= 10 || rowY + 36.0f > panelBottom) continue;
        const std::string label = peer.display_name.empty() ? peer.peer_id : peer.display_name;
        text(dl, gFontBold, 10.5f, V(listX, rowY), kText, label);
        text(dl, gFontRegular, 9.5f, V(listX, rowY + 15.0f), kTextFaint,
             (peer.endpoint.empty() ? "IP unavailable" : peer.endpoint) +
             (peer.has_location ? "  ·  " + std::to_string(peer.latitude).substr(0, 6) + ", " +
                 std::to_string(peer.longitude).substr(0, 7) : "  ·  location not shared"));
        if (peer.has_location) {
            const double lat = peer.latitude * 3.14159265358979323846 / 180.0;
            const double lon = peer.longitude * 3.14159265358979323846 / 180.0;
            const double px = std::cos(lat) * std::sin(lon);
            const double py = -std::sin(lat);
            const double pz = std::cos(lat) * std::cos(lon);
            if (pz >= 0.0) {
                const ImVec2 marker(mapCx + static_cast<float>(px) * radius * 0.88f,
                                    mapCy + static_cast<float>(py) * radius * 0.88f);
                dl->AddCircleFilled(marker, 5.0f, peer.trust == DiscoveryTrust::Approved ? kGreen : kAmber, 16);
                dl->AddCircle(marker, 8.0f, alpha(kWhite, 170), 16, 1.0f);
            }
        }
        rowY += 38.0f;
        ++row;
    }
    if (located == 0) {
        text(dl, gFontBold, 12.0f, V(mapCx - radius * 0.65f, mapCy + radius + 24.0f), kAmber,
             "No peers have shared map coordinates yet.");
    }
    text(dl, gFontRegular, 9.5f, V(a.x + pad, b.y - 16.0f), kTextFaint,
         "IP-only records are listed but not plotted. No third-party IP geolocation lookup is performed.");
}

void drawChat(ImDrawList* dl, Layout& L, Engine& engine, AppUi& ui, ImVec2 a, ImVec2 b) {
    panel(dl, a, b);
    const float pad = 18.0f;
    const float headerH = 64.0f;

    text(dl, gFontBold, 16.0f, V(a.x + pad, a.y + 16.0f), kText, uiText(ui.room_name, Lang::English));
    const EngineStats st = engine.stats();
    std::string sub = std::to_string(std::max(1, st.peers_online)) + " " + tr(Str::Peers, ui.lang) +
                      "  ·  " + tr(Str::Encryption, ui.lang);
    // Surface the explicit call lifecycle (see call_session.h) in both
    // languages: Calling… / Connecting… / In call.
    if (!ui.peers.empty()) {
        const CallState cs = engine.callState(ui.peers.front().guid);
        if (cs == CallState::Inviting || cs == CallState::Connecting ||
            cs == CallState::Connected) {
            const Str stateKey = cs == CallState::Inviting    ? Str::Calling
                                 : cs == CallState::Connecting ? Str::Connecting
                                                               : Str::InCall;
            sub += std::string("  ·  ") + tr(stateKey, ui.lang);
        }
    }
    text(dl, gFontRegular, 11.0f, V(a.x + pad, a.y + 39.0f), kTextFaint, sub);

    float bx = b.x - pad - 34.0f;
    if (iconButton("##call", V(bx, a.y + 17.0f), 34, 30, "☎", engine.inCall())) {
        if (engine.inCall()) engine.endCall();
        else if (!ui.peers.empty()) engine.callPeer(ui.peers.front().guid);
    }
    bx -= 40.0f;
    if (iconButton("##video", V(bx, a.y + 17.0f), 34, 30, "▶", false)) {
        ui.toast = "Video capture is not part of this build (voice only)";
        ui.toast_until = ImGui::GetTime() + 3.5;
    }
    bx -= 40.0f;
    if (iconButton("##screen", V(bx, a.y + 17.0f), 34, 30, "▣", false)) {
        ui.toast = "Screen sharing is not part of this build (voice only)";
        ui.toast_until = ImGui::GetTime() + 3.5;
    }

    dl->AddLine(V(a.x + pad, a.y + headerH), V(b.x - pad, a.y + headerH), kStrokeSoft, 1.0f);

    const float composerH = 86.0f;
    const float listTop = a.y + headerH + 10.0f;
    const float listBottom = b.y - composerH - 8.0f;

    dl->PushClipRect(V(a.x + 2, listTop), V(b.x - 2, listBottom), true);
    float y = listTop + 8.0f;
    if (ui.messages.empty()) {
        text(dl, gFontBold, 14.0f, V(a.x + (b.x - a.x) * 0.5f - 60.0f, y + 30.0f), kTextDim,
             uiText(Str::NoMessages, ui.lang));
        text(dl, gFontRegular, 11.5f, V(a.x + (b.x - a.x) * 0.5f - 70.0f, y + 52.0f), kTextFaint,
             uiText(Str::NoMessagesHint, ui.lang));
    }
    for (const auto& m : ui.messages) {
        if (y > listBottom + 200.0f) break;
        drawMessage(dl, L, ui, m, a.x + pad, b.x - pad, y);
    }
    dl->PopClipRect();

    // composer
    const ImVec2 ca(a.x + pad, b.y - composerH + 6.0f);
    const float cw = b.x - a.x - pad * 2.0f;
    dl->AddRectFilled(ca, V(ca.x + cw, ca.y + 48.0f), kCard, 24.0f);
    dl->AddRect(ca, V(ca.x + cw, ca.y + 48.0f), kStroke, 24.0f, 0, 1.0f);

    ImGui::SetCursorScreenPos(V(ca.x + 18.0f, ca.y + 14.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, kText);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, kTextFaint);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 0));
    ImGui::SetNextItemWidth(cw - 200.0f);
    const bool submitted = ImGui::InputTextWithHint("##composer", tr(Str::TypeMessageHint, ui.lang), ui.draft.data(),
                                                    ui.draft.capacity() + 1,
                                                    ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue,
                                                    resizeCallback, &ui.draft);
    ImGui::PopStyleColor(6);

    if (iconButton("##emoji", V(ca.x + cw - 150.0f, ca.y + 9.0f), 32, 30, "☺", false)) {
        ui.draft += "🙂";
    }
    if (iconButton("##mic", V(ca.x + cw - 114.0f, ca.y + 9.0f), 32, 30, "●", engine.muted())) {
        engine.setMuted(!engine.muted());
    }
    const std::string sendLabel = uiText(Str::Send, ui.lang);
    if (iconButton("##send", V(ca.x + cw - 78.0f, ca.y + 9.0f), 68, 30, sendLabel.c_str(), true) || submitted) {
        if (!ui.draft.empty()) {
            engine.sendText(ui.draft, engine.myLobbyId() ? "#" + std::to_string(engine.myLobbyId()) : "");
            UiMessage m;
            m.author = "You";
            m.body = ui.draft;
            m.mine = true;
            m.time = formatTime(nowSec()).substr(11);
            ui.messages.push_back(m);
            ui.draft.clear();
            ui.draft.reserve(512);
        }
    }
    const std::string hint = engine.muted() ? tr(Str::Muted, ui.lang)
                                            : (engine.settings().push_to_talk ? tr(Str::PushToTalk, ui.lang) : "");
    if (!hint.empty()) text(dl, gFontRegular, 10.0f, V(ca.x + 18.0f, b.y - 26.0f), kTextFaint, hint);
    text(dl, gFontRegular, 10.0f, V(b.x - pad - 150.0f, b.y - 26.0f), kTextFaint, "Enter ↵");
}

void drawSettings(ImDrawList* dl, Layout& L, Engine& engine, AppUi& ui, ImVec2 a, ImVec2 b) {
    panel(dl, a, b, kPanel);
    const float pad = 18.0f;
    const float x = a.x + pad;
    const float w = b.x - a.x - pad * 2.0f;
    float cy = a.y + 16.0f;

    text(dl, gFontBold, 15.0f, V(x, cy), kText, uiText(Str::Settings, ui.lang));
    cy += 30.0f;

    // tabs
    const char* tabs[3] = {tr(Str::NetworkTab, ui.lang), tr(Str::AudioTab, ui.lang), tr(Str::AppearanceTab, ui.lang)};
    const float tw = (w - 8.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const ImVec2 ta(x + i * (tw + 4.0f), cy);
        const bool active = ui.tab == i;
        dl->AddRectFilled(ta, V(ta.x + tw, ta.y + 28.0f), active ? gAccentSoft : alpha(kWhite, 5), 8.0f);
        if (active) dl->AddRect(ta, V(ta.x + tw, ta.y + 28.0f), alpha(gAccent, 90), 8.0f, 0, 1.0f);
        text(dl, gFontBold, 11.5f, V(ta.x + (tw - textW(gFontBold, 11.5f, tabs[i])) * 0.5f, ta.y + 7.0f),
             active ? gAccent : kTextDim, tabs[i]);
        if (hit(("##tab" + std::to_string(i)).c_str(), ta, V(ta.x + tw, ta.y + 28.0f))) ui.tab = i;
    }
    cy += 40.0f;

    // Every control is placed explicitly: ImGui's flow layout resets the line
    // when items are positioned far to the right, so the cursor is re-anchored
    // before each widget.
    const float rowLabel = 15.0f;
    const float rowGap = 7.0f;
    auto anchor = [&](float y) { ImGui::SetCursorScreenPos(V(x, y)); };
    auto labelAt = [&](Str key, float y) {
        anchor(y);
        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::TextUnformatted(uiText(key, ui.lang).c_str());
        ImGui::PopStyleColor();
    };
    auto hintAt = [&](const std::string& s, float y, float width, ImU32 color) {
        anchor(y);
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::PushTextWrapPos(x + width);
        ImGui::TextWrapped("%s", s.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    };

    const float bodyTop = cy;
    const float footerTop = b.y - 96.0f;
    dl->PushClipRect(V(a.x + 2, bodyTop), V(b.x - 2, footerTop - 6.0f), true);

    if (ui.tab == 0) {
        labelAt(Str::IpFamily, cy);
        cy += rowLabel;
        anchor(cy);
        const char* fams[3] = {tr(Str::Ipv4Preferred, ui.lang), tr(Str::Ipv6, ui.lang), tr(Str::Auto, ui.lang)};
        combo("##ipfam", &ui.ip_family, fams, 3, w);
        cy += 34.0f + rowGap;
        hintAt(uiText(Str::Ipv4Note, ui.lang), cy, w, kTextFaint);
        cy += 42.0f;

        labelAt(Str::VoicePort, cy);
        cy += rowLabel;
        anchor(cy);
        ImGui::SetNextItemWidth(w);
        ImGui::InputInt("##vport", &ui.voice_port, 0, 0);
        ui.voice_port = std::max(1024, std::min(65535, ui.voice_port));
        cy += 34.0f + rowGap;

        labelAt(Str::DiscoveryPort, cy);
        cy += rowLabel;
        anchor(cy);
        ImGui::SetNextItemWidth(w);
        ImGui::InputInt("##dport", &ui.discovery_port, 0, 0);
        ui.discovery_port = std::max(1024, std::min(65535, ui.discovery_port));
        cy += 34.0f + rowGap + 4.0f;

        labelAt(Str::StunServers, cy);
        cy += rowLabel;
        anchor(cy);
        std::string stunBuf = ui.stun;
        if (uiInput("##stun", stunBuf, "stun.l.google.com:19302", w, 54.0f, true)) {
            std::snprintf(ui.stun, sizeof(ui.stun), "%s", stunBuf.c_str());
        }
        cy += 54.0f + rowGap;

        anchor(cy);
        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::TextUnformatted("Bootstrap servers (one host:port per line)");
        ImGui::PopStyleColor();
        cy += rowLabel;
        anchor(cy);
        std::string bootstrapBuf = ui.bootstrap_servers;
        if (uiInput("##bootstrap", bootstrapBuf, "bootstrap.example.net:43100", w, 54.0f, true)) {
            std::snprintf(ui.bootstrap_servers, sizeof(ui.bootstrap_servers), "%s", bootstrapBuf.c_str());
        }
        cy += 54.0f + rowGap;

        labelAt(Str::TurnServer, cy);
        cy += rowLabel;
        anchor(cy);
        std::string turnBuf = ui.turn;
        if (uiInput("##turn", turnBuf, "turn:host:3478", w)) std::snprintf(ui.turn, sizeof(ui.turn), "%s", turnBuf.c_str());
        cy += 34.0f + rowGap;

        labelAt(Str::SignalingUrl, cy);
        cy += rowLabel;
        anchor(cy);
        std::string sigBuf = ui.signaling;
        if (uiInput("##sig", sigBuf, "wss://signal.example.net", w)) {
            std::snprintf(ui.signaling, sizeof(ui.signaling), "%s", sigBuf.c_str());
        }
        cy += 34.0f + rowGap + 4.0f;

        labelAt(Str::Proxy, cy);
        cy += rowLabel;
        anchor(cy);
        const char* proxies[3] = {"None", "HTTP CONNECT", "SOCKS5"};
        combo("##proxy", &ui.proxy_type, proxies, 3, w);
        cy += 34.0f + rowGap;

        if (ui.proxy_type != 0) {
            labelAt(Str::ProxyHost, cy);
            cy += rowLabel;
            anchor(cy);
            std::string ph = ui.proxy_host;
            if (uiInput("##phost", ph, "127.0.0.1", w)) std::snprintf(ui.proxy_host, sizeof(ui.proxy_host), "%s", ph.c_str());
            cy += 34.0f + rowGap;
            labelAt(Str::ProxyPort, cy);
            cy += rowLabel;
            anchor(cy);
            ImGui::SetNextItemWidth(w);
            ImGui::InputInt("##pport", &ui.proxy_port, 0, 0);
        }
    } else if (ui.tab == 1) {
        Settings s = engine.settings();
        labelAt(Str::Microphone, cy);
        cy += rowLabel;
        anchor(cy);
        auto caps = engine.captureDevices();
        std::vector<std::string> names;
        std::vector<const char*> ptrs;
        for (const auto& d : caps) names.push_back(d.name);
        for (auto& n : names) ptrs.push_back(n.c_str());
        int capIndex = std::max(0, s.capture_device);
        if (!ptrs.empty()) {
            if (combo("##cap", &capIndex, ptrs.data(), static_cast<int>(ptrs.size()), w)) {
                s.capture_device = capIndex;
                engine.applySettings(s);
            }
        } else {
            hintAt("No capture device", cy + 8.0f, w, kTextFaint);
        }
        cy += 34.0f + rowGap;

        labelAt(Str::Speaker, cy);
        cy += rowLabel;
        anchor(cy);
        auto plays = engine.playbackDevices();
        std::vector<std::string> pnames;
        std::vector<const char*> pptrs;
        for (const auto& d : plays) pnames.push_back(d.name);
        for (auto& n : pnames) pptrs.push_back(n.c_str());
        int playIndex = std::max(0, s.playback_device);
        if (!pptrs.empty()) {
            if (combo("##play", &playIndex, pptrs.data(), static_cast<int>(pptrs.size()), w)) {
                s.playback_device = playIndex;
                engine.applySettings(s);
            }
        } else {
            hintAt("No playback device", cy + 8.0f, w, kTextFaint);
        }
        cy += 34.0f + rowGap + 4.0f;

        labelAt(Str::Microphone, cy);
        ImGui::SetCursorScreenPos(V(x + std::min(w - 40.0f, 96.0f), cy));
        text(dl, gFontRegular, 10.5f, V(x + std::min(w - 40.0f, 96.0f), cy), kTextFaint, "gain");
        cy += rowLabel;
        anchor(cy);
        float gain = s.mic_gain;
        ImGui::SetNextItemWidth(w);
        if (ImGui::SliderFloat("##gain", &gain, 0.0f, 2.0f, "%.2f")) {
            s.mic_gain = gain;
            engine.applySettings(s);
        }
        cy += 34.0f + rowGap;

        labelAt(Str::NoiseGate, cy);
        cy += rowLabel;
        anchor(cy);
        float gate = s.noise_gate;
        ImGui::SetNextItemWidth(w);
        if (ImGui::SliderFloat("##gate", &gate, 0.0f, 0.2f, "%.3f")) {
            s.noise_gate = gate;
            engine.applySettings(s);
        }
        cy += 34.0f + rowGap + 4.0f;

        anchor(cy);
        bool ptt = s.push_to_talk;
        if (ImGui::Checkbox(uiText(Str::PushToTalk, ui.lang).c_str(), &ptt)) {
            s.push_to_talk = ptt;
            engine.applySettings(s);
        }
        cy += 28.0f + rowGap;

        const float mic = engine.micLevel();
        anchor(cy + 4.0f);
        const ImVec2 bar = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(bar, V(bar.x + w, bar.y + 10.0f), kCard, 5.0f);
        dl->AddRectFilled(bar, V(bar.x + w * std::min(1.0f, mic * 3.0f), bar.y + 10.0f), kGreen, 5.0f);
        cy += 24.0f;
        hintAt(std::string(tr(Str::Microphone, ui.lang)) + " " + (engine.muted() ? tr(Str::Muted, ui.lang) : tr(Str::Unmuted, ui.lang)), cy, w, kTextFaint);
    } else {
        labelAt(Str::Accent, cy);
        cy += rowLabel + 8.0f;
        for (int i = 0; i < 4; ++i) {
            const ImVec2 c(x + 18.0f + i * 42.0f, cy + 12.0f);
            dl->AddCircleFilled(c, 13.0f, kAccents[i].c);
            if (ui.accent == i) dl->AddCircle(c, 17.0f, kText, 0, 2.0f);
            const char* id = i == 0 ? "##ac0" : i == 1 ? "##ac1" : i == 2 ? "##ac2" : "##ac3";
            if (hit(id, V(c.x - 15, c.y - 15), V(c.x + 15, c.y + 15))) ui.accent = i;
        }
        cy += 40.0f;

        labelAt(Str::Opacity, cy);
        cy += rowLabel;
        anchor(cy);
        ImGui::SetNextItemWidth(w);
        ImGui::SliderFloat("##opacity", &ui.opacity, 0.55f, 1.0f, "%.2f");
        cy += 34.0f + rowGap;

        labelAt(Str::UiScale, cy);
        cy += rowLabel;
        anchor(cy);
        ImGui::SetNextItemWidth(w);
        ImGui::SliderFloat("##scale", &ui.ui_scale, 0.85f, 1.30f, "%.2f");
        cy += 34.0f + rowGap + 4.0f;

        anchor(cy);
        bool rtl = ui.rtl;
        if (ImGui::Checkbox(uiText(Str::RtlLayout, ui.lang).c_str(), &rtl)) ui.rtl = rtl;
        cy += 28.0f + rowGap + 4.0f;

        labelAt(Str::Language, cy);
        cy += rowLabel;
        anchor(cy);
        int langIdx = ui.lang == Lang::Arabic ? 1 : 0;
        const char* langs[2] = {"English", "العربية"};
        if (combo("##langsel", &langIdx, langs, 2, w)) {
            ui.lang = langIdx == 1 ? Lang::Arabic : Lang::English;
            ui.rtl = ui.lang == Lang::Arabic;
        }
        cy += 34.0f + rowGap + 6.0f;
        hintAt(uiText(Str::BuiltWith, ui.lang), cy, w, kTextFaint);
        cy += 22.0f;
        hintAt(tr(Str::AppLanguage, ui.lang), cy, w, kTextFaint);
        cy += 22.0f;
        anchor(cy);
        bool learn = ui.smart_learning_enabled;
        if (ImGui::Checkbox("Enable local smart profile", &learn)) ui.smart_learning_enabled = learn;
        cy += 26.0f;
        hintAt("Trains a small local RNN on event categories only; no message content or peer identities are learned.", cy, w, kTextFaint);
        cy += 22.0f;
        const SmartProfile& profile = engine.store().smart_profile;
        hintAt("Local counts: " + std::to_string(profile.chat_sent) + " chats · " +
               std::to_string(profile.calls_started) + " calls · " +
               std::to_string(profile.rooms_hosted) + " rooms", cy, w, kTextFaint);
        cy += 24.0f;
        anchor(cy);
        if (ImGui::Button("Reset local model data", V(w, 26.0f))) {
            engine.store().resetSmartModel();
            ui.toast = "Local smart profile reset";
            ui.toast_until = ImGui::GetTime() + 3.0;
        }
    }

    dl->PopClipRect();

    // footer actions
    const float fy = b.y - 92.0f;
    if (uiButton("##apply", V(x, fy), w, 34, uiText(Str::ApplyRestart, ui.lang),
                 ButtonStyle{gAccent, kWhite, 0, 10.0f, 13.0f, true})) {
        Settings s = engine.settings();
        s.ip_family = ui.ip_family == 1 ? "ipv6" : (ui.ip_family == 2 ? "auto" : "ipv4");
        s.voice_port = static_cast<uint16_t>(std::max(1024, std::min(65535, ui.voice_port)));
        s.discovery_port = static_cast<uint16_t>(std::max(1024, std::min(65535, ui.discovery_port)));
        s.presence_port = s.discovery_port;
        s.stun_servers.clear();
        std::string buf(ui.stun);
        size_t start = 0;
        while (start <= buf.size()) {
            const size_t nl = buf.find('\n', start);
            std::string line = trim(buf.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
            if (!line.empty()) s.stun_servers.push_back(line);
            if (nl == std::string::npos) break;
            start = nl + 1;
        }
        if (!s.stun_servers.empty()) s.stun_server = s.stun_servers.front();
        s.bootstrap_servers.clear();
        std::string bootstrapBuf(ui.bootstrap_servers);
        start = 0;
        while (start <= bootstrapBuf.size()) {
            const size_t nl = bootstrapBuf.find('\n', start);
            std::string line = trim(bootstrapBuf.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
            if (!line.empty() && s.bootstrap_servers.size() < 32) s.bootstrap_servers.push_back(line);
            if (nl == std::string::npos) break;
            start = nl + 1;
        }
        s.turn_server = trim(std::string(ui.turn));
        s.signaling_url = trim(std::string(ui.signaling));
        s.proxy_type = ui.proxy_type == 1 ? "http" : (ui.proxy_type == 2 ? "socks5" : "none");
        s.proxy_host = ui.proxy_host;
        s.proxy_port = static_cast<uint16_t>(std::max(1, std::min(65535, ui.proxy_port)));
        s.smart_learning_enabled = ui.smart_learning_enabled;
        engine.applySettings(s);
        ui.toast = "Settings applied · services restarted";
        ui.toast_until = ImGui::GetTime() + 4.0;
    }
    if (uiButton("##diag2", V(x, fy + 40.0f), w, 30, uiText(Str::IceDiagnostics, ui.lang),
                 ButtonStyle{kCard, kTextDim, kStrokeSoft, 9.0f, 12.0f, false})) {
        ui.diagnostics = true;
    }
    if (uiButton("##about", V(x, fy + 76.0f), w, 26, uiText(Str::About, ui.lang) + "  ·  v0.2.0",
                 ButtonStyle{alpha(kWhite, 0), kTextFaint, 0, 8.0f, 10.5f, false})) {
        ui.about = true;
    }
}

void drawStatusBar(ImDrawList* dl, Layout& L, Engine& engine, AppUi& ui) {
    const float y = L.display.y - L.status;
    dl->AddRectFilled(V(0, y), V(L.display.x, L.display.y), IM_COL32(10, 14, 25, 255));
    dl->AddLine(V(0, y), V(L.display.x, y), kStrokeSoft, 1.0f);
    const EngineStats st = engine.stats();
    dot(dl, V(16, y + 15), iceColor(st.ice_state), 3.0f);
    std::string left = "ICE " + localizedIce(ui, st.ice_state) + "  ·  " + std::to_string(st.ice_candidates) + " " +
                       tr(Str::Candidates, ui.lang);
    text(dl, gFontRegular, 10.5f, V(26, y + 8.5f), kTextDim, left);
    std::string center = std::string(tr(Str::Rtt, ui.lang)) + " " +
                         (st.rtt_ms >= 0 ? std::to_string(st.rtt_ms) + " ms" : "—") + "  ·  " +
                         tr(Str::Loss, ui.lang) + " " + std::to_string(st.loss_permille / 10) + "." +
                         std::to_string(st.loss_permille % 10) + "%  ·  " + std::to_string(st.tx_packets) + " tx / " +
                         std::to_string(st.rx_packets) + " rx";
    text(dl, gFontRegular, 10.5f, V(L.display.x * 0.5f - textW(gFontRegular, 10.5f, center) * 0.5f, y + 8.5f),
         kTextFaint, center);
#if defined(_WIN32)
    const char* platform = "Windows x64";
#elif defined(__APPLE__)
    const char* platform = "macOS arm64";
#else
    const char* platform = "Linux x86_64";
#endif
    const std::string right = std::string(platform) + "  ·  " + tr(Str::BuiltWith, ui.lang);
    ellipsized(dl, gFontRegular, 10.5f, V(L.display.x - 18.0f - textW(gFontRegular, 10.5f, right), y + 8.5f),
               kTextFaint, right, 520.0f);
}

void drawModals(Engine& engine, AppUi& ui) {
    if (ui.diagnostics) {
        ImGui::OpenPopup("##diag");
        ui.diagnostics = false;
        ui.toast = "diag-open";
    }
    ImGui::PushStyleColor(ImGuiCol_PopupBg, kPanelAlt);
    ImGui::PushStyleColor(ImGuiCol_Border, kStroke);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
    ImGui::SetNextWindowSize(V(640, 460), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("##diag", nullptr, ImGuiWindowFlags_NoTitleBar)) {
        const IceStatus ice = engine.iceStatus();
        ImGui::PushStyleColor(ImGuiCol_Text, kText);
        ImGui::TextUnformatted(uiText(Str::IceDiagnostics, ui.lang).c_str());
        ImGui::PopStyleColor();
        ImGui::Separator();
        ImGui::TextWrapped("%s: %s", tr(Str::Status, ui.lang), ice.stateName());
        ImGui::TextWrapped("%s", uiText(ice.detail, ui.lang).c_str());
        ImGui::Spacing();
        ImGui::Text("%s: %s", tr(Str::LocalIp, ui.lang), ice.local_ip.c_str());
        ImGui::Text("%s: %s", tr(Str::PublicIp, ui.lang), ice.public_ip.empty() ? "—" : ice.public_ip.c_str());
        ImGui::Text("%s: %s", tr(Str::NatType, ui.lang), ice.nat_type.c_str());
        ImGui::Text("%s: %d", tr(Str::Candidates, ui.lang), ice.candidate_count);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextWrapped("%s", tr(Str::Ipv4Note, ui.lang));
        ImGui::Spacing();
        if (ImGui::Button(tr(Str::Retry, ui.lang), V(120, 32))) {
            engine.retryIce();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr(Str::Close, ui.lang), V(120, 32))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    if (ui.about) {
        ImGui::OpenPopup("##about");
        ui.about = false;
    }
    ImGui::SetNextWindowSize(V(460, 240), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("##about", nullptr, ImGuiWindowFlags_NoTitleBar)) {
        ImGui::TextUnformatted("VoiceConnect P2P  v0.2.0");
        ImGui::Separator();
        ImGui::TextWrapped("Peer-to-peer voice, chat and presence with ICE/STUN NAT discovery, IPv4-first "
                           "addressing and IPv6 fallback.");
        ImGui::Spacing();
        ImGui::TextWrapped("%s", uiText(Str::BuiltWith, ui.lang).c_str());
        ImGui::Spacing();
        if (ImGui::Button(tr(Str::Close, ui.lang), V(120, 30))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

}  // namespace

void AppUi::loadFrom(const Settings& s) {
    ip_family = s.ip_family == "ipv6" ? 1 : (s.ip_family == "auto" ? 2 : 0);
    voice_port = s.voice_port;
    discovery_port = s.discovery_port;
    std::string stun;
    for (size_t i = 0; i < s.stun_servers.size(); ++i) {
        if (i) stun += "\n";
        stun += s.stun_servers[i];
    }
    std::snprintf(this->stun, sizeof(this->stun), "%s", stun.c_str());
    std::string bootstrap;
    for (size_t i = 0; i < s.bootstrap_servers.size(); ++i) {
        if (i) bootstrap += "\n";
        bootstrap += s.bootstrap_servers[i];
    }
    std::snprintf(this->bootstrap_servers, sizeof(this->bootstrap_servers), "%s", bootstrap.c_str());
    std::snprintf(turn, sizeof(turn), "%s", s.turn_server.c_str());
    std::snprintf(signaling, sizeof(signaling), "%s", s.signaling_url.c_str());
    std::snprintf(proxy_host, sizeof(proxy_host), "%s", s.proxy_host.c_str());
    proxy_port = s.proxy_port;
    proxy_type = s.proxy_type == "http" ? 1 : (s.proxy_type == "socks5" ? 2 : 0);
    smart_learning_enabled = s.smart_learning_enabled;
    accent = s.accent;
    opacity = 1.0f;
    ui_scale = s.ui_scale > 0.1f ? s.ui_scale : 1.0f;
}

void uiLoadDemo(AppUi& ui) {
    ui.demo = true;
    ui.room_name = "Global Room";
    ui.peers = {
        {"Layla Haddad", "demo-layla", "voice · 24 ms", true, false, 0x4F8DFD},
        {"Omar Nassar", "demo-omar", "voice · 38 ms", true, true, 0x22D3EE},
        {"Sara M.", "demo-sara", "idle · 51 ms", true, false, 0xA78BFA},
        {"Yousef K.", "demo-yousef", "voice · 62 ms", true, false, 0x34D399},
        {"Nadia R.", "demo-nadia", "away", false, false, 0xF5B041},
        {"Karim B.", "demo-karim", "voice · 88 ms", true, false, 0x60A5FA},
    };
    ui.messages = {
        {"Layla Haddad", "This is awesome! The room connected straight away.", "09:41", false, false},
        {"You", "VoiceConnect app is live on Linux, macOS and Windows.", "09:42", true, false},
        {"Omar Nassar", "Quality is clean — 16 kHz mono, jitter buffer at 40 ms.", "09:42", false, false},
        {"", "Omar Nassar joined the room", "09:43", false, true},
        {"Sara M.", "Adding the Arabic interface now, the shaping looks right.", "09:44", false, false},
    };
}

void uiSyncFromEngine(AppUi& ui, Engine& engine) {
    if (ui.demo) return;
    ui.peers.clear();
    for (const auto& p : engine.peers()) {
        UiPeer up;
        up.name = p.nickname.empty() ? p.guid.substr(0, 8) : p.nickname;
        up.guid = p.guid;
        up.online = p.online;
        up.speaking = p.in_call;
        up.detail = p.online ? ("voice · " + (p.rtt_ms >= 0 ? std::to_string(p.rtt_ms) + " ms" : std::string("—")))
                             : "offline";
        up.tint = 0x4F8DFD;
        ui.peers.push_back(up);
    }
    ui.messages.clear();
    const std::string thread = engine.myLobbyId() ? "#" + std::to_string(engine.myLobbyId()) : "global";
    for (const auto& m : engine.threadMessages(thread)) {
        UiMessage um;
        um.author = m.outgoing ? "You" : (m.from_nick.empty() ? m.from_guid.substr(0, 8) : m.from_nick);
        um.body = m.text;
        um.mine = m.outgoing;
        um.system = m.system;
        um.time = formatTime(m.ts).substr(11);
        ui.messages.push_back(um);
    }
    if (engine.myLobbyId() != 0) {
        const std::string name = engine.myLobbyName();
        if (!name.empty()) ui.room_name = name;
    }
}

void uiDraw(Engine& engine, AppUi& ui) {
    ImGuiIO& io = ImGui::GetIO();
    Layout L;
    L.display = io.DisplaySize;
    L.settings_open = ui.show_settings;

    gAccent = accentFor(ui.accent);
    gAccentSoft = kAccents[std::max(0, std::min(3, ui.accent))].soft;

    ImGui::SetNextWindowPos(V(0, 0));
    ImGui::SetNextWindowSize(L.display);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const int a = static_cast<int>(255 * ui.opacity);
    dl->AddRectFilledMultiColor(V(0, 0), L.display, IM_COL32(10, 14, 26, a), IM_COL32(13, 19, 34, a),
                                IM_COL32(8, 11, 20, a), IM_COL32(9, 13, 23, a));

    drawTopBar(dl, L, engine, ui);

    const float contentTop = L.top + L.gap;
    const float contentBottom = L.display.y - L.status - L.gap;
    const float contentH = contentBottom - contentTop;
    const float sideW = L.side;
    const float setW = ui.show_settings ? L.settings : 0.0f;

    ImVec2 sideA, sideB, chatA, chatB, setA, setB;
    if (!ui.rtl) {
        sideA = V(L.gap, contentTop);
        sideB = V(L.gap + sideW, contentBottom);
        chatA = V(sideB.x + L.gap, contentTop);
        chatB = V(L.display.x - L.gap - (setW > 0 ? setW + L.gap : 0.0f), contentBottom);
        setA = V(L.display.x - L.gap - setW, contentTop);
        setB = V(L.display.x - L.gap, contentBottom);
    } else {
        sideA = V(L.display.x - L.gap - sideW, contentTop);
        sideB = V(L.display.x - L.gap, contentBottom);
        chatA = V(L.gap + (setW > 0 ? setW + L.gap : 0.0f), contentTop);
        chatB = V(sideA.x - L.gap, contentBottom);
        setA = V(L.gap, contentTop);
        setB = V(L.gap + setW, contentBottom);
    }
    (void)contentH;

    drawSidebar(dl, L, engine, ui, sideA, sideB);
    if (ui.show_globe) drawGlobeMap(dl, engine, ui, chatA, chatB);
    else drawChat(dl, L, engine, ui, chatA, chatB);
    if (ui.show_settings) drawSettings(dl, L, engine, ui, setA, setB);
    drawStatusBar(dl, L, engine, ui);

    if (!ui.toast.empty() && ImGui::GetTime() < ui.toast_until) {
        const float w = textW(gFontRegular, 12.0f, ui.toast) + 34.0f;
        const ImVec2 a2(L.display.x * 0.5f - w * 0.5f, L.display.y - 76.0f);
        dl->AddRectFilled(a2, V(a2.x + w, a2.y + 34.0f), IM_COL32(26, 36, 58, 245), 10.0f);
        dl->AddRect(a2, V(a2.x + w, a2.y + 34.0f), alpha(gAccent, 110), 10.0f, 0, 1.0f);
        text(dl, gFontRegular, 12.0f, V(a2.x + 17.0f, a2.y + 10.0f), kText, ui.toast);
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);

    drawModals(engine, ui);
}

}  // namespace vc
