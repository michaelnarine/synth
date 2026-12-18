juce_add_gui_app(synth_app
    PRODUCT_NAME "synth"
    BUNDLE_ID "io.github.michaelnarine.synth")

target_sources(synth_app PRIVATE Main.cpp MainComponent.cpp)

target_compile_definitions(synth_app PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:synth_app,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")

target_link_libraries(synth_app PRIVATE synth_engine juce::juce_recommended_warning_flags)
