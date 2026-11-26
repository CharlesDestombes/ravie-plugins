# Outil de dev : stabs trance passés dans ORBIT avec chaque réglage d'usine (rendu WAV + capture) et auto-tests.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Orbit/Source)
ravie_add_render_tool(OrbitRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
target_include_directories(OrbitRender PRIVATE ${CMAKE_SOURCE_DIR}/tools/common)
