if(VA_JUCE_PATH)
    add_subdirectory(${VA_JUCE_PATH} ${CMAKE_BINARY_DIR}/juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_binary_data(va_assets SOURCES ${CMAKE_SOURCE_DIR}/resources/images/grand_piano.jpg ${CMAKE_SOURCE_DIR}/resources/fonts/Bravura.otf)
set_target_properties(va_assets PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(va_gui_sources INTERFACE)
target_sources(va_gui_sources INTERFACE
    ${CMAKE_SOURCE_DIR}/gui/shared/Theme.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/Timeline.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/PianoRoll.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/AutomationEditor.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/PhotoBackdrop.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/ScoreView.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/KeyboardView.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/PartsPanel.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/PianoPanel.cpp
    ${CMAKE_SOURCE_DIR}/gui/shared/DevicePanel.cpp
    ${CMAKE_SOURCE_DIR}/platform/juce/JuceAudioDevice.cpp
    ${CMAKE_SOURCE_DIR}/platform/juce/JuceMidiBackend.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/MainComponent.cpp)

function(va_configure_gui target)
    target_compile_definitions(${target} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 ${ARGN} VA_VERSION="${PROJECT_VERSION}")
    target_link_libraries(${target} PRIVATE va_core va_gui_sources va_assets juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags)
endfunction()

juce_add_gui_app(VirtualAccompanist PRODUCT_NAME "Virtual Accompanist" COMPANY_NAME "Virtual Accompanist"
    BUNDLE_ID com.virtualaccompanist.app)
target_sources(VirtualAccompanist PRIVATE Main.cpp)
va_configure_gui(VirtualAccompanist)
# The recordings travel with the application.
if(APPLE)
    set(VA_PIANO_DESTINATION "$<TARGET_BUNDLE_CONTENT_DIR:VirtualAccompanist>/Resources/piano")
else()
    set(VA_PIANO_DESTINATION "$<TARGET_FILE_DIR:VirtualAccompanist>/piano")
endif()
add_custom_command(TARGET VirtualAccompanist POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/resources/piano" "${VA_PIANO_DESTINATION}" VERBATIM)

if(VA_BUILD_TESTS)
    juce_add_console_app(va_gui_tests PRODUCT_NAME "va_gui_tests")
    target_sources(va_gui_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests/gui/gui_tests.cpp)
    va_configure_gui(va_gui_tests JUCE_MODAL_LOOPS_PERMITTED=1 VA_PIANO_FOLDER="${CMAKE_SOURCE_DIR}/resources/piano" VA_DEMO="${CMAKE_SOURCE_DIR}/resources/demo/evening_waltz.mid")
    # On Linux this test needs a display; use xvfb-run on a server.
    add_test(NAME va_gui_tests COMMAND va_gui_tests)
endif()
