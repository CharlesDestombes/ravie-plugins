# Compresseur sidechain complet : sidechain externe, ducking dessiné (tempo / MIDI / kick), filtre de détection, lookahead, multibande.
ravie_add_plugin(Pump CODE Pmp1 PRODUCT "RAVIE Pump" NAME "PUMP - Sidechain Compressor" CATEGORIES Fx Dynamics MIDI_IN
    SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
