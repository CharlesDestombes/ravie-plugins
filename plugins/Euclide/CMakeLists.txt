# Boîte à rythmes euclidienne : 8 pistes, sons de synthèse hardcore / gabber / tekno, sortie MIDI
# (Ableton n'accepte pas les "effets MIDI" VST3 : on récupère le MIDI sur une autre piste avec "MIDI From").
ravie_add_plugin(Euclide CODE Euc1 PRODUCT "RAVIE Euclide" NAME "EUCLIDE - Euclidean Drums" CATEGORIES Instrument Drum
    SYNTH MIDI_IN MIDI_OUT
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
