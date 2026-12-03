# Outil de dev : morceau kick + basse + nappe passé dans PUMP avec ses réglages d'usine (rendu WAV + capture) et auto-tests.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Pump/Source)
ravie_add_render_tool(PumpRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
target_include_directories(PumpRender PRIVATE ${CMAKE_SOURCE_DIR}/tools/common)
