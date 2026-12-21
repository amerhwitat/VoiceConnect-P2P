// VoiceConnect P2P - desktop entry point (GLFW + OpenGL3 + ImGui).
//
// Modes:
//   voiceconnect                     interactive window
//   voiceconnect --screenshot out.png --demo --lang ar --frames 4
//                                    offscreen render for CI/showcase capture
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#endif
#include <GLFW/glfw3.h>

#include "engine.h"
#include "stb_image_write.h"
#include "text.h"
#include "ui.h"
#include "util.h"

// Minimal GL entry points for framebuffer capture. Declared here to avoid
// pulling a second GL loader next to the one used by the ImGui backend.
extern "C" {
typedef int GLint_;
typedef int GLsizei_;
typedef unsigned int GLenum_;
typedef unsigned char GLubyte_;
void glReadPixels(GLint_, GLint_, GLsizei_, GLsizei_, GLenum_, GLenum_, void*);
void glReadBuffer(GLenum_);
void glPixelStorei(GLenum_, GLint_);
void glViewport(GLint_, GLint_, GLsizei_, GLsizei_);
void glClearColor(float, float, float, float);
void glClear(unsigned int);
}
namespace {
constexpr unsigned kGlRgba = 0x1908;
constexpr unsigned kGlUnsignedByte = 0x1401;
constexpr unsigned kGlBack = 0x0405;
constexpr unsigned kGlPackAlignment = 0x0D05;
constexpr unsigned kGlColorBufferBit = 0x00004000;

struct Options {
    std::string screenshot;
    std::string lang = "en";
    std::string data_dir;
    std::string theme = "dark";
    int width = 1440;
    int height = 900;
    int frames = 3;
    bool demo = false;
    bool hidden = false;
    bool no_engine = false;
    bool help = false;
};

Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s needs a value\n", name);
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--screenshot") {
            o.screenshot = next("--screenshot");
            o.hidden = true;
        } else if (a == "--lang") {
            o.lang = next("--lang");
        } else if (a == "--data-dir") {
            o.data_dir = next("--data-dir");
        } else if (a == "--width") {
            o.width = std::atoi(next("--width").c_str());
        } else if (a == "--height") {
            o.height = std::atoi(next("--height").c_str());
        } else if (a == "--frames") {
            o.frames = std::max(1, std::atoi(next("--frames").c_str()));
        } else if (a == "--theme") {
            o.theme = next("--theme");
        } else if (a == "--demo") {
            o.demo = true;
        } else if (a == "--hidden") {
            o.hidden = true;
        } else if (a == "--no-engine") {
            o.no_engine = true;
        } else if (a == "--help" || a == "-h") {
            o.help = true;
        } else {
            std::fprintf(stderr, "unknown option: %s\n", a.c_str());
            o.help = true;
        }
    }
    return o;
}

void printHelp() {
    std::printf(
        "VoiceConnect P2P %s\n"
        "  --screenshot <file>   render frames and write a PNG, then exit\n"
        "  --demo                load showcase data (no network peers needed)\n"
        "  --lang <en|ar>        interface language\n"
        "  --width/--height      window size (default 1440x900)\n"
        "  --frames <n>          frames rendered before capture (default 3)\n"
        "  --theme <dark|light>  colour theme\n"
        "  --data-dir <dir>      override the profile directory\n"
        "  --no-engine           UI only (no sockets, no audio)\n",
        "0.2.0");
}

void applyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0.0f;
    s.ChildRounding = 12.0f;
    s.FrameRounding = 9.0f;
    s.PopupRounding = 12.0f;
    s.GrabRounding = 8.0f;
    s.ScrollbarRounding = 10.0f;
    s.WindowBorderSize = 0.0f;
    s.FrameBorderSize = 0.0f;
    s.PopupBorderSize = 1.0f;
    s.WindowPadding = ImVec2(14, 12);
    s.FramePadding = ImVec2(10, 7);
    s.ItemSpacing = ImVec2(8, 8);
    s.ScrollbarSize = 10.0f;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = ImVec4(0.91f, 0.94f, 0.98f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.40f, 0.46f, 0.56f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.075f, 0.13f, 1.00f);
    c[ImGuiCol_ChildBg] = ImVec4(0.055f, 0.075f, 0.13f, 0.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.071f, 0.098f, 0.165f, 0.99f);
    c[ImGuiCol_Border] = ImVec4(0.14f, 0.19f, 0.28f, 1.00f);
    c[ImGuiCol_FrameBg] = ImVec4(0.086f, 0.118f, 0.19f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.12f, 0.16f, 0.25f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.14f, 0.19f, 0.30f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.055f, 0.075f, 0.13f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.055f, 0.075f, 0.13f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.31f, 0.55f, 0.99f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.31f, 0.55f, 0.99f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.42f, 0.65f, 1.00f, 1.00f);
    c[ImGuiCol_Button] = ImVec4(0.086f, 0.118f, 0.19f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.13f, 0.18f, 0.28f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.17f, 0.23f, 0.36f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.31f, 0.55f, 0.99f, 0.18f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.31f, 0.55f, 0.99f, 0.28f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.31f, 0.55f, 0.99f, 0.36f);
    c[ImGuiCol_Separator] = ImVec4(0.14f, 0.19f, 0.28f, 1.00f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.05f, 0.07f, 0.12f, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.18f, 0.24f, 0.36f, 1.00f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.24f, 0.31f, 0.45f, 1.00f);
    c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.31f, 0.40f, 0.56f, 1.00f);
}

void loadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    const std::string latin = vc::assetPath("DejaVuSans.ttf");
    const std::string latinBold = vc::assetPath("DejaVuSans-Bold.ttf");
    const std::string arabic = vc::assetPath("fonts/Amiri-Regular.ttf");
    const std::string arabicBold = vc::assetPath("fonts/Amiri-Bold.ttf");

    ImFontConfig base;
    base.OversampleH = 2;
    base.OversampleV = 2;
    base.PixelSnapH = false;
    vc::gFontRegular = io.Fonts->AddFontFromFileTTF(latin.c_str(), 17.0f, &base);
    if (!vc::gFontRegular) vc::gFontRegular = io.Fonts->AddFontDefault();

    static const ImWchar arabicRanges[] = {
        0x0600, 0x06FF, 0x0750, 0x077F, 0x08A0, 0x08FF, 0xFB50, 0xFDFF,
        0xFE70, 0xFEFF, 0x200C, 0x200F, 0x0000,
    };
    if (vc::fileExists(arabic)) {
        ImFontConfig merge;
        merge.MergeMode = true;
        merge.OversampleH = 2;
        merge.PixelSnapH = false;
        merge.GlyphOffset = ImVec2(0.0f, 1.0f);
        io.Fonts->AddFontFromFileTTF(arabic.c_str(), 19.0f, &merge, arabicRanges);
    }

    ImFontConfig boldCfg = base;
    vc::gFontBold = io.Fonts->AddFontFromFileTTF(latinBold.c_str(), 17.0f, &boldCfg);
    if (!vc::gFontBold) vc::gFontBold = vc::gFontRegular;
    if (vc::fileExists(arabicBold)) {
        ImFontConfig mergeBold;
        mergeBold.MergeMode = true;
        mergeBold.OversampleH = 2;
        mergeBold.GlyphOffset = ImVec2(0.0f, 1.0f);
        io.Fonts->AddFontFromFileTTF(arabicBold.c_str(), 19.0f, &mergeBold, arabicRanges);
    }
}

bool capturePng(const std::string& path, int width, int height) {
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    glPixelStorei(kGlPackAlignment, 1);
    glReadBuffer(kGlBack);
    glReadPixels(0, 0, width, height, kGlRgba, kGlUnsignedByte, pixels.data());
    std::vector<unsigned char> flipped(pixels.size());
    const size_t stride = static_cast<size_t>(width) * 4;
    for (int y = 0; y < height; ++y) {
        std::memcpy(&flipped[static_cast<size_t>(y) * stride],
                    &pixels[static_cast<size_t>(height - 1 - y) * stride], stride);
    }
    stbi_flip_vertically_on_write(0);
    const int ok = stbi_write_png(path.c_str(), width, height, 4, flipped.data(), static_cast<int>(stride));
    return ok != 0;
}

}  // namespace

