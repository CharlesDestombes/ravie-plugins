#pragma once

#include <juce_core/juce_core.h>

#include <map>

/*
    Infobulles en français pour les réglages des plugins RΛVIE (sans accents : police monospace
    et compatibilité de l'hôte). Clé = "<nom du plugin sans RAVIE>/<id du paramètre>".
*/
namespace ravie::ui
{
inline juce::String tooltipFor (const juce::String& pluginName, const juce::String& paramId)
{
    static const std::map<juce::String, juce::String> tips {
        // ACID303
        { "Acid303/tune", "Accordage general du synthe" },
        { "Acid303/wave", "Forme d'onde : dent de scie (classique) ou carre" },
        { "Acid303/cutoff", "Frequence du filtre : le reglage acid par excellence, a automatiser" },
        { "Acid303/reso", "Resonance : le cri du filtre. Tout en haut, ca siffle" },
        { "Acid303/envmod", "Quantite d'enveloppe sur le filtre : plus haut = notes plus 'wouah'" },
        { "Acid303/decay", "Duree de l'enveloppe du filtre" },
        { "Acid303/accent", "Force des notes accentuees (volume + filtre)" },
        { "Acid303/slide", "Duree des glissements entre notes liees" },
        { "Acid303/drive", "Saturation en sortie" },
        { "Acid303/volume", "Volume de sortie" },
        { "Acid303/swing", "Swing du sequenceur" },
        // ACIDFILTER
        { "AcidFilter/cutoff", "Frequence du filtre diode ladder" },
        { "AcidFilter/reso", "Resonance : au maximum, le filtre auto-oscille" },
        { "AcidFilter/drive", "Saturation avant le filtre" },
        { "AcidFilter/envmod", "Quantite d'enveloppe sur la frequence" },
        { "AcidFilter/decay", "Duree de l'enveloppe" },
        { "AcidFilter/accent", "Supplement d'enveloppe sur les pas accentues" },
        { "AcidFilter/mix", "Melange son sec / filtre" },
        { "AcidFilter/output", "Volume de sortie" },
        { "AcidFilter/sens", "Sensibilite du declenchement par le signal d'entree (source INPUT)" },
        // RIFT
        { "Rift/size", "Taille des grains" },
        { "Rift/density", "Nombre de grains par seconde" },
        { "Rift/spray", "Dispersion de la position de lecture des grains" },
        { "Rift/pitch", "Transposition des grains" },
        { "Rift/spread", "Variation aleatoire de hauteur entre les grains" },
        { "Rift/reverse", "Part de grains joues a l'envers" },
        { "Rift/width", "Largeur stereo du nuage" },
        { "Rift/shape", "Enveloppe des grains : douce ou percussive" },
        { "Rift/stutter", "Probabilite de repetitions hachees" },
        { "Rift/chaos", "Desordre general : plus haut = plus imprevisible" },
        { "Rift/dfb", "Reinjection du delay" },
        { "Rift/dmix", "Niveau du delay" },
        { "Rift/rsize", "Taille de la reverb" },
        { "Rift/rmix", "Niveau de la reverb" },
        { "Rift/tone", "Couleur : sombre a brillant" },
        { "Rift/feedback", "Le nuage se nourrit de lui-meme : attention, ca monte vite" },
        { "Rift/cloud", "Niveau du nuage de grains" },
        { "Rift/mix", "Melange son sec / effet" },
        { "Rift/output", "Volume de sortie" },
        // HAMMER
        { "Hammer/tune", "Note du kick (fondamentale de la queue)" },
        { "Hammer/pstart", "Hauteur de depart de l'enveloppe de pitch : le 'tok' du kick" },
        { "Hammer/ptime", "Duree de la descente de pitch" },
        { "Hammer/pcurve", "Courbe de la descente : rapide puis lente, ou reguliere" },
        { "Hammer/tdrop", "Le pitch continue de descendre pendant la queue" },
        { "Hammer/attack", "Attaque du volume" },
        { "Hammer/hold", "Tenue avant la descente du volume" },
        { "Hammer/tail", "Longueur de la queue" },
        { "Hammer/tshape", "Forme de la queue : coupee net ou longue" },
        { "Hammer/wave", "Forme d'onde de l'oscillateur" },
        { "Hammer/velsens", "Influence de la velocite MIDI" },
        { "Hammer/click", "Niveau du clic d'attaque" },
        { "Hammer/ctone", "Couleur du clic" },
        { "Hammer/drive", "Gain avant la distorsion" },
        { "Hammer/focus", "Frequence sous laquelle le sub reste propre (la distorsion passe au-dessus)" },
        { "Hammer/bite", "Bosse de mordant avant la distorsion" },
        { "Hammer/bfreq", "Frequence du mordant" },
        { "Hammer/amount", "Quantite de distorsion" },
        { "Hammer/smash", "Troisieme etage de saturation : le body gabber" },
        { "Hammer/tone", "Filtre de sortie de la distorsion" },
        { "Hammer/crush", "Reduction de resolution (bitcrush)" },
        { "Hammer/sub", "Niveau du sub propre ajoute sous la distorsion" },
        { "Hammer/output", "Volume de sortie" },
        // SHRED
        { "Shred/sens", "Sensibilite de la detection des syllabes (plus haut = plus de coupes)" },
        { "Shred/gate", "Part de chaque repetition reellement jouee" },
        { "Shred/ramp", "Montee ou descente de hauteur au fil des repetitions (effet riser)" },
        { "Shred/decay", "Perte de volume a chaque repetition" },
        { "Shred/reverse", "Probabilite qu'une tranche soit jouee a l'envers" },
        { "Shred/chance", "Probabilite que chaque pas du sequenceur se declenche" },
        { "Shred/length", "Nombre de pas du sequenceur" },
        { "Shred/mix", "Melange voix seche / decoupee" },
        { "Shred/output", "Volume de sortie" },
        // STROBE
        { "Strobe/length", "Nombre de pas du motif" },
        { "Strobe/swing", "Swing : les pas impairs arrivent en retard" },
        { "Strobe/smooth", "Adoucit les coupures (evite les clics)" },
        { "Strobe/duty", "Part de chaque pas ou le son passe" },
        { "Strobe/depth", "Profondeur du gate : 100 % = coupure totale" },
        { "Strobe/pdepth", "Profondeur du pump" },
        { "Strobe/mix", "Melange son sec / traite" },
        { "Strobe/output", "Volume de sortie" },
        // ANTHEM
        { "Anthem/octave", "Octave des accords" },
        { "Anthem/arpoct", "Nombre d'octaves parcourues par l'arpege" },
        { "Anthem/arpgate", "Longueur des notes de l'arpege" },
        { "Anthem/synth", "Volume du supersaw integre (OFF si tu pilotes un autre synthe)" },
        { "Anthem/tone", "Brillance du supersaw" },
        { "Anthem/shape", "Enveloppe : pluck (court) a pad (long)" },
    };
    const auto key = pluginName.fromFirstOccurrenceOf ("RAVIE ", false, false).trim() + "/" + paramId;
    const auto it = tips.find (key);
    return it != tips.end() ? it->second : juce::String();
}
} // namespace ravie::ui
