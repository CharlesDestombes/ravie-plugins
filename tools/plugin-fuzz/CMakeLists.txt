# Banc d'essai de fiabilité : charge un .vst3 et le malmène (voir Main.cpp).
# Pas dans ravie_tools : lancé à la main (tools/plugin-fuzz/run-all.sh).
juce_add_console_app(PluginFuzz PRODUCT_NAME "PluginFuzz")
target_sources(PluginFuzz PRIVATE Main.cpp)
target_compile_definitions(PluginFuzz PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(PluginFuzz PRIVATE
    juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_extra
    juce::juce_recommended_config_flags)
target_link_options(PluginFuzz PRIVATE -rdynamic)

# Variante sans crochets malloc (pour valgrind / ASan)
juce_add_console_app(PluginFuzzPlain PRODUCT_NAME "PluginFuzzPlain")
target_sources(PluginFuzzPlain PRIVATE Main.cpp)
target_compile_definitions(PluginFuzzPlain PRIVATE FUZZ_NO_HOOKS=1
    JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(PluginFuzzPlain PRIVATE
    juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_extra
    juce::juce_recommended_config_flags)
