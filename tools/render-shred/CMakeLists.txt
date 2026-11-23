# Outil de dev : fait passer une "voix" de test dans SHRED (rendu WAV + capture de l'interface).
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Shred/Source)
ravie_add_render_tool(ShredRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
