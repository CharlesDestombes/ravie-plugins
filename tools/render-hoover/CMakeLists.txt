# Outil de dev : rend chaque son d'usine de HOOVER, vérifie hauteur / glide / modes de voix, capture l'UI.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Hoover/Source)
ravie_add_render_tool(HooverRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
