# Outil de dev : LARYNX avec ses presets sur une voix de synthèse (rendu WAV + capture) et auto-tests.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Larynx/Source)
ravie_add_render_tool(LarynxRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp
    ${CMAKE_SOURCE_DIR}/shared/src/EtauLink.cpp)
target_include_directories(LarynxRender PRIVATE ${CMAKE_SOURCE_DIR}/tools/common)
