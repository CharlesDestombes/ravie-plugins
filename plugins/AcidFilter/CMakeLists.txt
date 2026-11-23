juce_add_plugin(AcidFilter
    COMPANY_NAME "RAVIE"
    BUNDLE_ID "com.ravie.acidfilter"
    PLUGIN_MANUFACTURER_CODE Ravi
    PLUGIN_CODE AcFl
    FORMATS VST3 Standalone
    PRODUCT_NAME "RAVIE AcidFilter"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Filter
    VERSION ${PROJECT_VERSION})

target_sources(AcidFilter PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ResponseDisplay.cpp
    Source/TriggerRow.cpp)

target_compile_definitions(AcidFilter PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(AcidFilter
    PRIVATE
        ravie_shared
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Ajoute ce plugin à la cible "tous les VST3"
add_dependencies(ravie_vst3 AcidFilter_VST3)
