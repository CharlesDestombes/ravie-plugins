# Outil de dev : ETAU avec ses presets sur un morceau de synthèse (rendu WAV + capture) et auto-tests.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Etau/Source)
ravie_add_render_tool(EtauRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp
    ${CMAKE_SOURCE_DIR}/shared/src/EtauLink.cpp)
target_include_directories(EtauRender PRIVATE ${CMAKE_SOURCE_DIR}/tools/common)
