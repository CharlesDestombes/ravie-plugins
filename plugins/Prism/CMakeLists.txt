# Visuels audio-réactifs (OpenGL) : le son traverse sans modification.
# Export vidéo MP4 et lecture des clips du dossier : Media Foundation (fourni avec Windows), AVFoundation sur Mac.
# Mac : sans ces textes, macOS ferme l'appli dès qu'elle ouvre l'entrée audio (micro / carte son),
# et le réseau local (Ableton Link, télécommande du téléphone) est demandé sans explication.
ravie_add_plugin(Prism CODE Psm1 PRODUCT "RAVIE Prism" NAME "PRISM - Audio Visuals" CATEGORIES Fx Analyzer MIDI_IN
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Visuals.cpp
            Source/TakeRecorder.cpp Source/VideoExport.cpp Source/VideoEncoder.cpp Source/VideoDecoder.cpp Source/LiveInput.cpp
    JUCE_OPTIONS
        # Icône de Prism Live (.exe Windows, fenêtres, barre des tâches ; .app Mac). Refaite par tools/icons/make-prism-icon.py
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/prism-live-icon.png"
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Prism Live ecoute l'entree audio (table de mixage, micro) pour animer les visuels."
        CAMERA_PERMISSION_ENABLED TRUE
        CAMERA_PERMISSION_TEXT "Prism Live affiche le flux de ta camera ou de ta carte d'acquisition dans les visuels."
        LOCAL_NETWORK_PERMISSION_ENABLED TRUE
        LOCAL_NETWORK_PERMISSION_TEXT "Prism Live suit le tempo Ableton Link (rekordbox, Ableton...) et recoit la telecommande du telephone.")
target_link_libraries(Prism PRIVATE juce::juce_opengl)
# Police intégrée (JetBrains Mono, licence OFL : Resources/fonts/OFL-JetBrainsMono.txt) : même rendu sous
# Windows et Mac, avec les accents et le Λ de RΛVIE (sinon : Courier New sous Windows, Menlo sur Mac)
juce_add_binary_data(PrismFonts NAMESPACE PrismFonts SOURCES
    Resources/fonts/JetBrainsMonoNL-Regular.ttf Resources/fonts/JetBrainsMonoNL-Bold.ttf
    # Vignettes des 128 motifs du laser KUB 1500 RGB (16 × 8 cases de 120 × 64, tirées de la vidéo du catalogue de Charles)
    Resources/laser-motifs.jpg)
set_target_properties(PrismFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(Prism PRIVATE PrismFonts)
if(APPLE)
    target_sources(Prism PRIVATE Source/VideoEncoderMac.mm Source/VideoDecoderMac.mm Source/CameraMac.mm Source/MacWindow.mm)
    set_source_files_properties(Source/VideoEncoderMac.mm Source/VideoDecoderMac.mm Source/CameraMac.mm ${CMAKE_SOURCE_DIR}/tools/video-check/VideoCheckMac.mm
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-Wno-deprecated-declarations")
    target_link_libraries(Prism PRIVATE "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
    # Test de l'encodeur avec le vrai AVFoundation (lancé par la CI Mac)
    add_executable(PrismVideoCheck ${CMAKE_SOURCE_DIR}/tools/video-check/VideoCheckMac.mm Source/VideoEncoder.cpp Source/VideoEncoderMac.mm
        Source/VideoDecoder.cpp Source/VideoDecoderMac.mm)
    target_include_directories(PrismVideoCheck PRIVATE Source)
    target_link_libraries(PrismVideoCheck PRIVATE ravie_build_flags "-framework Foundation" "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
endif()
if(WIN32)
    target_link_libraries(Prism PRIVATE mfplat mfreadwrite mfuuid ole32)
    # Caméra en direct (webcam, carte d'acquisition) : CameraDevice de JUCE (DirectShow)
    target_link_libraries(Prism PRIVATE juce::juce_video)
    target_compile_definitions(Prism PRIVATE JUCE_USE_CAMERA=1 PRISM_CAMERA=1)
    # Test de l'encodeur avec le vrai Media Foundation (lancé par la CI Windows)
    add_executable(PrismVideoCheck ${CMAKE_SOURCE_DIR}/tools/video-check/VideoCheck.cpp Source/VideoEncoder.cpp Source/VideoDecoder.cpp)
    target_include_directories(PrismVideoCheck PRIVATE Source)
    target_link_libraries(PrismVideoCheck PRIVATE mfplat mfreadwrite mfuuid ole32 ravie_build_flags)
endif()

# PRISM LIVE : l'appli autonome (DJ sets, VJing). Même code que le VST3, avec notre propre
# fenêtre (Source/LiveApp.cpp) à la place de la fenêtre standalone de JUCE.
target_sources(Prism_Standalone PRIVATE Source/LiveApp.cpp Source/LinkClock.cpp
    Source/Lights.cpp Source/SerialPort.cpp Source/DmxOutput.cpp Source/LightsWindow.cpp Source/LaserEditors.cpp Source/LiveStage.cpp Source/RemoteControl.cpp Source/LaunchpadS.cpp)
target_compile_definitions(Prism_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
target_link_libraries(Prism_Standalone PRIVATE PrismFonts) # vignettes des motifs laser (éditeur FIGURES)
# Page À PROPOS : numéro du commit compilé (aide à savoir quelle version tourne chez qui)
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE RAVIE_GIT_HASH OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git log -1 --format=%cs WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE RAVIE_GIT_DATE OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(RAVIE_GIT_HASH AND RAVIE_GIT_DATE)
    target_compile_definitions(Prism_Standalone PRIVATE RAVIE_GIT_HASH="${RAVIE_GIT_HASH}" RAVIE_GIT_DATE="${RAVIE_GIT_DATE}")
endif()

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
    target_link_libraries(Prism_Standalone PRIVATE prism_spout iphlpapi) # iphlpapi : cartes réseau (télécommande)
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
if(APPLE)
    # « RAVIE Prism Live.app » : le Info.plist écrit par JUCE porte encore le nom « RAVIE Prism »
    # (exécutable introuvable = l'appli ne s'ouvre pas). On corrige la copie utilisée par le bundle.
    get_target_property(prism_live_plist Prism_Standalone MACOSX_BUNDLE_INFO_PLIST)
    file(READ "${prism_live_plist}" prism_live_plist_text)
    string(REPLACE "<string>RAVIE Prism</string>" "<string>RAVIE Prism Live</string>" prism_live_plist_text "${prism_live_plist_text}")
    set(prism_live_plist_fixed "${CMAKE_CURRENT_BINARY_DIR}/PrismLive-Info.plist")
    file(WRITE "${prism_live_plist_fixed}" "${prism_live_plist_text}")
    set_target_properties(Prism_Standalone PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${prism_live_plist_fixed}")
endif()
