# Outil de dev : vérifie les mesures de VERDICT (loudness, true peak, export) et capture les 6 onglets.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Verdict/Source)
ravie_add_render_tool(VerdictRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp)
target_compile_definitions(VerdictRender PRIVATE JUCE_USE_MP3AUDIOFORMAT=1)
