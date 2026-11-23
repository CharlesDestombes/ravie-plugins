juce_add_plugin(Acid303
    COMPANY_NAME "RAVIE"
    BUNDLE_ID "com.ravie.acid303"
    PLUGIN_MANUFACTURER_CODE Ravi
    PLUGIN_CODE Ac33
    FORMATS VST3 Standalone
    PRODUCT_NAME "RAVIE Acid303"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    VERSION ${PROJECT_VERSION})

target_sources(Acid303 PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/StepGrid.cpp)

target_compile_definitions(Acid303 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Acid303
    PRIVATE
        ravie_shared
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Ajoute ce plugin à la cible "tous les VST3"
add_dependencies(ravie_vst3 Acid303_VST3)
