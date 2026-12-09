# Outil de dev : vérifie l'analyse (kick, hats, bandes), la transparence du son, la limite de flashs,
# capture chaque scène OpenGL, et teste looks, prise et export vidéo.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Prism/Source)
ravie_add_render_tool(PrismRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp ${SRC}/Visuals.cpp
            ${SRC}/TakeRecorder.cpp ${SRC}/VideoExport.cpp ${SRC}/VideoEncoder.cpp ${SRC}/VideoDecoder.cpp ${SRC}/LiveInput.cpp
            ${SRC}/Lights.cpp ${SRC}/SerialPort.cpp ${SRC}/DmxOutput.cpp ${SRC}/LiveStage.cpp ${SRC}/RemoteControl.cpp ${SRC}/LaunchpadS.cpp)
target_link_libraries(PrismRender PRIVATE juce::juce_opengl prism_qrcodegen PrismFonts) # PrismFonts : police intégrée (BinaryData.h)
if(WIN32)
    target_link_libraries(PrismRender PRIVATE mfplat mfreadwrite mfuuid ole32)
endif()
if(APPLE)
    target_sources(PrismRender PRIVATE ${SRC}/VideoEncoderMac.mm ${SRC}/VideoDecoderMac.mm ${SRC}/CameraMac.mm ${SRC}/MacWindow.mm)
    set_source_files_properties(${SRC}/VideoEncoderMac.mm ${SRC}/VideoDecoderMac.mm ${SRC}/CameraMac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(PrismRender PRIVATE "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
endif()
if(UNIX AND NOT APPLE)
    target_link_libraries(PrismRender PRIVATE util) # openpty : test de l'envoi DMX sur un port série simulé
endif()
