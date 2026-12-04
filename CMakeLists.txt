cmake_minimum_required(VERSION 3.20)
project(VoiceConnectP2P VERSION 0.1.0 LANGUAGES CXX)

option(VOICECONNECT_BUILD_TESTS "Build VoiceConnect core integration tests" ON)
option(VOICECONNECT_BUILD_APP "Build the desktop GUI (not yet implemented)" OFF)

find_package(Threads REQUIRED)

add_library(voiceconnect_core
    src/core/audio.cpp
    src/core/engine.cpp
    src/core/json.cpp
    src/core/net.cpp
    src/core/protocol.cpp
    src/core/store.cpp
    src/core/util.cpp
)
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
    message(FATAL_ERROR "The desktop application target is not implemented yet; keep VOICECONNECT_BUILD_APP=OFF.")
endif()
