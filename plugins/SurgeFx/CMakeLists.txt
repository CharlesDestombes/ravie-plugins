# Effet de montée (build-up) sur la piste elle-même : passe-haut qui monte, réverbe qui gonfle,
# hachage qui accélère, coupure juste avant le drop. Même calage que Surge (AUTO / note MIDI).
ravie_add_plugin(SurgeFx CODE Srg2 PRODUCT "RAVIE Surge FX" NAME "SURGE FX - Build-up" CATEGORIES Fx
    MIDI_IN
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(SurgeFx PRIVATE ${CMAKE_SOURCE_DIR}/plugins/Surge/Source)
