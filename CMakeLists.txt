cmake_minimum_required(VERSION 3.22)
project(Fusioclone VERSION 1.0.0 LANGUAGES C CXX)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Fusioclone
    COMPANY_NAME "Andrea Bardi"
    BUNDLE_ID audio.fusioclone.plugin
    PLUGIN_MANUFACTURER_CODE Fscl
    PLUGIN_CODE Fsc1
    NEEDS_MIDI_INPUT TRUE
    FORMATS VST3 Standalone
    PRODUCT_NAME Fusioclone)

target_sources(Fusioclone PRIVATE
    src/PluginEditor.cpp
    src/Parameters.h src/Parameters.cpp
    src/dsp/DspStage.h src/dsp/Colour.h src/dsp/Engine.h src/dsp/Engine.cpp
    src/PluginProcessor.h src/PluginProcessor.cpp)
target_compile_features(Fusioclone PUBLIC cxx_std_20)
target_compile_definitions(Fusioclone PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Fusioclone PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)

include(CTest)
if(BUILD_TESTING)
    add_executable(FusiocloneTests tests/DspTests.cpp)
    target_include_directories(FusiocloneTests PRIVATE src
        $<TARGET_PROPERTY:Fusioclone,INCLUDE_DIRECTORIES>)
    target_compile_definitions(FusiocloneTests PRIVATE
        $<TARGET_PROPERTY:Fusioclone,COMPILE_DEFINITIONS>)
    target_link_libraries(FusiocloneTests PRIVATE Fusioclone)
    add_test(NAME DSP COMMAND FusiocloneTests)
    add_test(NAME Panel COMMAND FusiocloneTests panel)
    add_test(NAME Stress COMMAND FusiocloneTests stress)
    if(WIN32)
        add_executable(InsertHost tests/InsertHost.cpp)
        target_compile_definitions(InsertHost PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(InsertHost PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
        add_dependencies(InsertHost Fusioclone_VST3)
        add_test(NAME InsertHost COMMAND InsertHost "$<TARGET_FILE:Fusioclone_VST3>")
    endif()
endif()
