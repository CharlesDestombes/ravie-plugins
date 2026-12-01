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
target_sources(Prism_Standalone PRIVATE Source/LiveApp.cpp Source/LinkClock.cpp
    Source/Lights.cpp Source/SerialPort.cpp Source/DmxOutput.cpp Source/LightsWindow.cpp Source/LiveStage.cpp Source/RemoteControl.cpp)
target_compile_definitions(Prism_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)

# QR code de la télécommande (libs/qrcodegen, Project Nayuki, licence MIT)
add_library(prism_qrcodegen STATIC ${CMAKE_SOURCE_DIR}/libs/qrcodegen/qrcodegen.cpp)
target_include_directories(prism_qrcodegen PUBLIC ${CMAKE_SOURCE_DIR}/libs/qrcodegen)
set_target_properties(prism_qrcodegen PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(Prism_Standalone PRIVATE prism_qrcodegen)

# Sortie Spout (Windows) : l'image de Prism Live vers OBS, Resolume... (libs/spout, Spout2, BSD 2 clauses)
target_sources(Prism_Standalone PRIVATE Source/SpoutOutput.cpp)
if(WIN32)
    file(GLOB PRISM_SPOUT_SOURCES ${CMAKE_SOURCE_DIR}/libs/spout/*.cpp)
    add_library(prism_spout STATIC ${PRISM_SPOUT_SOURCES})
    target_include_directories(prism_spout PUBLIC ${CMAKE_SOURCE_DIR}/libs/spout)
    target_compile_definitions(prism_spout PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(prism_spout PUBLIC opengl32 d3d9 d3d11 dxgi winmm shell32 advapi32 comctl32 version)
    target_link_libraries(Prism_Standalone PRIVATE prism_spout)
    target_compile_definitions(Prism_Standalone PRIVATE PRISM_SPOUT=1)
endif()

# Ableton Link (libs/link, sous-module) : tempo de rekordbox / Ableton / Traktor sur le réseau.
# Seulement dans l'appli : le VST3 suit déjà le tempo d'Ableton.
include(${CMAKE_SOURCE_DIR}/libs/link/AbletonLinkConfig.cmake)
set(CMAKE_CXX_STANDARD 20) # AbletonLinkConfig le remet à 17
target_link_libraries(Prism_Standalone PRIVATE Ableton::Link)
if(MSVC)
    # Symboles (.pdb) : un plantage écrit une pile d'appels lisible (fichier « crash » du dossier temporaire)
    target_compile_options(Prism PRIVATE /Z7)
    target_compile_options(Prism_Standalone PRIVATE /Z7)
    target_link_options(Prism_Standalone PRIVATE /DEBUG /OPT:REF /OPT:ICF)
endif()
if(WIN32)
    set_source_files_properties(Source/LinkClock.cpp PROPERTIES COMPILE_DEFINITIONS "_WIN32_WINNT=0x0601")
endif()
set_target_properties(Prism_Standalone PROPERTIES OUTPUT_NAME "RAVIE Prism Live")
