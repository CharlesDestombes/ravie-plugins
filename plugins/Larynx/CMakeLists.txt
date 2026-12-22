# Effet voix en cinq boutons : Clean, De-ess, Level, Dirt, Air.
ravie_add_plugin(Larynx CODE Lrx1 PRODUCT "RAVIE Larynx" NAME "LARYNX - Vocal Channel" CATEGORIES Fx
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp ${CMAKE_SOURCE_DIR}/shared/src/EtauLink.cpp)