int main(int argc, char** argv) {
    const Options opt = parseArgs(argc, argv);
    if (opt.help) {
        printHelp();
        return 0;
    }
    if (!opt.data_dir.empty()) vc::setDataDir(opt.data_dir);

    glfwSetErrorCallback([](int code, const char* desc) { std::fprintf(stderr, "glfw: %d %s\n", code, desc); });
    if (!glfwInit()) {
        std::fprintf(stderr, "cannot initialise GLFW (is a display available?)\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_VISIBLE, opt.hidden ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow* window = glfwCreateWindow(opt.width, opt.height, "VoiceConnect P2P", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        std::fprintf(stderr, "cannot create window\n");
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    applyTheme();
    loadFonts();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    vc::AppUi ui;
    ui.loadFrom(vc::Settings{});
    ui.lang = vc::langFromCode(opt.lang);
    ui.rtl = ui.lang == vc::Lang::Arabic;
    if (opt.demo) vc::uiLoadDemo(ui);

    vc::Engine engine;
    std::string err;
    if (opt.no_engine) {
        // UI preview only.
    } else if (!engine.init(&err)) {
        std::fprintf(stderr, "engine init failed: %s\n", err.c_str());
    } else {
        engine.startServices();
        ui.loadFrom(engine.settings());
        if (opt.demo) {
            ui.demo = true;
        } else {
            vc::uiSyncFromEngine(ui, engine);
        }
    }

    bool running = true;
    double last_sync = 0.0;
    int rendered = 0;
    bool captured = false;
    double dragStartX = 0.0, dragStartY = 0.0;
    int winX = 0, winY = 0;
    bool dragging = false;
    bool windowMaximized = false;

    while (running && !glfwWindowShouldClose(window)) {
        glfwPollEvents();

        windowMaximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE;
        ui.window_maximized = windowMaximized;

        // Custom titlebar dragging (the window is undecorated).
        if (!opt.hidden && !windowMaximized && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) {
            double mx = 0, my = 0;
            glfwGetCursorPos(window, &mx, &my);
            if (!dragging && my < 56.0 && mx < io.DisplaySize.x - 220.0f) {
                dragging = true;
                dragStartX = mx;
                dragStartY = my;
                glfwGetWindowPos(window, &winX, &winY);
            } else if (dragging) {
                glfwSetWindowPos(window, winX + static_cast<int>(mx - dragStartX), winY + static_cast<int>(my - dragStartY));
            }
        } else {
            dragging = false;
        }

        if (!opt.no_engine && engine.servicesRunning() && glfwGetTime() - last_sync > 0.5) {
            last_sync = glfwGetTime();
            if (!opt.demo) vc::uiSyncFromEngine(ui, engine);
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGui::GetStyle().FontScaleMain = ui.ui_scale;
        vc::uiDraw(engine, ui);
        ImGui::Render();

        int fbw = 0, fbh = 0;
        glfwGetFramebufferSize(window, &fbw, &fbh);
        glViewport(0, 0, fbw, fbh);
        glClearColor(0.031f, 0.043f, 0.078f, 1.0f);
        glClear(kGlColorBufferBit);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (ui.request_minimize) {
            ui.request_minimize = false;
            glfwIconifyWindow(window);
        }
        if (ui.request_toggle_maximize) {
            ui.request_toggle_maximize = false;
            if (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE) glfwRestoreWindow(window);
            else glfwMaximizeWindow(window);
        }
        if (ui.request_close) {
            ui.request_close = false;
            running = false;
        }

        ++rendered;
        if (!opt.screenshot.empty() && rendered >= opt.frames && !captured) {
            const auto slash = opt.screenshot.find_last_of("/\\");
            if (slash != std::string::npos) vc::ensureDir(opt.screenshot.substr(0, slash));
            captured = capturePng(opt.screenshot, fbw, fbh);
            std::printf("%s %s (%dx%d, %d frames)\n", captured ? "wrote" : "failed to write",
                        opt.screenshot.c_str(), fbw, fbh, rendered);
            running = false;
        }
        glfwSwapBuffers(window);
        if (!opt.screenshot.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }

    if (!opt.no_engine) engine.stopServices();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return captured || opt.screenshot.empty() ? 0 : 1;
}
