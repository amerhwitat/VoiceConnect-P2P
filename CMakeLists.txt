cmake_minimum_required(VERSION 3.20)
project(VoiceConnectP2P VERSION 0.2.0 LANGUAGES CXX)

option(VOICECONNECT_BUILD_TESTS "Build VoiceConnect core integration tests" ON)
option(VOICECONNECT_BUILD_APP "Build the native desktop GUI" ON)
option(VOICECONNECT_FETCH_GLFW "Fetch GLFW when no package is installed" ON)

find_package(Threads REQUIRED)

add_library(voiceconnect_core
    src/core/audio.cpp src/core/engine.cpp src/core/json.cpp
    src/core/net.cpp src/core/protocol.cpp src/core/store.cpp src/core/util.cpp)
target_include_directories(voiceconnect_core PUBLIC src/core PRIVATE third_party)
target_compile_features(voiceconnect_core PUBLIC cxx_std_17)
set_target_properties(voiceconnect_core PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(voiceconnect_core PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(voiceconnect_core PUBLIC ws2_32 iphlpapi ole32)
elseif(APPLE)
    target_link_libraries(voiceconnect_core PUBLIC "-framework CoreFoundation" "-framework AudioToolbox" "-framework CoreAudio")
else()
    target_link_libraries(voiceconnect_core PUBLIC ${CMAKE_DL_LIBS} m)
endif()
if(MSVC)
    target_compile_options(voiceconnect_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(voiceconnect_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(VOICECONNECT_BUILD_TESTS)
    enable_testing()
    add_executable(voiceconnect_core_test tests/core_test.cpp)
    target_link_libraries(voiceconnect_core_test PRIVATE voiceconnect_core)
    add_test(NAME voiceconnect_core COMMAND voiceconnect_core_test)
endif()

if(VOICECONNECT_BUILD_APP)
    find_package(OpenGL REQUIRED)
    find_package(glfw3 3.3 QUIET)
    if(NOT TARGET glfw)
        if(NOT VOICECONNECT_FETCH_GLFW)
            message(FATAL_ERROR "GLFW 3.3+ is required for the desktop GUI.")
        endif()
        include(FetchContent)
        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(glfw)
    endif()
    add_executable(voiceconnect-desktop
        app/main.cpp
        third_party/imgui/imgui.cpp
        third_party/imgui/imgui_draw.cpp
        third_party/imgui/imgui_tables.cpp
        third_party/imgui/imgui_widgets.cpp
        third_party/imgui/backends/imgui_impl_glfw.cpp
        third_party/imgui/backends/imgui_impl_opengl3.cpp)
    target_include_directories(voiceconnect-desktop PRIVATE third_party/imgui third_party)
    target_link_libraries(voiceconnect-desktop PRIVATE voiceconnect_core glfw OpenGL::GL)
    target_compile_features(voiceconnect-desktop PRIVATE cxx_std_17)
    if(WIN32)
        target_link_libraries(voiceconnect-desktop PRIVATE opengl32)
    endif()
    set_target_properties(voiceconnect-desktop PROPERTIES OUTPUT_NAME "VoiceConnect-P2P")
    install(TARGETS voiceconnect-desktop RUNTIME DESTINATION bin BUNDLE DESTINATION .)

    if(WIN32)
        add_executable(voiceconnect-desktop-dx11
            app/main.cpp
            third_party/imgui/imgui.cpp
            third_party/imgui/imgui_draw.cpp
            third_party/imgui/imgui_tables.cpp
            third_party/imgui/imgui_widgets.cpp
            third_party/imgui/backends/imgui_impl_glfw.cpp
            third_party/imgui/backends/imgui_impl_dx11.cpp)
        target_include_directories(voiceconnect-desktop-dx11 PRIVATE third_party/imgui third_party)
        target_compile_definitions(voiceconnect-desktop-dx11 PRIVATE VOICECONNECT_USE_DX11)
        target_link_libraries(voiceconnect-desktop-dx11 PRIVATE voiceconnect_core glfw d3d11 dxgi d3dcompiler)
        target_compile_features(voiceconnect-desktop-dx11 PRIVATE cxx_std_17)
        set_target_properties(voiceconnect-desktop-dx11 PROPERTIES OUTPUT_NAME "VoiceConnect-P2P-D3D11")
        install(TARGETS voiceconnect-desktop-dx11 RUNTIME DESTINATION bin)
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/LICENSE")
        install(FILES LICENSE DESTINATION share/licenses/VoiceConnect-P2P)
    endif()
    set(CPACK_PACKAGE_NAME "VoiceConnect-P2P")
    set(CPACK_PACKAGE_VENDOR "VoiceConnect Project")
    set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Cross-platform peer-to-peer voice and messaging client")
    set(CPACK_PACKAGE_CONTACT "VoiceConnect Project")
    if(WIN32)
        set(CPACK_GENERATOR "WIX;NSIS;ZIP")
        set(CPACK_WIX_UPGRADE_GUID "9E28F9B4-8C36-4D6D-9D73-2A9A6C80B714")
        set(CPACK_WIX_PRODUCT_NAME "VoiceConnect P2P")
        set(CPACK_NSIS_DISPLAY_NAME "VoiceConnect P2P")
        set(CPACK_NSIS_PACKAGE_NAME "VoiceConnect P2P")
    elseif(APPLE)
        set(CPACK_GENERATOR "DragNDrop;TGZ")
    else()
        set(CPACK_GENERATOR "DEB;TGZ")
        set(CPACK_DEBIAN_PACKAGE_MAINTAINER "VoiceConnect Project")
        set(CPACK_DEBIAN_PACKAGE_SECTION "net")
    endif()
    include(CPack)
endif()
