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
