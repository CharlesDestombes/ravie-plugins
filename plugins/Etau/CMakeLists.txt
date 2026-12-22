# Compresseur à trois bandes : chaque bande est déclenchée par son propre signal ou par le sidechain.
ravie_add_plugin(Etau CODE Eta1 PRODUCT "RAVIE Etau" NAME "ETAU - Multiband Compressor" CATEGORIES Fx Dynamics
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp ${CMAKE_SOURCE_DIR}/shared/src/EtauLink.cpp)
