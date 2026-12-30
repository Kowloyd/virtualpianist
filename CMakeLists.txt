cmake_minimum_required(VERSION 3.22)
project(VirtualAccompanist VERSION 0.4.0 LANGUAGES C CXX)
# On Windows the runtime is built in, so that the application starts on a computer without the Visual C++ package.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
    add_compile_options(/utf-8)
endif()

option(VA_BUILD_DESKTOP "Build the desktop application (needs JUCE)" ON)
option(VA_BUILD_TESTS "Build the unit tests" ON)
option(VA_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors" OFF)
set(VA_SANITIZE "" CACHE STRING "Sanitizers for GCC/Clang, such as 'address,undefined' or 'thread'")
set(VA_JUCE_PATH "" CACHE PATH "Existing JUCE checkout; downloaded when empty")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
if(VA_SANITIZE)
    add_compile_options(-fsanitize=${VA_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=${VA_SANITIZE})
endif()

add_library(va_options INTERFACE)
if(MSVC)
    target_compile_options(va_options INTERFACE /W4 /wd4324 /permissive- /utf-8 $<$<BOOL:${VA_WARNINGS_AS_ERRORS}>:/WX>)
else()
    target_compile_options(va_options INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion
        $<$<BOOL:${VA_WARNINGS_AS_ERRORS}>:-Werror>)
endif()

# The shared core. It must never include JUCE or any platform header beyond the C++ library.
add_library(va_core STATIC
    core/common/FileIO.cpp
    core/common/PreciseSleep.cpp
    core/midi/Smf.cpp
    core/score/TempoMap.cpp
    core/score/Score.cpp
    core/score/Phrases.cpp
    core/score/Hands.cpp
    core/score/Markings.cpp
    core/notation/Engraver.cpp
    core/score/MidiConversion.cpp
    core/automation/Parameters.cpp
    core/automation/AutomationLane.cpp
    core/performance/Performance.cpp
    core/performance/EffectiveTempo.cpp
    core/performance/RenderedPerformance.cpp
    core/devices/MidiMonitor.cpp
    core/devices/MidiOutputHub.cpp
    core/devices/MidiDeviceManager.cpp
    core/projects/ProjectFile.cpp
    core/projects/ProjectStore.cpp
    core/piano/PianoBank.cpp
    core/piano/SampledPiano.cpp
    core/audio/DiagnosticTone.cpp
    core/audio/PlaybackPlan.cpp
    core/audio/PlaybackEngine.cpp
    core/audio/OfflineRenderer.cpp
    core/app/Transport.cpp
    core/app/Session.cpp)
target_include_directories(va_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(va_core PRIVATE va_options)
find_package(Threads REQUIRED)
target_link_libraries(va_core PUBLIC Threads::Threads)

if(NOT IOS AND NOT ANDROID)
    add_executable(va_cli apps/cli/main.cpp)
    target_link_libraries(va_cli PRIVATE va_core va_options)
    if(VA_BUILD_TESTS)
        enable_testing()
        add_subdirectory(tests)
    endif()
    if(VA_BUILD_DESKTOP)
        add_subdirectory(apps/desktop)
    endif()
endif()
