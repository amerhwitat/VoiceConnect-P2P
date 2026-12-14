cmake_minimum_required(VERSION 3.20)
project(VoiceConnectP2P VERSION 0.2.0 LANGUAGES C CXX)

# miniaudio uses Objective-C framework declarations on Apple mobile targets.
# Compile the translation unit that includes it as Objective-C++ for iOS.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
endif()

option(VOICECONNECT_BUILD_TESTS "Build VoiceConnect core integration tests" ON)
option(VOICECONNECT_BUILD_IOS_APP "Build the native UIKit iOS application" OFF)
option(VOICECONNECT_BUILD_APP "Build the desktop GUI" ON)

find_package(Threads REQUIRED)

# Portable ICE + TURN client. libjuice is pinned for reproducible builds;
# coturn remains the separately operated production relay service.
option(VOICECONNECT_USE_LIBJUICE "Build the libjuice ICE/STUN/TURN transport" ON)
# When libdatachannel is enabled it builds its own pinned libjuice submodule.
# Reuse that target for the existing ICE adapter instead of adding a second
# copy of libjuice with duplicate CMake target names.
if(VOICECONNECT_USE_LIBJUICE AND NOT VOICECONNECT_USE_LIBDATACHANNEL)
    include(FetchContent)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static dependencies" FORCE)
    set(NO_TESTS ON CACHE BOOL "Do not build dependency-owned test binaries" FORCE)
    set(NO_SERVER ON CACHE BOOL "Do not embed an unmanaged TURN server in clients" FORCE)
    FetchContent_Declare(libjuice
        GIT_REPOSITORY https://github.com/paullouisageneau/libjuice.git
        GIT_TAG v1.7.6
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(libjuice)
endif()

# Optional full WebRTC peer-connection/media stack. The current application
# call lifecycle still uses the legacy VCHM UDP voice path; enabling this
# dependency builds the reviewed native foundation but does not silently
# switch live calls until signaling and media lifecycle acceptance is complete.
option(VOICECONNECT_USE_LIBDATACHANNEL "Build libdatachannel DTLS-SRTP media transport foundation" OFF)
if(VOICECONNECT_USE_LIBDATACHANNEL)
    if(CMAKE_VERSION VERSION_LESS 3.21)
        message(FATAL_ERROR "VOICECONNECT_USE_LIBDATACHANNEL requires CMake 3.21 or newer for media dependencies")
    endif()
    include(FetchContent)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static dependencies" FORCE)
    set(NO_EXAMPLES ON CACHE BOOL "Disable libdatachannel examples" FORCE)
    set(NO_TESTS ON CACHE BOOL "Disable dependency-owned test binaries" FORCE)
    set(NO_WEBSOCKET ON CACHE BOOL "Use the existing authenticated rendezvous client" FORCE)
    set(NO_MEDIA OFF CACHE BOOL "Enable DTLS-SRTP media transport" FORCE)
    set(USE_NICE OFF CACHE BOOL "Use the libjuice ICE backend" FORCE)
    set(WARNINGS_AS_ERRORS OFF CACHE BOOL "Do not promote dependency warnings" FORCE)
    FetchContent_Declare(libdatachannel
        GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
        GIT_TAG v0.24.6
        GIT_SHALLOW TRUE
        GIT_SUBMODULES_RECURSE TRUE)
    FetchContent_MakeAvailable(libdatachannel)
endif()

add_library(voiceconnect_core
    src/core/audio.cpp
    src/core/engine.cpp
    src/core/discovery.cpp
    src/core/ice.cpp
    src/core/peer_topology.cpp
    src/core/ice_checklist.cpp
    src/core/crypto.cpp
    src/core/secure_channel.cpp
    third_party/monocypher/monocypher.c
    third_party/monocypher/monocypher-ed25519.c
    src/core/json.cpp
    src/core/net.cpp
    src/core/protocol.cpp
    src/core/room_policy.cpp
    src/core/store.cpp
    src/core/util.cpp
    src/wallet/transaction_review.cpp
)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set_source_files_properties(src/core/audio.cpp PROPERTIES LANGUAGE OBJCXX)
endif()

target_include_directories(voiceconnect_core PUBLIC src/core PRIVATE third_party third_party/monocypher)
target_compile_features(voiceconnect_core PUBLIC cxx_std_17)
set_target_properties(voiceconnect_core PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(voiceconnect_core PUBLIC Threads::Threads)
if(VOICECONNECT_USE_LIBJUICE)
    target_sources(voiceconnect_core PRIVATE src/core/ice_transport.cpp)
    target_link_libraries(voiceconnect_core PUBLIC LibJuice::LibJuiceStatic)
    target_compile_definitions(voiceconnect_core PUBLIC VOICECONNECT_HAS_LIBJUICE=1)
endif()
if(VOICECONNECT_USE_LIBDATACHANNEL)
    target_link_libraries(voiceconnect_core PUBLIC LibDataChannel::LibDataChannelStatic)
    target_compile_definitions(voiceconnect_core PUBLIC VOICECONNECT_HAS_LIBDATACHANNEL=1)
endif()
set_target_properties(voiceconnect_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(ANDROID)
    target_link_libraries(voiceconnect_core PUBLIC android log OpenSLES aaudio ${CMAKE_DL_LIBS} m)
elseif(WIN32)
    target_link_libraries(voiceconnect_core PUBLIC ws2_32 iphlpapi ole32 bcrypt)
elseif(APPLE)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_link_libraries(voiceconnect_core PUBLIC
            "-framework CoreFoundation" "-framework AudioToolbox"
            "-framework AVFoundation")
    else()
        target_link_libraries(voiceconnect_core PUBLIC
            "-framework CoreFoundation" "-framework AudioToolbox" "-framework CoreAudio")
    endif()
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
    add_executable(voiceconnect_secure_channel_test tests/secure_channel_test.cpp)
    target_link_libraries(voiceconnect_secure_channel_test PRIVATE voiceconnect_core)
    add_test(NAME voiceconnect_secure_channel COMMAND voiceconnect_secure_channel_test)
    add_executable(voiceconnect_wallet_review_test tests/wallet_review_test.cpp src/wallet/transaction_review.cpp)
    target_include_directories(voiceconnect_wallet_review_test PRIVATE src/wallet)
    target_compile_features(voiceconnect_wallet_review_test PRIVATE cxx_std_17)
    add_test(NAME voiceconnect_wallet_review COMMAND voiceconnect_wallet_review_test)
    add_executable(voiceconnect_smart_rnn_test tests/smart_rnn_test.cpp)
    target_include_directories(voiceconnect_smart_rnn_test PRIVATE src/core)
    target_compile_features(voiceconnect_smart_rnn_test PRIVATE cxx_std_17)
    add_test(NAME voiceconnect_smart_rnn COMMAND voiceconnect_smart_rnn_test)
    add_executable(voiceconnect_peer_topology_test tests/peer_topology_test.cpp src/core/peer_topology.cpp)
    target_include_directories(voiceconnect_peer_topology_test PRIVATE src/core)
    target_compile_features(voiceconnect_peer_topology_test PRIVATE cxx_std_17)
    add_test(NAME voiceconnect_peer_topology COMMAND voiceconnect_peer_topology_test)
endif()

if(VOICECONNECT_BUILD_APP)
    find_package(OpenGL REQUIRED)
    find_package(glfw3 3.3 QUIET)
    if(NOT glfw3_FOUND)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(GLFW QUIET IMPORTED_TARGET glfw3)
        endif()
    endif()
    if(NOT TARGET glfw AND NOT TARGET PkgConfig::GLFW)
        # Windows and macOS runners ship without GLFW; vendor it at configure time.
        include(FetchContent)
        set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(glfw
            GIT_REPOSITORY https://github.com/glfw/glfw.git
            GIT_TAG 3.4
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(glfw)
    endif()

    add_executable(voiceconnect
        app/main.cpp
        app/text.cpp
        app/ui.cpp
        third_party/imgui/imgui.cpp
        third_party/imgui/imgui_draw.cpp
        third_party/imgui/imgui_tables.cpp
        third_party/imgui/imgui_widgets.cpp
        third_party/imgui/backends/imgui_impl_glfw.cpp
        third_party/imgui/backends/imgui_impl_opengl3.cpp
    )
    target_include_directories(voiceconnect PRIVATE app third_party third_party/imgui third_party/imgui/backends)
    target_link_libraries(voiceconnect PRIVATE voiceconnect_core OpenGL::GL)
    if(TARGET glfw)
        target_link_libraries(voiceconnect PRIVATE glfw)
    elseif(TARGET PkgConfig::GLFW)
        target_link_libraries(voiceconnect PRIVATE PkgConfig::GLFW)
    endif()
    target_compile_features(voiceconnect PRIVATE cxx_std_17)
    if(MSVC)
        target_compile_options(voiceconnect PRIVATE /W4 /permissive-)
        target_link_libraries(voiceconnect PRIVATE opengl32)
    else()
        target_compile_options(voiceconnect PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()

    add_executable(voiceconnect_text_test tests/text_test.cpp app/text.cpp)
    target_include_directories(voiceconnect_text_test PRIVATE app third_party)
    target_compile_features(voiceconnect_text_test PRIVATE cxx_std_17)
    add_test(NAME voiceconnect_text COMMAND voiceconnect_text_test)

    install(TARGETS voiceconnect RUNTIME DESTINATION bin BUNDLE DESTINATION .)
    install(DIRECTORY assets/ DESTINATION share/voiceconnect/assets)

    if(APPLE)
        set_target_properties(voiceconnect PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in")
    endif()
    set_target_properties(voiceconnect PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "VoiceConnect P2P"
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.voiceconnect.p2p"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
endif()

# --- native mobile application targets -------------------------------
if(ANDROID)
    add_library(voiceconnect_mobile SHARED
        mobile/android/app/src/main/cpp/native_bridge.cpp)
    target_include_directories(voiceconnect_mobile PRIVATE src/core)
    target_link_libraries(voiceconnect_mobile PRIVATE voiceconnect_core android log)
    target_compile_features(voiceconnect_mobile PRIVATE cxx_std_17)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS" AND VOICECONNECT_BUILD_IOS_APP)
    add_executable(voiceconnect_ios MACOSX_BUNDLE mobile/ios/main.mm
        assets/brand/voiceconnect-app-icon.svg
        assets/avatars/avatar-presets.json
        mobile/ios/THIRD_PARTY_NOTICES.md
        mobile/ios/licenses/libjuice/LICENSE)
    set_source_files_properties(assets/brand/voiceconnect-app-icon.svg assets/avatars/avatar-presets.json mobile/ios/THIRD_PARTY_NOTICES.md mobile/ios/licenses/libjuice/LICENSE
        PROPERTIES HEADER_FILE_ONLY TRUE MACOSX_PACKAGE_LOCATION Resources)
    target_include_directories(voiceconnect_ios PRIVATE src/core)
    target_link_libraries(voiceconnect_ios PRIVATE voiceconnect_core
        "-framework UIKit" "-framework Foundation" "-framework AVFoundation"
        "-framework AudioToolbox" "-framework CoreFoundation")
    target_compile_features(voiceconnect_ios PRIVATE cxx_std_17)
    set_source_files_properties(mobile/ios/main.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_sources(voiceconnect_ios PRIVATE mobile/ios/Assets.xcassets)
    set_target_properties(voiceconnect_ios PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/mobile/ios/Info.plist"
        MACOSX_BUNDLE_BUNDLE_NAME "VoiceConnect P2P"
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.voiceconnect.p2p"
        MACOSX_BUNDLE_BUNDLE_VERSION "2"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "0.3.0"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "app.voiceconnect.p2p"
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "15.0"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon")
endif()

# --- packaging ---------------------------------------------------------
install(FILES assets/DejaVuSans.ttf assets/DejaVuSans-Bold.ttf DESTINATION share/voiceconnect/assets)
install(FILES packaging/voiceconnect.desktop DESTINATION share/applications)
install(FILES assets/icon.png DESTINATION share/icons/hicolor/512x512/apps RENAME voiceconnect.png)

set(CPACK_PACKAGE_NAME "voiceconnect-p2p")
set(CPACK_PACKAGE_VENDOR "VoiceConnect")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Peer-to-peer voice, chat and presence with IPv4-first ICE/STUN")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_CONTACT "VoiceConnect maintainers")
set(CPACK_DEBIAN_PACKAGE_SECTION "net")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6, libstdc++6, libgl1, libglfw3")
set(CPACK_RPM_PACKAGE_REQUIRES "mesa-libGL, glfw")
if(WIN32)
    set(CPACK_GENERATOR "WIX;ZIP")
    set(CPACK_WIX_UPGRADE_GUID "8C9F1E42-5D3A-4C77-9E1B-2F0B7A6D4C11")
    set(CPACK_WIX_PRODUCT_ICON "${CMAKE_SOURCE_DIR}/assets/icon.png")
    set(CPACK_WIX_PROGRAM_MENU_FOLDER "VoiceConnect P2P")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "VoiceConnect P2P")
elseif(APPLE)
    set(CPACK_GENERATOR "DragNDrop;TGZ")
    set(CPACK_DMG_VOLUME_NAME "VoiceConnect P2P")
    set(CPACK_DMG_FORMAT "UDZO")
    set(CPACK_PACKAGE_FILE_NAME "voiceconnect-p2p-${PROJECT_VERSION}-macOS-${CMAKE_SYSTEM_PROCESSOR}")
else()
    set(CPACK_GENERATOR "DEB;TGZ")
    find_program(RPMBUILD_EXECUTABLE rpmbuild)
    if(RPMBUILD_EXECUTABLE)
        list(APPEND CPACK_GENERATOR RPM)
        set(CPACK_RPM_PACKAGE_LICENSE "MIT")
        set(CPACK_RPM_FILE_NAME "voiceconnect-p2p-${PROJECT_VERSION}-1.${CMAKE_SYSTEM_PROCESSOR}.rpm")
    endif()
endif()
set(CPACK_PACKAGE_FILE_NAME "voiceconnect-p2p-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
include(CPack)

# Preserve dependency notices and the exact MPL-2.0 source snapshot in installed
# desktop packages so downstream distributors can satisfy source-availability duties.
install(FILES THIRD_PARTY_NOTICES.md DESTINATION share/doc/voiceconnect)
if(VOICECONNECT_USE_LIBJUICE)
    install(FILES "${libjuice_SOURCE_DIR}/LICENSE"
            DESTINATION share/licenses/voiceconnect/libjuice)
    install(DIRECTORY "${libjuice_SOURCE_DIR}/"
            DESTINATION share/voiceconnect/third_party/libjuice
            PATTERN ".git" EXCLUDE
            PATTERN "build" EXCLUDE)
endif()
