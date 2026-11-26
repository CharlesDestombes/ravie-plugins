# Outil de dev : boucle de test passée dans GRIND (rendu WAV + capture de l'interface) et auto-tests.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Grind/Source)
ravie_add_render_tool(GrindRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
target_include_directories(GrindRender PRIVATE ${CMAKE_SOURCE_DIR}/tools/common)
