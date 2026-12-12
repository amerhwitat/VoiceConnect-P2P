cmake_minimum_required(VERSION 3.20)
project(VoiceConnectP2P VERSION 0.2.0 LANGUAGES CXX)

# miniaudio uses Objective-C framework declarations on Apple mobile targets.
# Compile the translation unit that includes it as Objective-C++ for iOS.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
endif()

option(VOICECONNECT_BUILD_TESTS "Build VoiceConnect core integration tests" ON)
option(VOICECONNECT_BUILD_APP "Build the desktop GUI" ON)

find_package(Threads REQUIRED)

add_library(voiceconnect_core
    src/core/audio.cpp
    src/core/engine.cpp
    src/core/ice.cpp
    src/core/json.cpp
    src/core/net.cpp
    src/core/protocol.cpp
    src/core/store.cpp
    src/core/util.cpp
)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set_source_files_properties(src/core/audio.cpp PROPERTIES LANGUAGE OBJCXX)
endif()

target_include_directories(voiceconnect_core PUBLIC src/core PRIVATE third_party)
target_compile_features(voiceconnect_core PUBLIC cxx_std_17)
set_target_properties(voiceconnect_core PROPERTIES CXX_EXTENSIONS OFF)
