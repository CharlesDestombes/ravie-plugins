ravie_add_plugin(Verdict CODE Vrd1 PRODUCT "RAVIE Verdict" NAME "VERDICT - Mix Analyzer" CATEGORIES Fx Analyzer
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
# Lecture des références en MP3 (décodeur intégré à JUCE)
target_compile_definitions(Verdict PUBLIC JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(Verdict PRIVATE juce::juce_audio_formats)
