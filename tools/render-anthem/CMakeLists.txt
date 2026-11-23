# Outil de dev : joue 8 mesures d'ANTHEM, vérifie les accords produits, rendu WAV + capture.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Anthem/Source)
ravie_add_render_tool(AnthemRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
