juce_add_plugin(Hammer
    COMPANY_NAME "RAVIE"
    BUNDLE_ID "com.ravie.hammer"
    PLUGIN_MANUFACTURER_CODE Ravi
    PLUGIN_CODE Hmr1
    FORMATS VST3 Standalone
    PRODUCT_NAME "RAVIE Hammer"
    PLUGIN_NAME "HAMMER - Kick Crafter"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Drum
    VERSION ${PROJECT_VERSION})

target_sources(Hammer PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/KickDisplay.cpp)

target_compile_definitions(Hammer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Hammer
    PRIVATE
        ravie_shared
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_audio_formats
    PUBLIC
        ravie_build_flags
        juce::juce_recommended_warning_flags)

# Ajoute ce plugin à la cible "tous les VST3"
add_dependencies(ravie_vst3 Hammer_VST3)
