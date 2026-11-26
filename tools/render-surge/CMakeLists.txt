# Outil de dev : montées de SURGE en mode AUTO pour chaque réglage d'usine (rendu WAV + capture) et auto-tests.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Surge/Source)
ravie_add_render_tool(SurgeRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
target_include_directories(SurgeRender PRIVATE ${CMAKE_SOURCE_DIR}/tools/common)
