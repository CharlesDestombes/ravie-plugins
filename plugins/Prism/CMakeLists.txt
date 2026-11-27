# Visuels audio-réactifs (OpenGL) : le son traverse sans modification.
ravie_add_plugin(Prism CODE Psm1 PRODUCT "RAVIE Prism" NAME "PRISM - Audio Visuals" CATEGORIES Fx Analyzer MIDI_IN
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Visuals.cpp)
target_link_libraries(Prism PRIVATE juce::juce_opengl)
