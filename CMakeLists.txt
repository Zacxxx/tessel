cmake_minimum_required(VERSION 3.22)
project(Tessel VERSION 0.8.1 LANGUAGES C CXX)

include(FetchContent)
FetchContent_Declare(JUCE
    URL https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.18-security
    URL_HASH SHA256=2e62c172517b7e22b1b1f20650a853223da418e197c4bfe27ade56e849abc3e2
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(JUCE)
if(WIN32)
    include(cmake/JuceWineRendering.cmake)
endif()

juce_add_plugin(Tessel
    COMPANY_NAME "Tessel Audio"
    BUNDLE_ID "audio.tessel.instrument"
    PLUGIN_MANUFACTURER_CODE TsAu
    PLUGIN_CODE Tss1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Tessel"
    ICON_BIG assets/tessel.png
    NEEDS_CURL TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth Sampler)
juce_generate_juce_header(Tessel)
juce_add_binary_data(TesselArt HEADER_NAME TesselArt.h NAMESPACE tessel_art SOURCES assets/tessel.png assets/samples/tesselate-me.wav assets/fonts/DejaVuSansMono.ttf)
add_custom_command(TARGET TesselArt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LICENSE-DejaVu.txt"
        "${CMAKE_CURRENT_BINARY_DIR}/Tessel_artefacts/LICENSE-DejaVu.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/LICENSE-Noto-Artwork.txt"
        "${CMAKE_CURRENT_BINARY_DIR}/Tessel_artefacts/LICENSE-Noto-Artwork.txt")
target_sources(Tessel PRIVATE src/audio/processor.cpp src/audio/capture.cpp src/ui/editor.cpp src/ui/editor_tools.cpp src/ui/editor_updates.cpp src/ui/editor_steps.cpp src/ui/editor_capture.cpp src/update/releases.cpp)
target_compile_features(Tessel PUBLIC cxx_std_20)
target_compile_definitions(Tessel PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=1 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Tessel PRIVATE
    TesselArt
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_recommended_config_flags)

include(CTest)
if(BUILD_TESTING)
    add_executable(tessel_checks tests/checks.cpp)
    target_compile_features(tessel_checks PRIVATE cxx_std_20)
    target_include_directories(tessel_checks PRIVATE src)
    add_test(NAME engine_checks COMMAND tessel_checks)

    add_executable(tessel_performance_checks tests/audio/performance_checks.cpp)
    target_compile_features(tessel_performance_checks PRIVATE cxx_std_20)
    target_include_directories(tessel_performance_checks PRIVATE src)
    add_test(NAME performance_checks COMMAND tessel_performance_checks)

    add_executable(tessel_music_checks tests/audio/music_checks.cpp)
    target_compile_features(tessel_music_checks PRIVATE cxx_std_20)
    target_include_directories(tessel_music_checks PRIVATE src)
    add_test(NAME music_checks COMMAND tessel_music_checks)

    add_executable(tessel_release_checks tests/update/release_checks.cpp)
    target_compile_features(tessel_release_checks PRIVATE cxx_std_20)
    target_include_directories(tessel_release_checks PRIVATE
        src "${JUCE_SOURCE_DIR}/modules" "${CMAKE_CURRENT_BINARY_DIR}/Tessel_artefacts/JuceLibraryCode")
    target_link_libraries(tessel_release_checks PRIVATE Tessel)
    add_test(NAME release_checks COMMAND tessel_release_checks)

    add_executable(tessel_slice_step_checks tests/audio/slice_step_checks.cpp)
    target_compile_features(tessel_slice_step_checks PRIVATE cxx_std_20)
    target_include_directories(tessel_slice_step_checks PRIVATE src)
    add_test(NAME slice_step_checks COMMAND tessel_slice_step_checks)

    add_executable(tessel_state_checks tests/processor_checks.cpp)
    target_compile_features(tessel_state_checks PRIVATE cxx_std_20)
    target_include_directories(tessel_state_checks PRIVATE
        src "${JUCE_SOURCE_DIR}/modules" "${CMAKE_CURRENT_BINARY_DIR}/Tessel_artefacts/JuceLibraryCode")
    target_link_libraries(tessel_state_checks PRIVATE Tessel)
    add_test(NAME processor_checks COMMAND tessel_state_checks)
endif()
