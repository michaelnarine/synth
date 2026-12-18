# JUCE and Tracktion modules are compiled once, here, and shared by the app and tests.
add_library(synth_engine STATIC
    Presets.cpp
    Session.cpp
    ../plugins/PianoPlugin.cpp
    ../plugins/SynthPlugin.cpp)

target_link_libraries(synth_engine
    PRIVATE
        juce::juce_audio_devices
        juce::juce_audio_utils
        tracktion::tracktion_core
        tracktion::tracktion_engine
        tracktion::tracktion_graph
    PUBLIC
        synth_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

target_compile_definitions(synth_engine
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_WEB_BROWSER=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_STRICT_REFCOUNTEDPOINTER=1
    INTERFACE
        $<TARGET_PROPERTY:synth_engine,COMPILE_DEFINITIONS>)

target_include_directories(synth_engine
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..
    INTERFACE $<TARGET_PROPERTY:synth_engine,INCLUDE_DIRECTORIES>)

set_target_properties(synth_engine PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
