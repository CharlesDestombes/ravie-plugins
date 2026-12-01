# Visuels audio-réactifs (OpenGL) : le son traverse sans modification.
# Export vidéo MP4 : Media Foundation (fourni avec Windows).
ravie_add_plugin(Prism CODE Psm1 PRODUCT "RAVIE Prism" NAME "PRISM - Audio Visuals" CATEGORIES Fx Analyzer MIDI_IN
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Visuals.cpp
            Source/TakeRecorder.cpp Source/VideoExport.cpp Source/VideoEncoder.cpp)
target_link_libraries(Prism PRIVATE juce::juce_opengl)
if(WIN32)
    target_link_libraries(Prism PRIVATE mfplat mfreadwrite mfuuid ole32)
    # Test de l'encodeur avec le vrai Media Foundation (lancé par la CI Windows)
    add_executable(PrismVideoCheck ${CMAKE_SOURCE_DIR}/tools/video-check/VideoCheck.cpp Source/VideoEncoder.cpp)
    target_include_directories(PrismVideoCheck PRIVATE Source)
    target_link_libraries(PrismVideoCheck PRIVATE mfplat mfreadwrite mfuuid ole32 ravie_build_flags)
endif()

# PRISM LIVE : l'appli autonome (DJ sets, VJing). Même code que le VST3, avec notre propre
# fenêtre (Source/LiveApp.cpp) à la place de la fenêtre standalone de JUCE.
target_sources(Prism_Standalone PRIVATE Source/LiveApp.cpp)
target_compile_definitions(Prism_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
set_target_properties(Prism_Standalone PROPERTIES OUTPUT_NAME "RAVIE Prism Live")
