# Outil de dev : fait passer une nappe de test dans STROBE (rendu WAV + vérification du motif + capture).
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Strobe/Source)
ravie_add_render_tool(StrobeRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
