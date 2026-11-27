# Instrument qui joue des accords / arpèges ET les envoie en MIDI (Ableton n'accepte pas
# les "effets MIDI" VST3 : on récupère le MIDI sur une autre piste avec "MIDI From").
ravie_add_plugin(Anthem CODE Ant1 PRODUCT "RAVIE Anthem" NAME "ANTHEM - Chord Generator" CATEGORIES Instrument Synth
    SYNTH MIDI_IN MIDI_OUT
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
