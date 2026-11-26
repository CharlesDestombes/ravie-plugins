# Outil de dev : phrase MIDI jouée par chaque réglage d'usine de STAB (rendu WAV + capture) et auto-tests.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Stab/Source)
ravie_add_render_tool(StabRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
target_include_directories(StabRender PRIVATE ${CMAKE_SOURCE_DIR}/tools/common)
