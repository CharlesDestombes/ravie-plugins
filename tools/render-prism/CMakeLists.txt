# Outil de dev : vérifie l'analyse (kick, hats, bandes), la transparence du son, la limite de flashs,
# et capture chaque scène OpenGL.
set(SRC ${CMAKE_SOURCE_DIR}/plugins/Prism/Source)
ravie_add_render_tool(PrismRender PLUGIN_DIR ${SRC}
    SOURCES Main.cpp ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp ${SRC}/Visuals.cpp)
target_link_libraries(PrismRender PRIVATE juce::juce_opengl)
