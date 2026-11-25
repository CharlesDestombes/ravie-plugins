# Outil de dev : vérifie les motifs euclidiens et le séquenceur, rend chaque kit, capture l'UI.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Euclide/Source)
ravie_add_render_tool(EuclideRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
