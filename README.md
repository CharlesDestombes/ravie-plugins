# RΛVIE plugins

Collection de plugins VST3 maison pour Ableton (et tout autre DAW compatible VST3),
faits avec [JUCE](https://juce.com) en C++.

| Plugin | Nom dans Ableton | Type | Description |
|---|---|---|---|
| **Acid303** | ACID303 - Acid Bass Synth | Instrument | Synthé basse façon TB-303 (+ mods Devil Fish, delay) + séquenceur 16 pas, 8 patterns enchaînables, ratchets / probabilités, export MIDI |
| **AcidFilter** | ACIDFILTER - 303 Filter | Effet | Filtre diode ladder façon 303 (LP / HP / BP), enveloppe d'accent (séquenceur / MIDI / suiveur / sidechain), LFO, saturation |
| **Rift** | RIFT - Granular Glitch FX | Effet | Nuage granulaire jouable au clavier + glitch + delay ping-pong + reverb, ATMOSPHERE (queues jusqu'à 40 s, textures feutrées, modulation lente), 10 réglages d'usine d'ambiance, pad X/Y, gamme, freeze calé, ducking |
| **Hammer** | HAMMER - Kick Crafter | Instrument | Générateur de kick gabber / hardcore : pitch, queue, click, distorsions, couche d'attaque importée, rumble, dé par style, export WAV |
| **Shred** | SHRED - Vocal Chopper | Effet | Découpe d'acapella selon les transitoires + rafales (chop / roll / tape stop) calées sur le tempo, jouable au clavier MIDI |
| **Strobe** | STROBE - Trance Gate | Effet | Trance gate 32 pas (niveaux, ratchets, probabilités, swing, ping-pong, gate au-dessus d'une fréquence) + pump dessiné ou en sidechain |
| **Anthem** | ANTHEM - Chord Generator | Instrument + MIDI | Progressions d'accords eurodance, voicings, strum / humanize, swing, lift de tonalité, arpégiateur, sortie MIDI, clip MIDI à glisser + supersaw intégré (trance gate, delay, reverb, 8 réglages d'usine) |
| **Hoover** | HOOVER - Rave Lead Synth | Instrument | Synthé de leads hardcore / gabber / tekno : forme scie ↔ hoover ↔ pulse, unison 7 voix, OSC 2 en couche, accords sur une touche, sync, FM, sub, pitch « whoop » et FALL, LFO calé, 6 filtres, 5 distorsions, chorus, delay et reverb, 30 sons d'usine par style + dés |
| **Euclide** | EUCLIDE - Euclidean Drums | Instrument + MIDI | Boîte à rythmes euclidienne 8 pistes (1 à 32 pas, rotation, accents, chance, triolets, swing), 17 sons de synthèse durs, sortie MIDI vers Drum Rack, clip à glisser, 11 kits + dés par style |
| **Prism** | PRISM - Audio Visuals | Visuels | Visuels OpenGL qui réagissent au son (kick, charleys, bandes, spectre, mesure d'Ableton) : TUNNEL, PARTICLES, KALEIDO, SCOPE, TERRAIN, LASERS, GLITCH, IMAGE (tes images et clips vidéo MP4 / MOV d'un dossier : PULSE, LIQUID, KALEIDO, GLITCH, HALFTONE, MOSAIC en grille de vignettes rythmée, diaporama calé sur les mesures ou les drops, calque par-dessus les autres scènes en cadre, en SCREEN ou en masque ; clips à vitesse calée sur le kick et les breaks, coupes au rythme, relance en négatif au drop, teinte de la palette ; ou le flux en direct d'une webcam / carte d'acquisition), RETRO (esprit vieil économiseur d'écran), TEXT (ton texte avec les effets du logo, seul ou par-dessus), FRACTAL (zoom sans fin dans une fractale de Julia, 6 formes), BOUNCE (ton logo, ton texte ou ton image rebondit sur les bords de l'écran comme sur les vieux lecteurs de salon : nouvelle couleur à chaque rebond, bonus arc-en-ciel dans les coins, vise un coin au drop), mode AUTO, 7 palettes dont MULTI, 8 LOOKS (mises en scène mémorisées, automatisables), export vidéo MP4 image par image (clip calé sur le morceau), raccourcis clavier pour le live, plein écran sur un 2e écran / vidéoprojecteur, limite de 3 flashs par seconde |
| **Verdict** | VERDICT - Mix Analyzer | Analyse | Référence calée sur le transport (volume aligné), écart spectral commenté + EQ suggérée, profils de genre, photos de versions, LUFS / true peak / LRA, carte du morceau, plateformes, stéréo / mono, simulations d'écoute, rapport PNG |
| **Grind** | GRIND - Multiband Distortion | Effet | Distorsion hardcore multibande : 3 bandes, 5 courbes (TUBE, CLIP, FOLD, RECT, CRUSH) suréchantillonnées 4x, AUTO GAIN, grave en mono, écoute d'une bande, 9 réglages d'usine |
| **Stab** | STAB - Rave Stab Sampler | Instrument | Échantillonneur de stabs et voix rave 90s : 9 sons intégrés (orgue, accord rave, orch hit, « HEY! »…) ou ton WAV, REPITCH ou time-stretch à grains, mémoire d'accord, couleur 12 / 8 bits |
| **Orbit** | ORBIT - Delay + Reverb | Effet | Délai calé (ping-pong, transposition en spirale, wow) + réverbe FDN (shimmer, freeze), phaser calé sur les mesures, ducking : l'espace des breaks trance |
| **Surge** | SURGE - Auto Riser | Instrument | Riser automatique : souffle, supersaw qui monte, roulement qui accélère ou dessiné sur une grille de 16 pas, impact pile sur le drop, en AUTO (fin de chaque phrase) ou au clavier |
| **Pump** | PUMP - Sidechain Compressor | Effet | Compresseur sidechain complet : entrée sidechain (kick d'une autre piste) ou la piste elle-même, filtre de détection + écoute, lookahead, ducking dessiné rejoué au tempo / à chaque note MIDI / à chaque kick, 3 bandes (creuser seulement le grave), mix parallèle, réduction de gain affichée en direct, 12 réglages d'usine |
| **Surge FX** | SURGE FX - Build-up | Effet | Le build-up appliqué à ta piste : passe-haut qui monte, réverbe qui noie, hachage qui accélère et blanc avant le drop, calé sur les phrases comme Surge |
| **Étau** | ETAU - Multiband Compressor | Effet | Compresseur à trois bandes pour les instrus : chaque bande se déclenche sur elle-même, sur une autre piste en sidechain (ou un seul de ses côtés) ou sur une pompe interne calée au tempo, suiveur de 303, réduction max par bande, retour calé au tempo, seuil auto, écoute de la différence, bypass à volume égal |
| **Larynx** | LARYNX - Vocal Channel | Effet | Chaîne voix en cinq boutons (Clean, De-ess, Level, Dirt, Air) pour qu'un rap ou une acapella reste intelligible sur du hardcore : trois grains de saturation, calibrage automatique du niveau, écoute de la différence, bypass à volume égal, THROW automatisable (delay sale), voyant « instru dégagée à 2-4 kHz ? » relié à Étau |

Dans le navigateur d'Ableton, chaque plugin apparaît sous son nom suivi de son rôle
(colonne « Nom dans Ableton »). Les fichiers `.vst3` gardent leur nom (`RAVIE Hammer.vst3`…)
et leur identifiant : les projets existants se rouvrent sans rien changer.

Tous les plugins partagent un bandeau commun : presets en fichiers `.ravie` à échanger,
comparaison A/B, annuler / rétablir, fenêtre redimensionnable (75 à 200 %), infobulles en français.

Le mode d'emploi bouton par bouton est dans
[`docs/LISEZMOI-installation.txt`](docs/LISEZMOI-installation.txt). Ce README explique
**comment les plugins fonctionnent** : ce qui se passe dans le son, dans quel ordre, et
comment en tirer le meilleur.

## Sommaire

- [Nouveautés de cette version](#nouveautés-de-cette-version)
- [Principes communs](#principes-communs)
- [Le bandeau commun](#le-bandeau-commun-presets-ab-historique-taille)
- [Acid303](#acid303--synthé-basse-et-séquenceur)
- [AcidFilter](#acidfilter--filtre-acid-pour-nimporte-quel-son)
- [Rift](#rift--nuage-granulaire-et-glitch)
- [Hammer](#hammer--forge-à-kicks)
- [Shred](#shred--découpe-dacapella)
- [Strobe](#strobe--trance-gate-et-pump)
- [Anthem](#anthem--accords-et-arpèges-eurodance)
- [Verdict](#verdict--analyse-de-mastering)
- [Hoover](#hoover--leads-hardcore-gabber-et-tekno)
- [Euclide](#euclide--boîte-à-rythmes-euclidienne)
- [Prism](#prism--visuels-qui-réagissent-au-son)
- [Grind](#grind--distorsion-hardcore-multibande)
- [Stab](#stab--stabs-et-voix-rave-années-90)
- [Orbit](#orbit--délai-et-réverbe-psychédéliques)
- [Surge](#surge--riser-calé-sur-le-tempo)
- [Pump](#pump--compresseur-sidechain)
- [Surge FX](#surge-fx--build-up-sur-ta-piste)
- [Étau](#étau--compresseur-à-trois-bandes)
- [Larynx](#larynx--chaîne-voix)
- [Brancher MIDI et sidechain dans Ableton](#brancher-midi-et-sidechain-dans-ableton)

---

## Nouveautés de cette version

### Quatre fonctions de plus (24 décembre 2026)

Toutes éteintes par défaut : les projets existants gardent leur son.

- **Anthem et Surge, DETUNE TYPE** : CLASSIC garde les scies régulièrement espacées. JP reprend les
  écarts irréguliers du Roland JP-8000 (trois scies serrées au centre, les autres plus loin et pas tout
  à fait symétriques) : les battements ne se répètent plus, la nappe est plus dense à largeur égale.
- **Orbit, FREEZE SYNC** : FREE, BEAT ou BAR. Clique FREEZE en avance, il se met (et s'enlève) pile sur
  le prochain temps ou la prochaine mesure, à l'échantillon près. Transport arrêté, il agit tout de suite.
- **Stab, SLICE** : le sample est découpé et chaque touche joue une tranche, à partir de ROOT. 4, 8, 16
  ou 32 parts égales pour une boucle bien coupée, HITS pour une tranche par coup détecté (SENS règle
  combien on en garde). CUT : une tranche coupe la précédente. START et LENGTH agissent dans chaque
  tranche, TUNE et CHORD la transposent, STRETCH garde sa durée. En ONE SHOT, RELEASE est limité à 6 ms.
- **Rift, DRAG AUDIO** : Rift garde en mémoire les 26 dernières secondes de sa sortie. Glisse la tuile
  sur une piste audio : les 1, 2, 4 ou 8 dernières mesures entières arrivent en WAV 24 bits, coupées sur
  la mesure, même après l'arrêt. Les fichiers restent dans `Documents/RAVIE/Rift Audio`.
  8 mesures tiennent en mémoire à partir de 76 BPM ; en dessous, la tuile en donne moins.

### Tour de tous les plugins (24 décembre 2026)

- **Strobe, Anthem** : le PUMP ne claque plus à chaque temps (la chute est arrondie et part 4 ms avant le temps).
- **Hoover, Stab, Anthem** : plus de clic quand une nouvelle note coupe une note encore en train de sonner.
- **Acid303** : plus de clic sur un slide qui part d'un accent ou qui y arrive.
- **Orbit, Rift** : en FREEZE, la queue tient indéfiniment sans s'assombrir (réverbe et délai d'Orbit, BLOOM de Rift).
  SIZE glisse au lieu de sauter. Les échos d'Orbit gardent mieux leurs aigus d'une répétition à l'autre.
- **Shred** : les tranches transposées gardent leurs aigus.
- **Sons d'usine** : les plus forts d'Orbit et de Stab ramenés au niveau des autres.
- **Interfaces** : motifs d'Euclide enfin visibles dans TRACKS, courbe d'Acid Filter juste en HP et BP, courbe TUBE de
  Grind entière, textes coupés réparés (Grind, Stab, Verdict, Prism), nom et valeur collés aux potards.

### PRISM : des clips vidéo de tes morceaux

Règle ta mise en scène à la main dans Ableton (automation de chaque réglage, et 8 **LOOKS**
mémorisés à rappeler d'un clic ou d'une automation), fais une **prise** en lisant le morceau
(ou pendant « Exporter audio »), puis **EXPORTER MP4** calcule la vidéo image par image :
1080p, 4K, vertical 9:16 pour Reels / TikTok ou carré, à 30 ou 60 images par seconde, son
compris, sans une image sautée. Voir [Faire un clip vidéo](#faire-un-clip-vidéo).

### Nouveau : Pump, le compresseur sidechain

- **[Pump](#pump--compresseur-sidechain)** : le kick d'une autre piste creuse la basse et les
  nappes (vrai sidechain), ou une courbe de ducking dessinée rejouée au tempo, à chaque note
  MIDI ou à chaque kick. Seuil, ratio, knee, attaque, relâchement, lookahead, filtre de
  détection, 3 bandes pour ne creuser que le grave, mix parallèle.

### Quatre nouveaux plugins

- **[Grind](#grind--distorsion-hardcore-multibande)** : distorsion hardcore en 3 bandes, pour
  salir kicks et leads sans détruire le grave.
- **[Stab](#stab--stabs-et-voix-rave-années-90)** : stabs et voix rave des années 90 (orgue,
  accord rave, orch hit, « HEY! », ou ton WAV), repitch ou time-stretch, accord en une touche.
- **[Orbit](#orbit--délai-et-réverbe-psychédéliques)** : échos calés, réverbe avec shimmer
  et freeze, phaser et ducking pour les breaks trance.
- **[Surge](#surge--riser-calé-sur-le-tempo)** : la montée avant le drop, toute seule à la fin
  de chaque phrase, avec l'impact pile sur le premier temps.

### Deuxième vague d'améliorations (12 plugins)

- **Acid303** : 10 réglages d'usine (son + ligne acid) dans le bandeau ; 4 couleurs de
  saturation (**SOFT, OVERDRIVE, FUZZ, TUBE**) ; **SWEEP** : le cutoff monte et descend tout
  seul sur 1 à 16 mesures (UP, DOWN, UP-DOWN), calé sur Ableton.
- **AcidFilter** et **Shred** : réglages d'usine (10 pour AcidFilter, 9 pour Shred).
- **Shred** : **GESTE** façon Stutter Edit : maintiens F (montée) ou F# (descente), ou le
  bouton à l'écran, et la syllabe se répète de plus en plus vite en montant (ou ralentit en
  descendant) pendant 1/2 à 4 mesures, avec un filtre qui suit.
- **Surge** : **WHICH DROPS** choisit les phrases qui montent (sauter l'intro, une phrase sur 2
  ou sur 4, ou couper l'automatique) ; **FALL** : une descente (souffle qui se ferme et sub qui
  plonge) juste après l'impact.
- **Surge FX** (nouveau plugin, effet) : la même montée calée sur les phrases, mais appliquée à
  ta piste : passe-haut qui grimpe, réverbe qui noie, hachage qui accélère, blanc avant le drop.
- **Euclide** : groupes de coupure **CHOKE A / B / C** (une piste coupe les autres du même
  groupe ; le charley fermé coupait déjà l'ouvert) ; clic droit sur un pas : **vélocité**
  (douce / moyenne / forte) et **chance** (75, 50, 25 %).
- **Orbit** : **LOW CUT** sur la réverbe, ducking par l'entrée **SIDECHAIN** (le kick), délai
  libre en millisecondes (**MS**), décalage gauche / droite (**L/R OFFSET**), **WIDTH**.
- **Grind** : **DRIVE MOD** : le drive suit l'enveloppe du son ou un LFO calé (1/16 à 4
  mesures), sur toutes les bandes ou une seule ; correction : **LISTEN** n'est plus pollué par
  le son sec quand MIX est sous 100 %.
- **Stab** : **LEARN** : joue un accord au clavier, Stab le retient (accord LEARNED) ; accords
  **IN KEY** et **IN KEY 7TH** construits dans la tonalité choisie ou celle de KEY LINK.
- **Strobe** : le gate peut aussi piloter le **PAN** (le son saute d'un côté à l'autre) ou le
  **CRUSH** (bitcrush quand le gate est fermé).
- **Verdict** : page **KICK / BASS** : mets Verdict sur la basse, envoie le kick dans son
  entrée sidechain, et il montre où les deux se marchent dessus entre 30 et 320 Hz, avec la
  correction à faire.
- **Rift** : **MORPH AUTO** fait glisser A vers B (ou A et retour) sur 4, 8 ou 16 mesures.
- **Hoover** : **OSC 2** en couche, accords sur une touche (**CHORD**), filtres **NOTCH** et
  **BP24**, saturation du filtre, vélocité vers le filtre, enveloppe vers la hauteur, LFO relancé
  à chaque note, **delay** et **reverb**, 8 nouveaux sons d'usine.
- **Anthem** : **TRANCE GATE** (9 motifs), **delay** et **reverb**, nombre de scies, résonance,
  sous-oscillateur, largeur, accords **9TH / 6TH**, 5 nouvelles grilles, 8 réglages d'usine.
- **Prism** : tes **clips vidéo** (MP4, MOV) dans le dossier d'images, la **caméra en direct**
  (webcam, carte d'acquisition), et une scène **LASERS** refaite façon vrai show de club.

### KEY LINK : une tonalité pour tous les plugins

Anthem annonce sa tonalité (fondamentale et gamme) aux autres plugins RAVIE ouverts dans le
même Ableton. Allume **KEY LINK** sur Acid303, Hoover ou Hammer et ils suivent : Acid303
transpose sa ligne et tire ses notes RANDOM / MUTATE / EVOLVE dans la gamme, Hoover ramène les
notes jouées dans la gamme, Hammer accorde son kick et sa basse sur la fondamentale. Quand
Anthem change d'accord (LIFT compris), tout le monde suit. Par défaut, KEY LINK est éteint :
rien ne change dans tes anciens projets.

### Par plugin

- **Acid303** : sortie MIDI en direct (MIDI OUT, pour doubler la ligne avec un autre synthé
  dans Ableton) ; longueur propre à chaque banque (BANK LEN) ; **EVOLVE** fait muter la ligne
  un peu à chaque tour ; molette et aftertouch ouvrent le filtre, pitch bend ±2 demi-tons.
- **AcidFilter** : 8 banques de motifs (notes C-1 à G-1 pour les changer depuis un clip) ;
  **KEY TRACK** : le cutoff suit les notes MIDI jouées.
- **Rift** : **SNAP A / SNAP B** mémorisent deux états, **MORPH** glisse de l'un à l'autre (à
  automatiser sur une montée). La boucle de capture est maintenant bornée : avec tous les
  feedbacks et le stutter à fond, le niveau ne s'emballe plus. Nouveau panneau
  **[ATMOSPHERE](#atmosphere--le-côté-planant)** : **BLOOM** (queues jusqu'à 40 s), **HAZE**
  (texture feutrée), **DRIFT** (modulation lente), et 9 réglages d'usine d'ambiance.
- **Hammer** : une basse calée sur le kick (**BASS** : OFFBEAT, ROLLING, GALLOP, TRIPLET), avec
  son niveau, son accord, son decay et son punch ; le rumble se creuse quand la basse joue
  (RMB DUCK) ; pitch bend ±12, molette = plus de distorsion ; KEY LINK.
- **Shred** : 4 patterns (A à D) et **CHAIN** pour en enchaîner 2 ou 4 ; **KEYS PITCH** : au
  clavier, chaque note rejoue la dernière syllabe à sa hauteur (C3 = hauteur d'origine, legato
  = même syllabe), pour chanter une mélodie avec un mot.
- **Strobe** : 8 banques de motifs (notes C-1 à G-1) ; le gate peut piloter un filtre (MODE
  FILTER LP / HP, avec sa résonance) au lieu du volume.
- **Anthem** : enveloppe de filtre (FLT ENV, FLT DECAY), pump à la noire, couches d'octave
  (LAYER), pitch bend, molette et aftertouch = brillance ; **CAPTURE** : joue un accord au
  clavier et il est rangé dans la grille CUSTOM.
- **Verdict** : 4 emplacements de référence (boutons 1 à 4 à côté de CHARGER REF, chacun avec
  sa région) ; mesure **PUNCH (PSR)** : écart entre les crêtes des 3 dernières secondes et le
  volume court terme (en dessous de 5 dB, le mix est écrasé) ; PLR de la cible affiché pour
  comparer.
- **Hoover** : un 2e LFO assignable (PITCH, CUTOFF, WIDTH, SYNC, FM), LFO vers FM, enveloppe de
  largeur d'impulsion, molette et aftertouch assignables ; **TRILL** (mode alarme) : alterne
  avec une note plus haute en rythme ; KEY LINK.
- **Euclide** : sorties séparées par piste (à activer dans Ableton, menu I/O) ; pas
  modifiables à la main (clic sur la bande d'une piste) ; **FILLS** automatiques toutes les 4,
  8 ou 16 mesures ; un sample par piste (glisse un WAV / AIFF / FLAC sur sa bande).
- **Prism** : notes MIDI (toutes octaves) C à G = une scène, G# = retour au réglage, A = RETRO,
  A# = TEXT, B = FRACTAL (touche Z) ; BOUNCE n'a pas de note (les 12 sont prises) : touche X ou un LOOK ; AUTO
  peut changer de scène **ON DROP** (quand le kick revient après un break). La sortie Spout
  (envoyer l'image à Resolume / OBS) n'est pas encore là : elle demande une bibliothèque
  Windows en plus et des tests sur une vraie carte graphique.

## Principes communs

- **Tout est calé sur Ableton.** Les séquenceurs, gates, LFO, delays et arpèges lisent la
  position et le tempo de la lecture (la « tête de lecture » de l'hôte). Ils ne tournent pas
  dans leur coin : si tu boucles 4 mesures, le pattern repart pile au début de la boucle, et
  si tu changes de tempo, tout suit.
- **Transport arrêté = rien ne se déclenche tout seul.** Les effets laissent passer le son
  (Strobe, Shred, AcidFilter en mode SEQ), les instruments se jouent au clavier.
- **Suréchantillonnage.** Les étages qui saturent (filtres résonants, distorsions) tournent
  à une fréquence d'échantillonnage 2× ou 4× plus haute, puis le son est ramené à celle du
  projet. Ça évite le « repliement » (aliasing) : ces sifflements métalliques qui
  apparaissent quand on sature fort à 44,1 kHz. Ableton compense automatiquement le petit
  retard que ça ajoute.
- **Tout est automatisable.** Chaque potard, menu et bouton est un paramètre que tu peux
  dessiner dans l'arrangement ou assigner à un contrôleur MIDI (clic droit > Map dans Ableton).
- **Rien n'explose.** Les plugins à réinjection (Rift, delays) ont un limiteur de sécurité
  ou des saturations douces dans la boucle : même avec tous les feedbacks à fond, le niveau
  reste borné.

## Le bandeau commun (presets, A/B, historique, taille)

Ce bandeau est le même pour tous les plugins. Il ne connaît aucun réglage en particulier :
il prend une **photo complète de l'état du plugin**, la même que celle qu'Ableton enregistre
dans ta session. C'est pour ça qu'il capture aussi ce qui n'est pas un potard : les patterns
dessinés, la courbe de pump de Strobe, le sample importé dans Hammer, les 8 banques
d'Acid303…

- **PRESET** : SAVE écrit cette photo dans un fichier `.ravie` (rangé dans
  `Documents/RAVIE/Presets/<plugin>`). Le fichier porte le nom du plugin qui l'a créé : un
  preset Hammer est refusé par Strobe. Pour partager : envoie le fichier, ton pote fait
  « Importer » dans le menu du nom de preset.
- **COMPARE (A / B)** : deux mémoires. Passer de A à B range l'état actuel dans la mémoire
  active et charge l'autre. La première fois qu'on va sur B, B part d'une copie de A.
- **HISTORY (UNDO / REDO)** : le bandeau regarde l'état toutes les ~0,35 s. Un changement
  n'est enregistré que quand l'état est resté stable un instant : un geste complet sur un
  potard compte pour **un seul** pas d'annulation, pas pour cinquante. 60 pas sont gardés.
- **SIZE** : l'interface est dessinée à sa taille d'origine puis agrandie ou réduite d'un
  bloc (75 à 200 %, ou en tirant le coin). La taille choisie est mémorisée par plugin.

---

## Acid303 — synthé basse et séquenceur

**En une phrase :** un oscillateur, un filtre résonant qui « parle », une enveloppe, et un
séquenceur qui joue des notes avec accents et glissés : la recette de la TB-303.

### Chemin du signal

```
séquenceur 16 pas ──► note, accent, slide
                         │
oscillateur (scie <> carré) + SUB (carré une octave en dessous)
   │
   ▼
filtre passe-bas 4 pôles résonant ◄── CUTOFF + ENV MOD × enveloppe + accent + FLT FM
   │
   ▼
VCA (enveloppe d'amplitude, plus fort sur les accents) ──► DRIVE (saturation)
   │
   ▼
delay ping-pong synchronisé (optionnel) ──► sortie stéréo
```

### Ce qui se passe

- **L'oscillateur** est une dent de scie anti-repliement (technique *PolyBLEP*). WAVE la
  fait glisser vers le carré. **SUB** ajoute un carré adouci une octave en dessous, juste
  avant le filtre : la basse gagne du poids sans changer de caractère.
- **Le filtre** est un passe-bas 4 pôles résonant (modèle « ladder » à délai nul). RESO
  pousse la résonance jusqu'à l'auto-oscillation : c'est le cri acid. Plus la résonance
  monte, plus le grave s'amincit, comme sur la vraie machine.
- **L'enveloppe de filtre** ouvre le filtre au début de chaque note puis le referme
  (DECAY). ENV MOD règle de combien d'octaves elle l'ouvre.
- **L'accent** fait trois choses à la fois : la note est plus forte, l'enveloppe de filtre
  est plus courte et plus haute, et une tension supplémentaire s'ajoute en se lissant. Deux
  ou trois accents d'affilée **s'additionnent** : le filtre monte de plus en plus haut.
  C'est ce qui donne le « wouah » qui grimpe sur les lignes acid.
- **Le slide** : quand un pas a SLD, la note suivante n'est pas redéclenchée. La hauteur
  glisse vers elle (SLIDE règle la durée du glissé) et l'enveloppe continue sans repartir.
- **FLT FM** (mod Devil Fish) fait moduler la fréquence du filtre par l'oscillateur
  lui-même : le son devient plus sale, plus métallique, presque FM.
- **DRIVE** sature en sortie (tangente hyperbolique) : de la chaleur à petite dose, une
  basse qui arrache à fond.

### Le séquenceur

- 16 pas, à 1/8, 1/16, 1/16T ou 1/32. Chaque note est tenue la moitié du pas, sauf si elle
  glisse vers la suivante. SWING retarde les pas impairs (jusqu'à un tiers de pas).
- **RATCH** : le pas est découpé en 2, 3 ou 4 notes rapides, chacune redéclenchée (pas de
  glissé dans un roulement). **CHANCE** : à chaque passage, un tirage décide si le pas joue.
- **Banques A à H** : 8 patterns en mémoire. Le changement n'a lieu qu'**au début du cycle
  suivant**, pour ne jamais casser une mesure en cours. **CHAIN** joue plusieurs banques à la
  suite : avec la banque C choisie et CHAIN = 3, on entend C, D, E, C, D, E…
- **Transposition** : pendant la lecture, une note MIDI transpose le pattern (C3 = hauteur
  d'origine). Les notes C-1 à G-1 choisissent la banque A à H.
- **Mode clavier** (SEQ éteint) : Acid303 se joue comme un synthé mono. Deux notes qui se
  chevauchent = slide, vélocité ≥ 110 = accent.
- **Aléatoire** : RANDOM tire une ligne dans la gamme choisie, en favorisant la fondamentale,
  la quinte et l'octave, avec des temps forts qui jouent presque toujours. Les boutons NOTES,
  ACC, SLIDE, RHYTHM ne retirent qu'une rangée et gardent le reste.
- **DRAG MIDI** écrit le pattern (ou la chaîne) en clip : accents = vélocité 127, slides =
  notes qui se chevauchent légèrement (c'est ce qu'attend un clone de 303 pour glisser).

### Astuces

- Ligne de départ : CUTOFF bas (200–400 Hz), RESO 70–80 %, ENV MOD 50 %, DECAY court, deux
  ou trois accents par mesure, un ou deux slides. Puis automatise CUTOFF et ENV MOD.
- Gamme PHRYGIAN + SUB + un peu de FLT FM = acid techno sombre.
- Prépare des variations dans les banques B, C, D (Maj + clic copie le pattern affiché), puis
  change de banque par automation ou en jouant les notes C-1…G-1 en live.

---

## AcidFilter — filtre acid pour n'importe quel son

**En une phrase :** le filtre et l'enveloppe d'une 303, séparés du synthé, pour les
appliquer à une boucle de batterie, un pad, une voix, un groupe entier.

### Chemin du signal

```
entrée ──► (suréchantillonnage ×2) ──► filtre ──► saturation douce ──► MIX sec/filtré ──► OUTPUT
                                          ▲
       CUTOFF + ENV MOD × enveloppe + accent + LFO (+ décalage L/R de SPREAD)
                                          ▲
           enveloppe déclenchée par : SEQ | MIDI | INPUT | SIDECHAIN
```

### Ce qui se passe

- **Mode LP** : un filtre « diode ladder », le circuit de la 303 (différent du ladder 4 pôles
  classique : résonance plus acide, saturation dans la boucle). DRIVE pousse le signal dans
  le filtre lui-même, pas après. Un gain de compensation remonte le niveau quand la
  résonance mange le grave.
- **Modes HP et BP** : un filtre à variable d'état résonant (12 dB/octave), avec la même
  saturation en entrée et en sortie. HP enlève le bas (pratique pour hacher une batterie
  sans toucher au kick qu'on aurait mis ailleurs), BP ne garde qu'une bande : son nasal,
  « téléphone qui parle ».
- **L'enveloppe** fonctionne comme dans Acid303 (accent = enveloppe plus courte, plus de
  saturation, accents consécutifs qui s'additionnent). Elle peut être déclenchée de 4 façons :
  - **SEQ** : la rangée de 16 pas, calée sur le tempo (TRIG ou ACCENT par pas) ;
  - **MIDI** : un clip MIDI envoyé au plugin, vélocité ≥ 110 = accent ;
  - **INPUT** : un suiveur d'enveloppe sur le son qui entre → effet auto-wah, chaque coup
    ouvre le filtre (SENS règle la sensibilité : 50 % = le son tel quel, l'enveloppe
    s'ouvre à fond à 0 dBFS) ;
  - **SIDECHAIN** : même suiveur, mais sur une autre piste (le kick) : le filtre s'ouvre sur
    chaque kick, même si le son filtré est une nappe continue.
- **LFO** : une sinusoïde calée sur la position d'Ableton (de 1/1 à 1/8T) ajoute un balayage
  régulier, en octaves, par-dessus l'enveloppe.
- **SPREAD** décale le filtre de gauche vers le bas et celui de droite vers le haut (jusqu'à
  ±½ octave) : la résonance n'est pas au même endroit dans les deux oreilles, le son s'élargit.
- L'écran RESPONSE montre la courbe réelle du filtre, recalculée en direct avec l'enveloppe.

### Astuces

- Sur une boucle de breakbeat : source INPUT, RESO haute, MIX 60 % (filtrage parallèle) :
  le groove reste, le filtre « parle » par-dessus.
- Sur un pad : source SIDECHAIN sur le kick + MODE HP + DECAY court = pad qui respire au
  rythme du kick, sans pump de volume.

---

## Rift — nuage granulaire et glitch

**En une phrase :** Rift enregistre en permanence les 6 dernières secondes du son et les
rejoue en centaines de petits morceaux (des « grains ») décalés, transposés, inversés,
puis les plonge dans un delay et une réverbe.

### Chemin du signal

```
entrée ──► STUTTER (répétitions calées sur le tempo, insérées dans le son)
              │
              ▼
       mémoire circulaire de 6 s ◄──── FEEDBACK (l'effet est réinjecté, saturé doucement)
              │
              ▼
   jusqu'à 64 grains simultanés (position dans le passé, hauteur, sens, panoramique)
              │
              ▼
     CLOUD (sec <> grains) ──► HAZE ──► delay ping-pong ──► réverbe + BLOOM ──► TONE ──► limiteur de sécurité
                                                                          │
                                         DUCK (l'effet se retire quand le sec joue)
                                                                          ▼
                                                    MIX à puissance constante ──► sortie
```

### Ce qui se passe

- **Un grain**, c'est un petit extrait (SIZE, de quelques ms à 2 s) lu dans la mémoire avec
  une fenêtre de volume (SHAPE : douce en cloche, ou dure pour un son haché). Chaque grain
  tire au sort :
  - **où** il lit : plus SPRAY est haut, plus il va chercher loin dans le passé ;
  - **à quelle hauteur** : PITCH, plus parfois un intervalle (octave, quinte…) selon SPREAD ;
  - **dans quel sens** : REVERSE = probabilité d'être à l'envers ;
  - **où dans la stéréo** : WIDTH.
- **DENSITY** = combien de grains naissent par seconde (avec un léger hasard pour éviter
  l'effet mitraillette). En **SYNC**, ils naissent sur la grille de tempo. Le volume est
  normalisé selon le nombre de grains qui jouent : 3 ou 40 grains, le niveau reste stable.
- **STUTTER** : à chaque division de RATE, une chance de répéter le dernier bout de son
  2, 4 ou 8 fois, parfois à l'envers ou à vitesse double / moitié (effet bande).
- **CHAOS** fait dériver lentement taille, spray, accordage et densité : la texture ne se
  répète jamais tout à fait.
- **FEEDBACK** réinjecte la sortie de l'effet dans la mémoire : les grains se nourrissent de
  grains, la texture s'épaissit à chaque passage. Une saturation douce dans la boucle
  empêche l'emballement.
- **FREEZE** arrête l'enregistrement : les grains piochent dans un son figé, et la réverbe
  passe en sustain infini. En FREEZE SYNC BEAT ou BAR, la bascule attend le prochain temps
  ou la prochaine mesure. La pédale de sustain (CC64) fait aussi freeze.
- **KEYS** : les grains ne naissent que pendant les notes MIDI tenues, transposés de
  (note − C3). Avec plusieurs notes, chaque grain pioche l'une d'elles : on obtient un accord
  fait de grains. Rift devient un instrument qui « joue » n'importe quel son.
- **SCALE** ramène la hauteur de chaque grain sur la note la plus proche de la gamme (avant
  la petite dérive de CHAOS) : le shimmer reste dans la tonalité.
- **PAD X/Y** ne remplace pas les potards, il les **décale** : vers la droite, grains plus
  longs et plus espacés ; vers la gauche, plus courts et plus serrés ; vers le haut, plus de
  spray, de spread, de reverse et de chaos ; vers le bas, plus sage. Un seul geste à
  automatiser pour faire évoluer toute la texture.
- **DUCK** suit le niveau du son sec : quand il joue, l'effet baisse ; dans les silences,
  il remonte. La voix ou le synthé restent lisibles, les fins de phrases s'envolent.

### ATMOSPHERE : le côté planant

Trois potards pour passer du glitch à la nappe. À 0 (OFF, par défaut), Rift sonne
exactement comme avant.

- **BLOOM** ajoute une grande réverbe à 8 lignes bouclées (la même famille que celle
  d'Orbit) derrière la réverbe de SPACE. Sa queue dure de 2 s à 40 s (la valeur affichée).
  Ses lignes sont modulées en permanence : la queue chorusse doucement au lieu de sonner
  métallique. En FREEZE, elle tient à l'infini elle aussi.
- **HAZE** adoucit la texture : grains plus longs (jusqu'à 2,5 fois) aux fondus plus doux,
  stutter beaucoup plus rare, nuage filtré par un passe-bas doux (de 20 kHz à environ 2 kHz)
  et réverbes plus sombres.
- **DRIFT** fait bouger le son très lentement, avec trois oscillateurs de 9 à 21 s de
  période : le nuage tourne dans la stéréo, va chercher plus ou moins loin dans le passé,
  flotte de quelques centièmes de ton, l'écho ondule comme une bande, le filtre de HAZE
  respire et la queue de BLOOM chorusse davantage. Contrairement à CHAOS, ce mouvement est
  régulier et lent : une respiration plutôt qu'un désordre.

Les **réglages d'usine** (menu USINE… en haut, ou flèches < >) partent de là : NUAGE LENT,
BRUME, CATHEDRALE, SHIMMER LENT, DERIVE, NAPPE INFINIE, AUBE, SOUS L'EAU, BREAK PLANANT
(avec ducking, pour les breaks trance). INIT revient au son de départ. Ils ne touchent pas
au volume de sortie. BLOOM, HAZE et DRIFT suivent aussi SNAP A / SNAP B et MORPH : mémorise
un glitch sec en A et une nappe en B, puis automatise MORPH pendant le break.

### Astuces

- Nappe à partir de rien : FREEZE sur un accord, SIZE long, SPRAY haut, CLOUD 100 %, puis
  KEYS + un clavier : tu joues la nappe.
- Glitch rythmique : SYNC, RATE 1/16, STUTTER 40 %, SHAPE dur, réverbe basse.
- Nappe planante à partir d'un accord tenu : réglage NAPPE INFINIE, puis FREEZE sur la
  dernière mesure de l'accord. BLOOM fait le reste pendant que tu enchaînes.

---

## Hammer — forge à kicks

**En une phrase :** un kick synthétisé de A à Z (un sinus dont la hauteur chute très vite),
puis une chaîne de distorsion pensée pour le gabber et le hardcore, avec un sub propre
rajouté en phase.

### Chemin du signal

```
note MIDI ──► oscillateur (sinus <> sinus saturé) ◄── enveloppe de pitch (START, TIME, CURVE, DROP)
                 │  × enveloppe d'amplitude (ATTACK, HOLD, TAIL, SHAPE) + CLICK
                 │
   ┌─────────────┴────────────── suréchantillonnage ×4 ──────────────────────┐
   │ DRIVE ─► FOCUS (passe-haut) ─► BITE (bosse de médiums) ─► TYPE + AMOUNT  │
   │        ─► SMASH ─► TONE (passe-bas)                                      │
   │                                                     + SUB (passe-bas du  │
   │                                                       même filtre FOCUS) │
   └──────────────────────────────────────────────────────────────────────────┘
                 │
     + TRANSIENT LAYER (ton sample) ─► CRUSH ─► anti-DC ─► + RUMBLE ─► OUTPUT ─► CLIP (-0,3 dBFS)
```

### Ce qui se passe

- **Le corps du kick** : un sinus qui démarre START demi-tons au-dessus de la note et
  redescend en TIME millisecondes. CURVE choisit la forme de la chute : exponentielle
  classique, ou « zoom » (chute très raide puis longue traîne, le son tok-bouuum). DROP
  continue de faire descendre la hauteur pendant toute la queue.
- **KEY** : la note MIDI fixe la hauteur finale (C1 = 65 Hz). Accorde ton kick sur la
  tonalité du morceau, ça change tout pour la basse.
- **Deux voix qui se relaient** : un nouveau coup ne coupe pas net l'ancien, il le fait
  disparaître en 4 ms pendant que le nouveau démarre. Pas de clic, même sur des rafales.
- **La chaîne de distorsion**, dans l'ordre :
  1. **DRIVE** : première saturation douce, qui épaissit.
  2. **FOCUS** : un filtre de séparation enlève le grave **avant** la suite. La distorsion
     travaille alors les médiums, là où naît le grain qui arrache, au lieu de transformer le
     sub en bouillie.
  3. **BITE / FREQ** : une bosse d'égaliseur avant le gros étage : on choisit quelle
     fréquence va le plus saturer (le « mordant »).
  4. **TYPE + AMOUNT** : la vraie distorsion. TUBE (chaude, asymétrique), HARD (écrêtage
     net, le gabber), FOLD (repliement : le signal qui dépasse est renvoyé vers l'intérieur,
     son métallique), RECT (fuzz asymétrique), RAVE (harmoniques paires, grain de boîte à
     rythmes poussée dans le rouge), DIGI (repli très serré, industriel).
  5. **SMASH** : troisième saturation, le mur de son.
  6. **TONE** : passe-bas qui calme le haut du spectre.
- **SUB** : un sinus propre, filtré par l'autre moitié du filtre FOCUS, ajouté après toute la
  distorsion. Les deux moitiés du filtre de séparation sont **en phase à toutes les
  fréquences** (filtre de Linkwitz-Riley) : monter le SUB renforce toujours le grave, il ne
  peut jamais l'annuler. C'est ce qui permet d'avoir un kick à la fois violent et plein.
- **TRANSIENT LAYER** : ton fichier (2 s max, normalisé) est rejoué à chaque coup, mélangé
  avant le CRUSH : il passe dans la même fin de chaîne que le kick et s'y fond. Le fichier est
  stocké **dans** la session et les presets `.ravie`.
- **RUMBLE** : le kick est envoyé dans une réverbe, dont la sortie est saturée, filtrée
  (garde seulement le grave, TONE) puis **creusée à chaque coup** par l'enveloppe du kick
  (prise avant la distorsion). **RMB DUCK** règle la profondeur de ce creusement, sous le
  kick comme sous la basse BASS. Le grondement remplit l'espace entre les kicks sans masquer
  l'attaque.
- **VELO** : la vélocité MIDI change le volume du kick après la distorsion (sinon la
  saturation remettait tout à niveau) ; BASS LEVEL agit de la même façon sur la basse.
- **TAIL** vaut 300 ms par défaut : avec HOLD, le kick laisse un petit creux avant le suivant
  jusqu'à 160 BPM. Les sidechains des autres plugins (Pump, Strobe, Orbit) ont besoin de ce
  creux pour respirer ; une queue qui remplit tout le temps reste « à fond » pour eux.
- **KEY LINK** impose la note d'Anthem même si KEY TRACK est sur OFF.
- **CRUSH** réduit la résolution (moins de bits) et la fréquence (chaque échantillon est
  répété) : grain numérique sale.
- **CLIP** écrête à -0,3 dBFS : le kick ne dépasse jamais, même avec tout à fond.
- **DICE** tire chaque réglage dans une plage qui « sonne » pour le style choisi (par ex.
  hardstyle : queue longue qui descend beaucoup, FOLD ou TUBE ; frenchcore : court, rapide,
  très écrasé). Il garde la sortie, KEY, le clipper et ton sample.
- **DRAG WAV** rend un coup hors temps réel dans une copie du plugin (même réglages, même
  sample), retire le retard du suréchantillonnage et écrit un WAV 24 bits.

### Astuces

- Body pas assez violent ? Monte FOCUS (150–250 Hz) et BITE, choisis HARD ou FOLD, puis
  compense le poids avec SUB plutôt qu'en baissant FOCUS.
- Kick qui « bave » sur la basse : raccourcis TAIL, SHAPE vers PUNCH, DROP plus fort.

---

## Shred — découpe d'acapella

**En une phrase :** Shred écoute la voix, repère où commence chaque syllabe, et rejoue ces
syllabes en rafales calées sur le tempo.

### Chemin du signal

```
voix ──► mémoire de 8 s ──► détecteur de syllabes (transitoires)
  │                                   │
  │          séquenceur 16 pas / notes MIDI : CHOP, ROLL, STOP
  │                                   ▼
  └──────────► voix sèche ◄── fondu ──► syllabe rejouée (gate, pitch ramp, decay, reverse)
                                      │
                                    MIX ──► OUTPUT
```

### Ce qui se passe

- **La détection** compare deux suiveurs de niveau : un rapide (qui réagit au moindre
  changement) et un lent (le niveau « de fond »). Quand le rapide dépasse nettement le lent,
  c'est une attaque : début de syllabe. SENS règle cet écart. Après une détection, le
  détecteur attend 60 ms pour ne pas compter deux fois la même syllabe.
- **CHOP** : au début du pas, Shred rejoue la dernière syllabe détectée, depuis son
  attaque. Le résultat : la voix est découpée et recollée sur la grille rythmique.
- **ROLL** : la même syllabe répétée en rafale, à la vitesse BURST (1/32, 1/64…). GATE
  règle la durée jouée de chaque répétition, PITCH RAMP fait monter (ou descendre) la
  hauteur répétition après répétition (effet riser), DECAY baisse le volume à chaque fois.
- **STOP** : effet tape stop. Shred relit le son juste derrière l'enregistrement, en
  ralentissant de plus en plus jusqu'à l'arrêt, comme une platine qu'on coupe.
- **CHANCE** et **REVERSE** ajoutent du hasard : certains pas ne se déclenchent pas,
  certaines syllabes partent à l'envers. **LOCK** garde la même syllabe tout le pattern.
- Les transitions entre voix sèche et syllabes rejouées passent par de courts fondus :
  pas de clic, même sur des coupes serrées.
- **Au clavier MIDI**, chaque note de l'octave déclenche un effet (C = CHOP, C# = ROLL,
  D = ROLL deux fois plus rapide, D# = STOP, E = CHOP à l'envers) tant qu'elle est tenue,
  même transport arrêté. La vélocité règle le volume de l'effet.

### Astuces

- Mets SENS assez haut pour que chaque syllabe ait son trait blanc, puis baisse si les
  « s » et les respirations déclenchent aussi.
- Pour un build : ROLL sur les 4 derniers pas, BURST 1/32, PITCH RAMP vers le haut.

---

## Strobe — trance gate et pump

**En une phrase :** Strobe coupe et rouvre le son en rythme (le gate), et le fait
« pomper » comme sous un sidechain de kick (le pump).

### Chemin du signal

```
entrée ──► séparation à SPLIT (grave continu | aigu haché)
              │                     │
              │               GATE (niveaux par pas, ratchets, chance, swing, duty,
              │                     lissage, ping-pong L/R)
              └─────────┬───────────┘
                        ▼
          PUMP (courbe dessinée, ou suiveur du sidechain)
                        ▼
                MIX sec/traité ──► OUTPUT
```

### Ce qui se passe

- **Le gate** lit la grille de pas à la position d'Ableton. Chaque pas a un **niveau**
  (0 à 100 %), le son passe pendant DUTY % du pas puis se ferme. SMOOTH adoucit les fronts
  pour éviter les clics. DEPTH règle jusqu'où il ferme (100 % = silence).
- **RATCHET** découpe le pas en 2, 3 ou 4 sous-pas, chacun avec le même DUTY : un roulement.
  **CHANCE** est tirée une fois par pas : le motif change légèrement à chaque mesure.
- **SWING** retarde les pas impairs. **L / R** (ping-pong) : pas pairs à gauche, impairs à
  droite.
- **SPLIT** : le son est séparé en deux bandes ; seule la bande haute passe dans le gate.
  La bande basse est obtenue par un filtre de Linkwitz-Riley et la haute = son − basse :
  gate grand ouvert, le son ressort **identique**. Résultat : le haut du pad est haché, le
  bas reste continu et garde le morceau plein.
- **Le pump** multiplie tout le signal par une courbe qui se répète sur PUMP RATE. La
  courbe dessinée (points reliés en douceur) est précalculée en table de 512 valeurs pour
  rester légère. En **SIDECHAIN**, la courbe est remplacée par un suiveur du kick (attaque
  1 ms, relâchement 120 ms) : creusement maximal sur la crête du kick, plus rien quand il est
  retombé de 12 dB. Ça respire entre deux coups quel que soit le volume du kick.

### Astuces

- Trance classique : TRANCE A, 1/16, SMOOTH un peu, SPLIT vers 200 Hz, pump DUCK à la noire.
- Fin de phrase : preset STUTTER (ratchets en fin de mesure + pas à 50 %).

---

## Anthem — accords et arpèges eurodance

**En une phrase :** Anthem fabrique une grille d'accords dans la tonalité choisie, la
joue selon un rythme eurodance, l'arpège, et envoie tout en MIDI (avec un supersaw intégré
pour entendre tout de suite).

### Chemin du signal

```
KEY + SCALE + PROGRESSION ──► accords (TYPE, OCTAVE, VOICE LEAD, OPEN, BASS, LIFT)
                                   │
              ┌────────────────────┼────────────────────┐
         RHYTHM (stabs…)      ARPÈGE (MODE, RATE,     basse
              │                OCTAVES, GATE)           │
              └─────── SWING, STRUM, HUMAN ─────────────┘
                                   │
                      sortie MIDI ──┴──► supersaw intégré (24 voix × 3 à 9 scies) ──► GATE ──► DELAY / REVERB
```

### Ce qui se passe

- **La grille** est écrite en **degrés** (i–VI–III–VII…), pas en notes : changer KEY ou
  SCALE transpose tout en restant juste. En mineur harmonique, le V devient majeur (la
  tension classique avant de revenir au i).
- **VOICE LEAD** choisit, pour chaque accord, le renversement qui bouge le moins par rapport
  au précédent : les accords s'enchaînent sans sauts, comme un claviériste. **OPEN** écarte
  les notes, **BASS** ajoute la fondamentale en dessous.
- **RHYTHM** découpe chaque accord en stabs : contretemps (le son eurodance), croches,
  3-3-2 trance… **SWING** retarde la 2e double-croche de chaque paire (accords et arpège).
- **STRUM** décale chaque note de l'accord de quelques ms, du grave vers l'aigu.
  **HUMAN** ajoute des petits retards et des variations de vélocité. Ces décalages sont
  toujours vers l'après (on ne peut pas jouer dans le passé).
- **LIFT** monte toutes les notes de 1 à 4 demi-tons : le changement de tonalité du dernier
  refrain. Automatise-le au bon endroit.
- **L'arpège** parcourt les notes de l'accord courant (UP, DOWN, UP/DOWN, RANDOM, ordre de
  l'accord, PEDAL, OUT-IN) sur OCTAVES octaves.
- **Le supersaw** : 7 dents de scie désaccordées par voix (DETUNE règle l'écart), un filtre
  (TONE) et une enveloppe de PLUCK à PAD. Mets SYNTH à OFF pour n'utiliser que le MIDI.
- **DRAG MIDI** ne « devine » pas le clip : il fait jouer une copie d'Anthem hors temps réel
  et enregistre ce qu'elle produit. Le clip contient donc exactement ce que tu entends,
  swing, strum et humanisation compris.

### Ajouts (décembre 2026)

Tous neutres par défaut : un projet existant sonne exactement pareil.

- **Réglages d'usine** (menu en haut à droite) : 8 styles complets (EURODANCE PLUCK,
  TRANCE GATE PAD, HANDS UP LEAD, EPIC SUPERSAW, RAVE STABS, GALLOP POWER, PEDAL ARP,
  AMBIENT DROP). Ils gardent ta tonalité, LIFT, KEY LINK, CAPTURE et le volume SYNTH.
- **Accords** : types 9TH et 6TH ; 5 grilles de plus (rangées après CUSTOM pour que les
  anciens projets gardent la leur) ; rythmes GALLOP, SYNCOPE, HALF.
- **Arpège** : modes PEDAL (la note grave revient entre chaque note) et OUT-IN (grave,
  aigu, puis vers le milieu) ; vitesses 1/4 et 1/8T (pas de swing en triolets).
- **Supersaw** : SAWS (3, 5, 7 ou 9 scies, volume compensé), RESO (filtre résonant),
  SUB (sinus une octave sous la note), WIDTH (largeur stéréo).
- **TRANCE GATE** : le son est haché en doubles-croches selon un motif (16THS, 8THS,
  OFFBEAT, TRANCE A, 3-3-2, GALLOP, STUTTER, BUILD), DEPTH règle la profondeur.
- **DELAY** ping-pong calé sur le tempo (1/8D par défaut) et **REVERB**, en envoi.
  Le MIDI de sortie ne change pas : ces effets ne concernent que le supersaw intégré.

### Astuces

- Eurodance express : i–VI–III–VII, RHYTHM OFFBEAT, ARP 1/16 UP sur 2 octaves, OUTPUT
  CHORDS + ARP, DETUNE haut, LIFT +1 sur le dernier refrain.
- Pad trance : réglage TRANCE GATE PAD, ou SHAPE à PAD + TRANCE GATE 3-3-2 + REVERB.

---

## Verdict — analyse de mastering

**En une phrase :** Verdict mesure ta track (volume, spectre, stéréo), la compare à des
références, te dit en français ce qui cloche, et te fait entendre comment elle sonnera sur
d'autres systèmes. Il ne modifie jamais le son exporté.

### Comment il mesure

- **Loudness (LUFS)** selon la norme utilisée par les plateformes (UIT BS.1770 / EBU R128) :
  le son passe d'abord par un filtre qui imite la sensibilité de l'oreille (moins de poids
  au grave), puis on mesure l'énergie sur 400 ms (*momentané*), 3 s (*court terme*) et sur
  toute la lecture (*intégré*, en ignorant les silences et les passages très calmes).
  Étalonnage vérifié : un sinus de référence à 997 Hz donne bien −6,02 LUFS.
- **True peak** : le signal est suréchantillonné ×4 pour retrouver les crêtes **entre** les
  échantillons. Une track à −0,1 dBFS en crête « normale » peut dépasser 0 dB une fois
  convertie en MP3 / AAC : c'est ce que le true peak attrape.
- **LRA** (plage de loudness) : l'écart entre passages calmes et forts. **PLR** : l'écart
  entre crête et loudness, un indicateur de compression.
- **Plateformes** : Spotify, YouTube, Apple… baissent les tracks trop fortes à leur cible
  (−14 LUFS pour la plupart). Verdict calcule de combien ta track sera baissée : si elle
  perd 6 dB, l'écrasement n'a servi à rien.
- **Spectre** : analyse de Fourier sur 8192 points, regroupée en tiers d'octave et
  **alignée en loudness** avant comparaison (une track plus forte n'a pas « plus de tout »).
- **Stéréo** : corrélation de phase (−1 = opposition, le son disparaît en mono), largeur par
  bande, et perte de niveau quand on passe en mono.

### Comment il compare

- **Référence** : le fichier est décodé, rééchantillonné et mesuré à part. MATCH le joue au
  même loudness que ta track, pour que l'oreille ne préfère pas simplement le plus fort.
  **SYNC** : la référence repart du début de sa région à chaque lecture et à chaque tour de
  boucle d'Ableton. Boucle ton drop, place la région sur le drop de la réf : les deux
  tournent ensemble.
- **Profils** : la moyenne de 5 à 10 références d'un style, avec leur dispersion. La zone
  verte du graphique vient de cette dispersion : là où les pros varient beaucoup, Verdict
  est tolérant ; là où ils sont tous d'accord, il l'est moins.
- **Remarques** : chaque bande hors tolérance devient une phrase (« +3 dB vers 250 Hz → ça
  bave », « manque d'air »…). Des alertes surveillent aussi le grondement sous 25 Hz, le
  décalage DC, la dureté 2–5 kHz, la sibilance, une basse trop large en stéréo, l'écrêtage.
- **EQ suggérée** : l'écart cible − mix est lissé, puis Verdict cherche la plus grosse bosse,
  la remplace par une cloche ou un shelf large, la retire de l'écart, et recommence (5
  réglages maximum). On corrige des tendances larges, pas chaque tiers d'octave.
- **PHOTO DU MIX** enregistre l'équilibre de ta version actuelle comme un profil : charge-le
  plus tard pour voir ce qui a changé entre deux versions.
- **Carte du morceau** : le court terme est rangé à la seconde selon la position dans
  Ableton. Joue la track une fois en entier : tu vois les drops, les breaks, et l'écart
  entre le passage le plus fort et le plus calme.

### Kick contre basse (page KICK / BASS)

Mets Verdict sur la piste de la basse et, dans la section *Sidechain* du plugin, choisis la
piste du kick. Le grave (30 à 320 Hz) est coupé en 12 bandes ; dans chacune, Verdict suit les
deux sons et mesure la part du temps où ils remplissent la bande **ensemble et au même
niveau** (moyenne sur environ 3 s). Les barres rouges montrent ces conflits : sous 35 %,
chacun a sa place ; au-dessus de 60 %, le kick perd son impact. Le texte nomme la bande la
plus encombrée, dit qui domine et propose la correction (sidechain avec PUMP, creux d'EQ,
basse à l'octave).

### Écouter ailleurs, sans risque

- **SYSTEMS** : téléphone, laptop, écouteurs, voiture, bluetooth, sono de club, cube, faible
  volume. Ce sont des filtres qui imitent la réponse de chaque système (pas des modèles
  exacts), utiles pour repérer une basse qui disparaît ou des aigus qui piquent.
- **Sécurité export** : quand Ableton exporte (rendu hors temps réel), Verdict laisse passer
  le son tel quel : pas de simulation, pas de mono, pas de référence. Impossible d'exporter
  une track filtrée par erreur. Place-le en **dernier** sur le master.

---

## Hoover — leads hardcore, gabber et tekno

**En une phrase :** Hoover fabrique les leads des styles durs (hoover rave, screech et
alarmes gabber, square et acid tekno, sirènes, zaps) à partir d'oscillateurs désaccordés,
d'une sync, d'une FM, d'un filtre, d'une saturation et d'un chorus.

### Chemin du signal

```
note MIDI ──► hauteur : GLIDE + START/TIME (whoop) + FALL (au relâchement) + LFO + bend
                 │
   CHORD (1 à 4 notes par touche) × UNISON (1 à 7 oscillateurs désaccordés, étalés en stéréo)
     forme SHAPE : SAW ── HOOVER ── PULSE   (+ PWM, SYNC x1..x8, FM x0.5..x7)
   + OSC 2 (couche SAW / HOOVER / PULSE / SQUARE, OCTAVE, SEMI, FINE)
   + SUB (carré -1 / -2 oct) + NOISE
                 │
   FLT DRIVE ──► FILTRE (LP24 ladder, LP12, BP, HP, NOTCH, BP24) ◄── MOD ENV, KEY, LFO, VEL>CUT
                 │
   AMP (ADSR, vélocité)
                 │  ┌──────────── suréchantillonnage ×2 ────────────┐
   somme des voix ──► DRIVE (SOFT, HARD, FOLD, RECT, CRUSH) ──► TONE ──► CHORUS ──► DELAY ──► REVERB ──► LEVEL + OUTPUT
```

### Ce qui se passe

- **La forme HOOVER** (SHAPE au milieu) est une dent de scie à laquelle on ajoute une
  impulsion de même fréquence : la scie « à largeur d'impulsion » des Roland Alpha Juno, à
  l'origine du son Mentasm. **PWM** fait bouger cette largeur avec le LFO : c'est ce qui
  fait vivre le hoover. Tout à droite, on obtient une impulsion pure (le carré tekno).
- **L'unison** joue jusqu'à 7 oscillateurs par note, avec des écarts inégaux (comme un
  supersaw) : DETUNE les écarte, STEREO les répartit à gauche et à droite. Le volume est
  compensé pour qu'un unison de 7 ne sature pas.
- **La hauteur** : START/TIME fait commencer la note plus bas (le « whoop » du hoover) ou
  beaucoup plus haut (le zap), puis la ramène à sa hauteur. **FALL** la fait plonger pendant
  le relâchement. En **LEGATO**, une note liée ne relance pas les enveloppes : la mélodie coule
  et GLIDE glisse entre les notes.
- **OSC 2** ajoute une 2e couche d'oscillateurs (jusqu'à 3, désaccordés comme l'unison et
  placés à l'opposé dans le champ stéréo) décalée de -2 à +2 octaves, ±12 demi-tons et ±50
  centièmes. Une octave dessous en HOOVER, c'est le hoover « gros ». Sans sync ni FM : la
  couche reste propre sous un OSC 1 qui crie. LEVEL à OFF = le son d'origine.
- **CHORD** fait jouer un accord à chaque touche (OCT, -OCT, 5TH, 5TH+OCT, MIN, MAJ, MIN7,
  SUS4, MIN+OCT). L'accord vit dans une seule voix : il marche en MONO et en LEGATO, et glisse
  en entier avec GLIDE. Avec un accord, l'unison est réduit pour rester à 14 oscillateurs
  par voix (7 pour 2 notes, 4 pour 3 notes, 3 pour 4 notes).
- **CHORD / MOD** : ENV>PITCH fait tirer la hauteur par MOD ENV (+ monte, − plonge),
  FLT DRIVE sature avant le filtre (la résonance crie plus), VEL>CUT assombrit les notes
  jouées doucement, LFO TRIG KEY relance le LFO à chaque nouvelle note (LFO en FREE).
  Filtres en plus : NOTCH (un trou à la coupure, qui bouge avec l'enveloppe) et BP24 (deux
  passe-bandes en série, plus étroit et nasal).
- **DELAY / REVERB** : delay ping-pong calé sur le tempo (1/16 à 1/2, dont 1/8D) et
  réverbération, tous deux en envoi (le son sec reste entier). MIX à OFF = rien n'est calculé.
- **SYNC** relance l'oscillateur à chaque cycle d'un oscillateur maître invisible : le timbre
  « crie ». Modulée par MOD ENV ou par le LFO, elle donne les screech et les alarmes.
  **FM** module la phase par un sinus (rapport FM RATIO) : grain métallique.
- **Les voix et la saturation tournent à 2× la fréquence d'échantillonnage**, puis sont
  redescendues par un filtre polyphase : la sync, la FM et la distorsion crénellent beaucoup
  moins. Un limiteur de sécurité tient la sortie sous 0 dBFS.
- **Les sons d'usine** sont mesurés sur la même phrase et réglés (paramètre LEVEL) pour
  sonner tous à environ −17 dB RMS. OUTPUT reste ton réglage : il n'est jamais changé par un
  son d'usine.
- **DICE** part d'un son d'usine du style, décale ses réglages continus (±25 % de leur
  plage), et ajoute des touches propres au style (distorsion et sync pour le gabber, LFO calé
  et pitch pour la tekno, FALL et chorus pour le hardcore).

### Astuces

- Hoover de rave : MENTASM ou WHAT THE en LEGATO, joue des notes longues et liées, et
  automatise le pitch bend vers le bas en fin de phrase.
- Screech gabber : SCREECH, monte FM et descends CUTOFF en BP pour le rendre plus nasal.
- Alarme : ALARM, LFO SQUARE en 1/8 avec > PITCH à 5 demi-tons (la quarte qui alterne).
- Stab rave en accord : RAVE CHORD STAB ou MINOR HOOVER STAB, une seule touche par accord.
- Gros hoover : OCTAVE HOOVER, ou n'importe quel hoover avec OSC 2 en HOOVER à -1 octave.

---

## Euclide — boîte à rythmes euclidienne

**En une phrase :** Euclide répartit, sur chaque piste, un nombre de coups le plus
régulièrement possible sur un nombre de pas, joue des sons de batterie synthétisés et envoie
tout en MIDI.

### Chemin du signal

```
position d'Ableton (ou horloge interne : PLAY) ──► 8 pistes : pas = position × RATE (+ SWING)
                          │
        motif euclidien (STEPS, HITS, ROT) + accents (ACC) + CHANCE + HUMAN
                          │
              ┌───────────┴───────────┐
         sortie MIDI (NOTE)      synthèse (SOUND, TUNE, DECAY, DRIVE)
                                      │  suréchantillonnage ×2
                              LEVEL / PAN ──► BUS DRIVE ──► OUTPUT
```

### Ce qui se passe

- **L'algorithme euclidien** : le pas i est joué si `(i × HITS) mod STEPS < HITS`. Ça donne
  la répartition la plus régulière possible (les écarts entre coups ne diffèrent jamais de
  plus d'un pas) : 4 sur 16 = le 4x4, 3 sur 8 = le tresillo, 5 sur 8 = le cinquillo. ROT
  fait tourner le motif. Les **accents** sont eux-mêmes répartis de façon euclidienne parmi
  les coups (4 accents sur 16 charleys = les temps).
- **Chaque piste a sa propre longueur et sa propre vitesse** : une piste de 13 pas tourne
  contre la mesure de 16, une piste en 1/16T contre une piste en 1/16. C'est la polyrythmie.
- **Le séquenceur lit la position d'Ableton** à chaque échantillon : les coups tombent sur
  le bon échantillon et suivent les boucles. Si la lecture démarre au milieu d'un pas, il
  attend le pas suivant au lieu de jouer en retard.
- **Les sons** sont synthétisés : kicks (sinus dont la hauteur chute, saturés), snare (deux
  sinus + bruit filtré), clap (trois claquements + queue), cymbales (six carrés aux rapports
  inharmoniques de la 808, filtrés), METAL et PERC FM (FM inharmonique), ZAP (chute de 3 kHz à
  80 Hz)... La décroissance des kicks est appliquée aussi **après** la saturation, sinon une
  queue très saturée resterait au maximum.
- **Deux voix par piste** se relaient : un nouveau coup fait disparaître le précédent en
  3 ms, sans clic. Le CLOSED HAT coupe l'OPEN HAT, comme sur une 909.
- **DRAG MIDI** fait jouer 4 mesures à une copie d'Euclide hors temps réel et enregistre son
  MIDI : chance, swing et humanisation compris.

### Jouer Euclide comme une boîte à rythmes

Euclide est un instrument : posé sur une piste MIDI d'Ableton, il joue lui-même ses sons
(DRUM SOUNDS allumé, c'est le réglage par défaut). Pas besoin de Drum Rack.

- **Bouton central de la roue = PLAY / PAUSE.** Ableton à l'arrêt : PLAY lance l'horloge
  interne d'Euclide, au tempo d'Ableton (dans la version Standalone, au TEMPO du panneau
  TRANSPORT). PAUSE fige la position, PLAY repart de là. Clic droit au centre : retour au
  début. Dès qu'Ableton passe en lecture, Euclide se cale sur lui (le centre affiche SYNC) ;
  PAUSE le rend alors muet (MUTE) sans arrêter Ableton.
- **Les pas de la roue sont cliquables** : clic sur un point = ajoute ou retire le coup,
  glisser le long d'un anneau = en peindre plusieurs. Un pas retouché garde un petit point
  clair ; clic droit sur la bande de la piste > « Effacer les pas modifiés à la main » pour
  revenir au motif euclidien. Les retouches sont enregistrées dans le projet.
- Le même bouton PLAY / PAUSE existe dans le panneau TRANSPORT.

### Astuces

- Piloter un Drum Rack : DRUM SOUNDS éteint, puis sur la piste du Drum Rack *MIDI From* = Euclide.
  Les notes par défaut suivent le General MIDI (kick C1, snare D1, clap D#1, charleys F#1 / A#1).
- Faire vivre un motif : CHANCE à 70-85 % sur les charleys et les percussions, HUMAN léger.
- Roulements de fin de phrase : une piste SNARE en 1/32, 32 pas, 5 coups, ROT pour les placer
  en fin de mesure, CHANCE à 40 %.

---

## Prism — visuels qui réagissent au son

**En une phrase :** Prism écoute le son sans le modifier, en tire le kick, les charleys,
l'énergie de 5 bandes, le spectre et la forme d'onde, et anime 11 scènes OpenGL avec, dont
une qui fait vivre tes propres images et une qui affiche ton texte.

### Prism Live : l'appli autonome (DJ sets)

`RAVIE Prism Live.exe` est le même Prism en appli autonome (cible JUCE `Prism_Standalone`,
fenêtre maison dans `plugins/Prism/Source/LiveApp.cpp`) : il écoute une entrée de la carte
son (la sortie de la table DJ), n'envoie aucun son, et remplace l'horloge d'Ableton par une
horloge interne. Existe aussi pour Mac (`RAVIE Prism Live.app` universelle Apple Silicon + Intel,
`RAVIE-Prism-Live-Mac.dmg` produit par `.github/workflows/prism-live-mac.yml`, non notarisée :
voir [`docs/PRISM-LIVE-Mac.txt`](docs/PRISM-LIVE-Mac.txt) ; tout sauf Spout). Barre LIVE : entrée audio, vu-mètre avec alerte « PAS DE SIGNAL », et le tempo :

- **MANUEL** : BPM, TAP (bouton, barre d'espace ou pad MIDI appris), TEMPS 1 (Entrée) pour se recaler.
- **AUTO** : tempo détecté dans le son (`TempoDetector.h` : attaques du grave et du signal à
  200 trames/s, autocorrélation sur 6 s renforcée par la mesure, plage repliable /2 x2, phase
  par peigne) ; l'horloge lisse le tempo et recale les temps en douceur.
- **LINK** : Ableton Link (sous-module `libs/link`, licence GPLv2+), tempo et mesures de
  rekordbox (mode Performance), Ableton, Traktor sur le même réseau.

- **LUMIERES** : sortie DMX vers un Enttec DMX USB Pro (port COM du pilote FTDI, trame
  « Output Only Send DMX », label 6, 40 trames/s, 1 univers) ou simulateur. `Lights.h`
  (profils, appareils, moteur : palette + HUE, kick, charleys, énergie, tempo, LOOKS,
  FLASH SAFE, ambiances AUTO / PULSE / CHASE / STROBE DROP / CALME, lyres, lasers),
  `SerialPort.cpp`, `DmxOutput.cpp` (fil d'envoi, reconnexion), `LightsWindow.cpp`
  (page Lumières, visualiseur, moniteur 512 canaux, éditeur de profils). Réglage sauvegardé
  dans la session de l'appli (arbre `LIGHTS`), jamais dans le VST3.

L'interface du plugin est mise à l'échelle pour tenir dans la fenêtre, F11 = plein écran,
sauvegarde automatique toutes les 20 s, rapport de plantage dans le dossier temporaire.
Le VST3 ne change pas (tout ça ne s'active que dans l'appli).

### Jouer au clavier (live)

Clique sur la vue (ou ouvre le plein écran) puis :

| Touche | Effet |
|---|---|
| `1` … `9`, `0` | TUNNEL … TEXT (sur un clavier AZERTY, avec ou sans Maj) |
| `A` | mode AUTO |
| `P` / `Maj+P` | palette suivante / précédente |
| `←` `→` | SPEED |
| `↑` `↓` | INTENSITY |
| `Maj+↑` `Maj+↓` | TRAILS |
| `Maj+←` `Maj+→` | SENS |
| `T` | TEXT OVER (le texte par-dessus la scène) |
| `O` | calque d'image |
| `F` | plein écran (Échap ou `F` pour sortir) |

Les autres touches (barre d'espace, raccourcis Ctrl / Alt) restent à Ableton. Dans le champ
de texte, Entrée valide et rend le clavier aux raccourcis.

### Faire un clip vidéo

1. **Mets PRISM sur le Master** : la vidéo prend le son que PRISM reçoit (sur une piste de
   kick, ta vidéo n'aurait que le kick).
2. **Règle la mise en scène** dans l'arrangement. Tous les réglages s'automatisent (bouton
   « Configure » d'Ableton ou liste des paramètres du device) : SCENE, PALETTE, HUE, SPEED,
   TRAILS, INTENSITY, FADE, IMAGE, TEXT LINE, OVERLAY… Le plus rapide : prépare des **LOOKS**
   (ci-dessous) et automatise seulement **LOOK** (un changement par partie du morceau), avec
   **FADE** pour le fondu au noir du début et de la fin, et **INTENSITY** pour les montées.
3. **REC** (panneau VIDEO), puis lance la lecture : la prise démarre avec la lecture et
   s'arrête avec elle. Mieux encore : **Fichier > Exporter audio/vidéo** dans Ableton avec
   REC armé. Ableton rend le morceau hors temps réel, PRISM note tout, sans le moindre accroc
   même si le PC rame.
4. Choisis le format (1920×1080, 1080×1920 vertical, 1080×1080, 4K, 720p) et 30 ou 60 img/s,
   puis **EXPORTER MP4...**. Une fenêtre montre l'aperçu et la progression ; tu peux fermer la
   fenêtre de PRISM pendant ce temps.

La prise ne contient que ce qui bouge dans le temps (son, position, valeurs des réglages) : les
**textes, les looks et le dossier d'images sont ceux du moment de l'export**. Une faute de
frappe dans un texte ou un look à retoucher ? Corrige, puis exporte à nouveau, sans rejouer le
morceau. La prise reste disponible tant que PRISM est ouvert (elle est effacée à la
fermeture du projet).

### Les LOOKS

Un look mémorise toute une mise en scène : scène, AUTO EVERY, palette, HUE, SPEED, TRAILS,
IMAGE FX, CHANGE, FIT, IMAGE, OVERLAY (et sa taille, son opacité, son mélange), TEXT OVER, TEXT LINE,
BANDS, MOSAIC, CLIPS (SPEED, CUT), TINT et CAMERA.

- **Clic** sur un emplacement vide : il mémorise ce qu'on voit et devient actif. Clic sur un
  look : il s'active (re-clic : OFF).
- **Clic droit** : mémoriser à nouveau, reprendre la main, effacer.
- Pendant un look, les réglages qu'il couvre sont **grisés** : le look décide. **OFF** rend la
  main aux réglages manuels ; **EDITER** copie le look dans les réglages manuels pour le
  retoucher (puis clic droit > mémoriser).
- **INTENSITY, FADE, SENS et FLASH SAFE ne font jamais partie d'un look** : on les automatise
  par-dessus n'importe quel look.
- Le paramètre **LOOK** (OFF, LOOK 1 à 8) s'automatise ; cliquer sur un look pendant
  l'enregistrement d'automation d'Ableton l'enregistre aussi.

### Les clips vidéo

Le dossier d'images accepte aussi des **clips MP4, MOV, M4V, WMV, AVI** (lus par Media Foundation
sous Windows, AVFoundation sur Mac, sans rien installer ; les vidéos de téléphone filmées en hauteur
sont redressées). Chaque clip est lu en tâche de fond, réduit à 854 px, 30 images/s et 30 s au plus,
et gardé en JPEG en mémoire (environ 1 Mo par seconde, 1,2 Go au plus pour tout le dossier) ; une
image n'est décodée qu'au moment de l'afficher (2 à 3 ms). Un clip se comporte comme une image :
mêmes IMAGE FX, CHANGE, SHOW, calque. Ligne **CLIPS** :

- **SPEED** : TEMPO (vitesse normale qui pompe sur chaque kick, ralenti à 0,3x quand le kick
  s'arrête, puis accélère avec les aigus de la montée), 1X, 1/2X, 2X, BOUNCE (une mesure en avant,
  une en arrière).
- **CUT** : saut à l'un des 8 repères du clip sur chaque KICK, chaque temps, chaque mesure ou
  toutes les 4 mesures (tirage identique à chaque export).
- **Au drop** : le clip repart du début, en négatif pendant un temps (double croches sans
  FLASH SAFE, un seul coup adouci avec).
- **TINT** (images et clips) : la lumière de l'image repeinte avec la palette.
- Le menu du calque : **BOX** (cadre), **SCREEN** (plein écran, ajouté à la scène), **MASK** (la scène
  n'apparaît qu'à travers les clairs de l'image). TRAILS donne des traînées tournantes sur les clips,
  GLITCH réagit plus fort aux basses.

### La caméra en direct

Le bouton **CAMERA** (panneau IMAGES / CLIPS) remplace les images du dossier par le flux d'une
webcam ou d'une carte d'acquisition HDMI / USB (vue comme une webcam), dans la scène IMAGE et le
calque, avec tous les effets. Windows : CameraDevice de JUCE (DirectShow, `JUCE_USE_CAMERA`) ;
Mac : AVFoundation (`CameraMac.mm`, autorisation caméra demandée au premier lancement). Dans le
VST3 sur Mac, la caméra est coupée (Ableton n'a pas l'autorisation caméra). Avec **CUT**, l'image
est figée entre deux coupes (stop-motion au rythme). CAMERA fait partie des looks ; l'export MP4
montre les images du dossier à la place.

Autres nouveaux réglages : **HUE** fait tourner toutes les couleurs de la palette, **FADE**
fond toute l'image au noir, **IMAGE** (AUTO ou 1 à 64) impose une image du dossier, et le
champ TEXT accepte jusqu'à **8 textes séparés par « ; »** (par exemple
`DJ CHARLES ; HARDCORE NIGHT ; 200 BPM`) : **TEXT LINE** choisit lequel s'affiche.

### Chemin du signal

```
son ──────────────────────────────────────────────────────────────► sortie (identique, bit à bit)
  │
  ├─ grave < 120 Hz ──► enveloppes rapide / lente ──► KICK (+ force)
  ├─ aigu > 6 kHz  ──► enveloppes rapide / lente ──► HATS
  ├─ 5 bandes (SUB, LOW, MID, HI, AIR) ──► RMS lissé, normalisé
  └─ 8192 derniers échantillons ──► forme d'onde (SCOPE) + FFT 2048 points (TERRAIN)
                                   │  (atomiques, lus à chaque image)
                                   ▼
  dossier d'images ──► chargé en tâche de fond, réduit à 1280 px ──┐
  clips vidéo ──► décodés (Media Foundation / AVFoundation), 854 px, JPEG en mémoire ──┤
                                                                   ▼
  carte graphique : scène (TUNNEL / PARTICLES / KALEIDO / SCOPE / TERRAIN / LASERS / GLITCH / IMAGE / RETRO / TEXT / FRACTAL / BOUNCE)
      + calque (image ou logo) + texte libre par-dessus
      + rémanence (image précédente zoomée, assombrie) ──► post (aberration, vignette, grain)
```

### Ce qui se passe

- **Le kick** est cherché dans le grave (< 120 Hz) : une enveloppe rapide est comparée à une
  enveloppe lente ; un coup = la rapide dépasse nettement la lente et un seuil relatif au
  niveau récent. Ce **contrôle automatique de gain** rend la détection indépendante du volume
  (même résultat à −30 dB). Après un coup, le détecteur se réarme dès que l'enveloppe
  redescend sous la moyenne **ou** nettement sous le sommet du coup : les roulements où les
  kicks se chevauchent (8 par seconde) sont détectés.
- **Les bandes** sont comparées à leur maximum récent, mais jamais à moins d'un quart de la
  bande la plus forte : une bande presque vide reste basse au lieu de s'afficher au maximum.
- **Le son n'est jamais modifié** : le plugin ne fait que lire le tampon audio.
- **Le rendu** se fait dans une image hors écran : on y recopie d'abord l'image précédente,
  légèrement zoomée et assombrie (la rémanence, réglée par TRAILS), puis on dessine la scène
  par-dessus (mélange « maximum » pour le tunnel et le kaléidoscope, additif pour les
  particules). Un dernier passage ajoute l'aberration chromatique (plus forte sur les kicks),
  la vignette, de fines lignes et du grain.
- **TUNNEL** : chaque pixel est converti en angle et profondeur (profondeur = 1 / distance
  au centre) ; la grille de panneaux défile en profondeur à une vitesse qui suit les graves
  et le kick, mais **lissée** (filtre de 0,4 s) : le couloir accélère sans trembler. Le kick
  allume un anneau de lumière au lieu de secouer l'image.
  **KALEIDO** : l'angle est replié en N miroirs, puis une fractale (repliement itératif
  `z = |z| / |z|² − c`) dessine des filaments ; `c` bouge avec les médiums et les aigus.
  Sur 16 mesures, il respire entre une version **chargée** (8 itérations, 8 miroirs) et une
  version **épurée** (2 à 3 itérations, 4 miroirs, filaments plus fins) ; le nombre de
  miroirs change sur un kick pour que le saut passe inaperçu.
  **PARTICLES** : quelques dizaines de particules par kick (700 au plus), plus grosses, pour
  qu'on suive chacune ; dessinées en disques lumineux additifs.
- **SCOPE** : la forme d'onde est enroulée sur des cercles (rayon = base + échantillon),
  normalisée par le niveau récent ; les extrémités de la fenêtre sont ramenées à zéro pour
  que l'anneau se referme sans cassure. Au centre : côté (L−R) en largeur, milieu (L+R) en
  hauteur. Les traits sont des bandes de triangles au profil gaussien (lueur sans flou).
- **TERRAIN** : une FFT de 2048 points (fenêtre de Hann) est regroupée en 96 bandes
  logarithmiques de 35 Hz à 16 kHz, avec +3 dB par octave pour que les aigus se voient, et
  ramenée sur 55 dB de dynamique sous le maximum récent. 40 lignes par seconde, 56 lignes
  d'historique (le défilement suit **SPEED** : 10 à 70 lignes par seconde), projetées en perspective et dessinées du fond vers l'avant : chaque ligne
  est d'abord remplie de noir (elle cache celles de derrière), puis tracée.
- **LASERS** : chaque faisceau est une distance à une demi-droite : un cœur gaussien fin, un
  halo qui éclaire la **fumée** autour de lui (bruit fractal qui monte et dérive, plus dense
  près du sol) et une lueur large ; un petit soleil marque la sortie de chaque projecteur.
  Quatre figures alternent toutes les 2 mesures (éventail, croisés depuis les coins, étoile,
  nappe) et leurs **balayages sont calés sur le tempo** d'Ableton (une mesure, 2 temps) ;
  SPEED choisit demi-vitesse, normal ou double. Le nombre de faisceaux (6 à 15) suit les
  médiums, le kick épaissit les faisceaux.
- **RETRO** : dans l'esprit des vieux économiseurs d'écran, sans en copier un : un champ
  d'étoiles qui fonce vers toi (plus vite sur le kick) et un polyèdre en fil de fer (cube et
  octaèdre imbriqués) qui rebondit sur les bords de l'écran et change de couleur à chaque
  rebond ; la rémanence laisse des échos des traits.
- **FRACTAL** : un zoom qui ne finit jamais dans un ensemble de Julia. Le zoom vise un point
  d'un cycle répulsif de z² + c, et l'image est calculée dans les coordonnées « linéarisées »
  de ce cycle (fonction de Poincaré) : là, zoomer du multiplicateur λ du cycle redonne
  exactement la même image (les itérations décalées de la période). On ne zoome donc jamais
  plus loin qu'un cran λ : la boucle est parfaite et les flottants du GPU ne perdent jamais
  de précision. Le calcul suit l'écart au cycle (z = cycle + d), précis même pour d minuscule.
  L'écran est replié en 2 ou 3 copies autour du centre (u = p², p³) pour remplir l'image ;
  les filaments sont nets grâce à l'estimation de distance. Six formes (c et cycle choisis à
  la main) changent toutes les 16 mesures et au drop ; c respire un peu avec les mesures et
  les basses (le cycle est recalculé par Newton à chaque image). Le zoom accélère avec les
  basses, le kick et le drop ; les aigus font scintiller le cœur des filaments.
- **BOUNCE** : un objet rebondit sur les bords de l'écran, dans l'esprit des économiseurs
  d'écran des lecteurs de salon (sans copier leur logo, qui est une marque) : le logo maison
  (RΛVIE penché au-dessus d'un disque vinyle), le texte en cours ou l'image / le clip / la
  caméra en cours (réglage BOUNCE du panneau TEXT, mémorisé dans les looks). Il avance d'une
  distance fixe par temps (vitesse calée sur le tempo, réglée par SPEED), poussé par le kick ;
  les rebonds sont en miroir (le dépassement repart dans l'autre sens), donc la trajectoire est
  exacte. À chaque rebond : nouvelle couleur de la palette (jamais deux fois la même), petit
  écrasement contre le bord, éclat. Le logo et le texte sont blancs sur fond transparent et
  prennent la couleur ; une image garde ses couleurs (TINT la repeint) dans un cadre lumineux.
  Hors drop, la pente varie un peu à chaque rebond (et repart au hasard après un coin) : une
  trajectoire qui passe par un coin se répète à l'infini, l'objet ne parcourrait pas tout l'écran.
  **Coin** : au drop, la pente est choisie au
  rebond pour que l'autre axe arrive pile sur son bord en même temps (on ne change que le
  rapport des vitesses, la vitesse reste la même) ; un coin touché lance trois ondes et des
  rayons arc-en-ciel depuis le coin, un éclair (limité par FLASH SAFE) et le logo passe en
  arc-en-ciel deux secondes. TRAILS laisse des échos derrière lui.
- **TEXT** : le champ TEXT (8 textes de 40 caractères au plus, séparés par « ; », gardés dans la
  session) : chaque texte est dessiné comme le logo et
  passe par le même shader que GLITCH. Seul (scène TEXT, le logo si le champ est vide) ou
  par-dessus n'importe quelle scène (TEXT OVER : lettres seules, sans le fond).
- **MULTI** : les trois couleurs de la palette font le tour du cercle des couleurs, et un
  dernier passage fait tourner la teinte en diagonale sur l'écran : toutes les scènes
  deviennent multicolores.
- **Export vidéo** : pendant la prise, le thread audio ne touche jamais au disque. Il pousse
  le son et, à chaque bloc, un instantané (position en noires, tempo, valeur de chaque
  paramètre, note MIDI de scène, clic sur une vignette) dans deux files sans verrou ; un fil
  d'écriture les vide dans un WAV 32 bits flottants et un fichier de « timeline » (dossier
  temporaire). Pendant « Exporter audio » d'Ableton (hors temps réel), le thread audio peut
  attendre ce fil : rien n'est perdu. À l'export, un second PRISM « fantôme » rejoue la prise :
  pour l'image n, il reçoit le son jusqu'à l'instant n / fps avec les valeurs notées à ce
  moment, puis sa vue dessine l'image dans un tampon hors écran à la taille de la vidéo, avec
  une horloge figée (pas de temps mesuré, donc aucune saccade). L'image est relue, convertie
  en NV12 (BT.709) et encodée en H.264 par Media Foundation (l'encodeur de Windows, celui de
  la carte graphique s'il existe), le son en AAC 192 kb/s (rééchantillonné à 48 kHz si le
  projet tourne à 88,2 ou 96 kHz). Deux exports de la même prise donnent exactement les
  mêmes images (vérifié par l'outil de test, qui vérifie aussi le calage : un LOOK
  automatisé à 2 s apparaît à l'image 60 en 30 img/s).
- **GLITCH** : le logo est dessiné une fois dans une texture (le Λ est tracé à la main,
  certaines polices n'ont pas ce caractère). Le shader décale des tranches horizontales,
  déplace des blocs et sépare le rouge, le vert et le bleu, d'autant plus fort que le kick
  frappe.
- **IMAGE** : le dossier est lu par un fil séparé (Ableton ne se fige pas sur de grosses
  photos) ; les images sont réduites à 1280 px et gardées en mémoire, mais seules celles
  affichées sont envoyées à la carte graphique (libérées après 4 s sans usage). La session ne
  garde que le **chemin du dossier** : elle reste légère, et un dossier ajouté ou modifié est
  pris en compte avec RECHARGER. L'image en cours est choisie par la mesure (bloc de 4, 8 ou
  16 mesures) ou par les drops (le kick revient après 1,5 s d'absence) ; un clic sur une
  vignette décale le diaporama pour l'afficher tout de suite. Un seul shader applique l'effet
  à l'image courante et à la précédente pendant le fondu de 0,45 s (avec une rafale de
  glitch). Coordonnées COVER / FIT : la hauteur de l'image à l'écran vaut
  `max (1, ratio écran / ratio image)` ou `min (...)`. HALFTONE lit la luminosité au centre
  de chaque cellule et dessine un disque de rayon √luminosité.
  MOSAIC découpe l'écran en N × N petits écrans (N vient de GRID, ou de la séquence
  2, 4, 8, 4 avancée sur les kicks en mode BEAT, remise à 2 au drop) ; chaque vignette
  reprend les coordonnées COVER / FIT de l'image entière. SCROLL décale une ligne sur deux
  en sens inverse (une vignette toutes les 4 temps), SPIN tourne d'un quart de tour en
  début de mesure (sens alterné en damier, coins remplis en miroir), WAVE propage un zoom
  depuis le centre à chaque temps, MIRROR retourne une vignette sur deux.
- **Le calque** est dessiné après la scène en mélange prémultiplié (les PNG transparents
  gardent leur détourage) ; sans dossier, c'est le logo, teinté par la palette.
- **FLASH SAFE** sépare le *mouvement* (qui suit tous les kicks) de la *lumière* (flash de
  luminosité, limité à 3 par seconde, le seuil des recommandations sur l'épilepsie
  photosensible). Vérifié par l'outil de test : 8 flashs pour 25 kicks en 3 s.

### Astuces

- En soirée : PLEIN ECRAN sur le vidéoprojecteur, AUTO toutes les 16 mesures, TRAILS haut.
- Pour un teaser Insta : un export 1080×1920 (9:16) de ton drop, avec ton nom en TEXT OVER.
- Ton logo en MOSAIC (GRID BEAT, MIRROR) sur un morceau qui tape : la grille se démultiplie sur les kicks.
- Ta pochette en HALFTONE ou en KALEIDO, et ton logo détouré (PNG transparent) en OVERLAY
  sur le tunnel ou les lasers : ça fait tout de suite « show signé ».
- Si les visuels réagissent mal, regarde LISTEN : le voyant KICK doit clignoter en rythme.

---

## Grind — distorsion hardcore multibande

**En une phrase :** Grind coupe le son en trois bandes (grave, medium, aigu) et sature
chacune à sa façon : un kick qui reste rond en bas mais qui crache en haut, un lead qui
hurle sans baver dans le sub.

### Chemin du signal

```
entrée ──► séparation Linkwitz-Riley à LOW X et HIGH X
             │              │              │
            LOW            MID            HIGH      (MONO BASS : LOW en mono)
             │              │              │
     ×4 ► DRIVE ► courbe (TUBE / CLIP / FOLD / RECT / CRUSH) ► ÷4   (une par bande)
             │              │              │
     coupe-continu, AUTO GAIN, LEVEL, LISTEN
             └──────────────┼──────────────┘
                            ▼
                 TONE (passe-bas) ──► MIX avec le sec recalé ──► OUTPUT
```

### Ce qui se passe

- **La séparation** utilise des filtres de Linkwitz-Riley : recollées sans distorsion, les
  trois bandes redonnent exactement le son d'origine (réponse plate, vérifiée par les tests).
  La bande grave passe aussi dans un passe-tout à HIGH X pour rester en phase avec les deux autres.
- **Les courbes** : **TUBE** (tanh légèrement asymétrique, harmoniques paires, chaud),
  **CLIP** (écrêtage dur, le carré du gabber), **FOLD** (le signal se replie sur lui-même :
  métallique, aigu qui chante), **RECT** (redressement mélangé : une octave au-dessus, le grain
  rawstyle), **CRUSH** (saturation douce puis réduction de bits : de 16 bits à 0 dB de DRIVE
  jusqu'à 3 bits à fond).
- **Suréchantillonnage 4×** sur chaque bande (filtres FIR à phase linéaire) : pas de
  sifflements de repliement, même en CLIP à +48 dB. Ableton compense le petit retard.
- **AUTO GAIN** : toutes les 32 valeurs, Grind calcule de combien la courbe change le volume
  d'un sinus au niveau actuel de la bande, et compense d'autant. Tu montes le DRIVE, le grain
  change, le volume reste à peu près le même : tu juges le son, pas le niveau. Le gain baisse
  en 2 ms et remonte en 50 ms, pour ne jamais laisser passer un pic au démarrage.
- **LISTEN** fait écouter une seule bande, **MONO BASS** met le grave en mono (kick et sub
  solides en club), **MIX** recale le son sec du même retard que la distorsion : pas de
  phasing quand tu mélanges.

### Astuces

- Kick gabber déjà fait (Hammer) : LOW en CLIP modéré, MID en CLIP fort, HIGH en TUBE léger,
  MONO BASS allumé. Le réglage d'usine **GABBER KICK** part de là.
- Lead ou hoover trop sage : coupe la bande LOW (DRIVE ON éteint), RECT ou FOLD sur MID.
- **CRUSH** sur la bande HIGH d'un break : du grain 8 bits sans abîmer le grave.

---

## Stab — stabs et voix rave années 90

**En une phrase :** Stab est un échantillonneur à l'ancienne : un son court (orgue house,
accord rave, orch hit, « HEY! »…) joué au clavier, à toutes les hauteurs, avec la couleur
des samplers 12 bits et le time-stretch métallique de l'époque.

### Chemin du signal

```
SOURCE (9 sons intégrés ou ton WAV) ──► zone START / LENGTH (REVERSE)
        │
note MIDI ──► CHORD (mémoire d'accord : 1 touche = 3 à 5 voix, écartées par SPREAD)
        │
  lecture par voix : REPITCH (vitesse = hauteur)  ou  STRETCH (grains : hauteur et durée séparées)
        │
  enveloppe ADSR (ONE SHOT) ──► passe-bas résonant + enveloppe
        │
  somme des 24 voix ──► VINTAGE (échantillonneur-bloqueur + bits) ──► OUTPUT ──► limiteur
```

### Ce qui se passe

- **Les sons intégrés** sont fabriqués par synthèse à l'ouverture du plugin (aucun sample
  recopié) : orgue façon M1 (partiels 1-2-3-4-6-8 et clic), accord mineur de dents de scie,
  piano FM « house 92 », cuivres, orch hit (accord large + timbale + grave), accord dub et trois
  voix synthétiques (« HEY », « OH », « YEAH ») faites d'impulsions glottales passées dans trois
  formants qui glissent d'une voyelle à l'autre. Tous sonnent à leur hauteur d'origine sur ROOT (C3).
- **Ton WAV** : bouton LOAD WAV ou glisser-déposer sur l'interface (WAV, AIFF, FLAC, 10 s max,
  ramené à -1 dBFS). Il est rangé dans la session et dans les presets `.ravie` : ton pote
  reçoit le son avec le réglage.
- **REPITCH** relit le sample plus vite ou plus lentement (interpolation de Hermite) :
  une octave au-dessus, il dure deux fois moins longtemps. C'est le son des Akai.
- **STRETCH** découpe le sample en grains (GRAIN, 10 à 150 ms) qui se chevauchent à 50 %
  avec un fondu sin² : la hauteur suit le clavier, la durée suit SPEED. Petits grains = le
  bourdonnement métallique des voix time-stretchées de la jungle et du hardcore.
- **CHORD** : chaque touche joue un accord entier (MINOR, MAJOR, MIN7, MAJ7, SUS4, POWER,
  OCTAVES, MIN9), transposé avec la touche : le stab rave d'un seul doigt.
- **ONE SHOT** : le sample va jusqu'au bout même si tu lâches la touche, et RELEASE devient
  le fondu de fin du sample (avec LENGTH, de quoi raccourcir un stab proprement). Éteint, le
  relâchement suit RELEASE.
- **ENV** du filtre en positif ouvre le filtre au-dessus de CUTOFF : avec CUTOFF à fond, il
  n'a plus de place pour monter, l'affichage le signale (« BAISSE CUTOFF »).
- **VINTAGE** reproduit les convertisseurs d'époque : la sortie est tenue à 32, 26, 22 ou
  11 kHz et quantifiée sur 12 ou 8 bits. Les repliements qui en sortent font partie du son.
- Pitch bend ±2 demi-tons. 24 voix : au-delà, la plus ancienne (relâchée en priorité) est volée.

### Astuces

- **HOUSE ORGAN** + CHORD MIN7 : le riff d'orgue piano-house en une touche.
- **HEY! TIMESTRETCH** : joue la même note en double-croches, monte d'une octave pour le
  build : la voix reste à la même durée.
- **YEAH REVERSE** juste avant un drop.

---

## Orbit — délai et réverbe psychédéliques

**En une phrase :** Orbit envoie le son dans des échos calés sur le tempo puis dans une
grande réverbe, qui s'efface quand le son joue et s'ouvre dans les trous : l'espace d'un
break trance.

### Chemin du signal

```
entrée ─┬─────────────────────────────────────────────────────────► sec
        │
        ├─► DÉLAI (TIME calé, PING-PONG) ◄── boucle : LOW CUT, HIGH CUT, SHIFT, saturation douce
        │       │ (WOW : pleurage)                            × FEEDBACK
        │       ├──────────────────────────► échos (LEVEL)
        │       ▼ (ROUTING DELAY > VERB)
        └─► PRE-DELAY ─► diffusion ─► FDN 8 lignes (SIZE, DECAY, DAMP, MOD, FREEZE)
                                         ▲            │
                         SHIMMER (+12) ──┘            ▼ réverbe (LEVEL)
                                                      │
          échos + réverbe ─► PHASER (calé sur les mesures) ─► DUCK ─► limiteur ─► MIX ─► OUTPUT
```

### Ce qui se passe

- **Le délai** lit le tempo d'Ableton : 1/16 à 1/1, pointés (D) et triolets (T). En
  ping-pong, le son entre à gauche et chaque répétition change de côté. Dans la boucle, un
  coupe-bas et un coupe-haut affinent les échos à chaque tour (dub), et une saturation douce
  empêche l'emballement même avec FEEDBACK à fond.
- **SHIFT** transpose chaque répétition (-12, -7, -5, +5, +7, +12) : les échos montent ou
  descendent en spirale. Le transpositeur est granulaire (deux têtes de lecture en fondu croisé).
- **La réverbe** est un réseau de 8 lignes de retard bouclées et mélangées par une matrice de
  Hadamard : la queue est dense et sans couleur métallique. DECAY règle le temps qu'elle met à
  perdre 60 dB (mesuré par les tests), DAMP éteint les aigus plus vite, MOD fait onduler les
  longueurs (chorus dans la queue).
- **SHIMMER** réinjecte la queue une octave au-dessus : la nappe monte vers le ciel.
- **FREEZE** fige la queue et les échos (le son entrant n'y entre plus) : un tapis infini
  pour poser le break.
- **PHASER** : 6 étages balayés de 150 Hz à 5 kHz, un aller-retour en 1/4 à 8 mesures,
  calé sur la position d'Ableton. Les canaux gauche et droit sont décalés d'un quart de tour.
- **DUCK** suit le volume du son sec, ou du kick en SIDECHAIN (attaque 2 ms, relâchement
  150 ms), par rapport à sa crête récente : effet creusé au maximum sur la crête, revenu à
  fond 12 dB plus bas. Il respire donc entre deux kicks, même à 128 BPM, et baisse l'effet
  d'autant : la voix ou le lead restent clairs, l'espace s'ouvre dès qu'ils se taisent.
- **MIX** : jusqu'à 50 %, le sec reste à fond et seul l'effet monte ; au-delà, le sec
  descend. À 100 %, que l'effet : idéal sur une piste de retour.

### Astuces

- Break trance : **TRANCE BREAK** sur le lead, puis automatise FREEZE sur le dernier temps
  avant le silence.
- Goa : **GOA SPIRAL** (échos pointés qui montent d'une quinte + phaser sur 4 mesures).
- Voix d'anthem : **ANTHEM VOCAL**, DUCK haut pour que les mots restent devant.

---

## Surge — riser calé sur le tempo

**En une phrase :** Surge fabrique la montée avant le drop (souffle qui s'ouvre, supersaw
qui grimpe, roulement de caisse claire qui accélère) et la fait tomber pile sur le premier
temps, avec un impact.

### Chemin du signal

```
AUTO : position d'Ableton ─► dernières LENGTH mesures de chaque PHRASE ─► progression 0 → 1
MIDI : note ─► LENGTH mesures à partir de la note ───────────────────────► progression 0 → 1
                                                                                │ CURVE
   ┌───────────────────────────┬─────────────────────────────┬─────────────────┤
 SOUFFLE                     SUPERSAW                      ROULEMENT          VOLUME, WIDTH
 bruit blanc, passe-bas      5 dents de scie, monte        RAMP : 1/4 → 1/8    qui grandissent
 START → END HZ, RESO        de PITCH UP demi-tons         → 1/16 → 1/32
                                                           GRID : 16 pas, x1 à x16
   └─────────── TREMOLO (qui accélère) ───────────────────┘
                                   │
                      fin de la montée ─► IMPACT (grave qui tombe + crash) ─► OUTPUT ─► limiteur
```

### Ce qui se passe

- **AUTO** (par défaut) : pendant la lecture, Surge regarde la mesure en cours. Une phrase
  fait 8, 16 ou 32 mesures (PHRASE) ; la montée occupe ses LENGTH dernières mesures et
  l'**IMPACT** tombe sur la mesure 1 de la phrase suivante, le drop. Rien à dessiner : pose
  Surge sur une piste et les montées arrivent toutes seules toutes les 16 mesures. Un saut de
  boucle au milieu d'une montée la coupe sans impact.
- **MIDI** : une note lance une montée de LENGTH mesures (au tempo du moment) qui part de
  cette note ; la relâcher avant la fin la coupe, sans impact.
- **CURVE** façonne la progression : 0 = régulière, à fond = lente au début puis tout
  s'emballe sur la fin. Le volume part de -24 dB, la largeur stéréo s'ouvre avec la montée.
- **Le roulement**, en **RAMP**, frappe à la noire sur la première moitié, puis à la croche,
  à la double-croche et à la triple-croche sur le dernier huitième (40 coups sur 4 mesures,
  comptés par les tests), de plus en plus fort et de plus en plus aigu.
- En **GRID**, c'est toi qui places les coups : 16 pas étalés sur la montée (sur 4 mesures,
  1 pas = 1 temps), chacun OFF ou 1, 2, 4, 8, 16 coups. Un seul pas en x16 = un roulement
  intense sur ce seul temps. Le menu **PATTERNS...** remplit la grille d'un coup.
  **BUILD** à 100 % fait grandir le roulement avec la montée ; à 0 %, il est fort dès le
  début. **PITCH** et **DECAY** règlent la caisse claire.
- **TREMOLO** hache souffle et supersaw avec un tremolo qui accélère de la noire à la
  triple-croche.
- **KEY** donne la note de départ de la supersaw en AUTO ; **KEY LINK** prend la tonalité
  envoyée par Anthem.

### Astuces

- Trance : **TRANCE UPLIFTER - 8 BARS** (supersaw large), DROP EVERY 16.
- Hardcore : **HARDCORE BUILD - 16 BARS** (phrase de 32, montée de 4 octaves).
- Un seul roulement serré juste avant le drop : **GRID - BIG ROLL ON LAST BEAT**.
- Juste l'impact sur chaque drop : **IMPACT ONLY (NO RISE)**.
- Ta phrase ne commence pas sur la mesure 1 ? Passe en MIDI NOTE et pose une note longue de
  RISE LENGTH mesures dans le clip, finie pile sur le drop.

---

## Pump — compresseur sidechain

**En une phrase :** Pump baisse le son d'une piste quand le kick frappe (ou quand une courbe
dessinée le dit), pour que basse et nappes laissent la place au kick et « pompent » au tempo.
C'est aussi un compresseur complet pour une piste ou un bus.

```
 piste ──────────────────► retard (LOOKAHEAD) ─► [ 3 bandes : LOW / MID / HIGH ] ─► MAKEUP ─► MIX ─► OUTPUT
                                                       ▲ réduction de gain (dB)
 sidechain (kick) ─┐                                   │   × part de chaque bande
  ou la piste    ──┴► HPF / LPF ─► PEAK / RMS ─► seuil / ratio / knee ─► attaque / relâchement ─┐
                       (LISTEN)                                                                ├─► somme
 tempo / note MIDI / kick détecté ─► courbe dessinée (RATE, DEPTH) ────────────────────────────┘
```

### Ce qui se passe

- **SOURCE** : ce qui fait réagir le compresseur. **AUTO** (défaut) prend l'entrée sidechain
  dès qu'un son y arrive, sinon la piste elle-même ; **INPUT** et **SIDECHAIN** forcent l'un
  ou l'autre. L'en-tête de l'affichage dit ce qui est utilisé (« SIDECHAIN (AUCUN SIGNAL) » si
  le sidechain est choisi mais muet). Brancher le kick : déplie le plugin dans Ableton
  (triangle à gauche du titre), section *Sidechain*, choisis la piste du kick.
- **Compresseur** : au-dessus de **THRESHOLD**, chaque dB en trop n'en donne plus que
  1/**RATIO** (à fond : LIMIT). **KNEE** arrondit le passage autour du seuil. **ATTACK** et
  **RELEASE** règlent la vitesse de la compression : attaque courte + relâchement de 100 à
  250 ms = le pompage classique. **PEAK** réagit à chaque crête (kick), **RMS** au volume moyen
  (bus). **MAKEUP** rend le volume perdu.
- **LOOKAHEAD** (0 à 10 ms) retarde le son pour que la compression soit déjà là quand
  l'attaque arrive. Ableton compense ce retard tout seul.
- **DETECTOR** : **HPF** et **LPF** filtrent seulement le signal qui déclenche (pas le son).
  LPF vers 150 Hz = ne réagir qu'au kick d'une boucle de batterie. **LISTEN** fait entendre ce
  signal filtré pour le régler.
- **DUCK** : une courbe de volume dessinée (glisser les points, clic = ajouter, double-clic =
  supprimer, ou une forme du menu **SHAPE** : CLASSIC, HARD, SMOOTH, LATE, BOUNCE, SAW, GATE),
  qui dure **RATE** (1/16 à 1 mesure) et creuse jusqu'à **DEPTH**. **TRIGGER** dit quand elle
  repart : **TEMPO** (en boucle, calée sur Ableton, sans rien brancher), **MIDI** (à chaque
  note reçue : envoie un clip MIDI de kicks), **KICK** (à chaque coup qui dépasse **KICK THR**
  dans le grave du signal de détection ; un kick saturé dont la queue reste à fond est
  reconnu au creux que fait chaque nouveau coup). Le ducking s'ajoute au compresseur ; mets RATIO à 1 pour
  n'avoir que la courbe.
- **MULTIBAND** coupe le son en 3 bandes (filtres Linkwitz-Riley : sans réduction, le son
  ressort à l'identique). **LOW / MID / HIGH** disent quelle part de la réduction chaque bande
  prend : 100 % / 25 % / 0 % = la basse se creuse sous le kick, les aigus restent fixes.
- **MIX** mélange son d'origine et son compressé (compression parallèle).
- **L'affichage** fait défiler l'entrée (gris), la sortie (violet) et la réduction de gain
  (ligne violette qui descend du haut) sur ~4 s, avec le seuil en pointillé. À droite : la
  courbe de transfert (le point blanc = le niveau détecté en ce moment) et les mètres IN /
  GR / OUT.

### Astuces

- Le sidechain classique : **KICK SIDECHAIN** sur la basse, le kick en sidechain.
- Pas envie de brancher quoi que ce soit : **PUMP 1/4** (courbe calée sur le tempo).
- Garder les aigus de la nappe : **BASS ONLY** (seul le grave se creuse).
- Kick dans une boucle de batterie : **KICK TRIGGER**, LPF bas, ajuste KICK THR.
- Psytrance : **PSY ROLL** (creux à la double-croche, sur le grave seulement).
- Bus de batterie : **BUS GLUE** ; compression parallèle « New York » : **NY PARALLEL**.

---

## Surge FX — build-up sur ta piste

**En une phrase :** Surge FX fait monter la tension sur la piste où il est inséré (ton lead,
tes accords, le bus entier) pendant les dernières mesures de chaque phrase, puis rend le son
intact pile sur le drop.

- **Quand** : mêmes règles que Surge. En AUTO, la montée remplit les RISE LENGTH dernières
  mesures de chaque phrase ; **SKIP**, **EVERY** et **ARMED** choisissent les phrases
  concernées. En MIDI NOTE, une note tenue lance la montée.
- **HP TO** : un passe-haut monte de 20 Hz jusqu'à cette fréquence (**RESO** le fait siffler).
- **WASH** : de plus en plus de réverbe (**SIZE** règle la salle) ; sa queue continue de
  sonner après le drop.
- **CHOP** : un hachage en volume qui accélère vers la fin.
- **GAP** : un blanc juste avant le drop (1/2 temps à 1 mesure), le classique « silence puis
  boum ».
- **CURVE** règle la forme de la montée (lente au début ou régulière). Hors montée, le son passe
  tel quel.

---

## Étau — compresseur à trois bandes

**En une phrase :** Étau coupe une instru en graves, médiums et aigus, et compresse chaque bande
séparément. Chaque bande choisit ce qui la déclenche : son propre signal, une autre piste, ou le tempo.

```
 instru ─► graves / médiums / aigus (Linkwitz-Riley 24 dB/oct, phases alignées) ─► réduction + GAIN par bande ─► somme ─► MIX ─► SORTIE
                      │                                                                 ▲
                      ├─ BANDE : son propre niveau ─────────┐                           │
 sidechain ─► ÉCOUTE (bas / haut) ─ SIDECHAIN, G ou D ───────┴► SEUIL / RATIO ─► limite RÉDUC. MAX ─► ATTAQUE / RETOUR
 position du morceau ─► POMPE (vitesse, courbe à 4 points) ─────────────────► x RÉDUC. MAX ────────────────┘
```

### Ce qui se passe

- **Les bandes sont indépendantes** : les graves peuvent se compresser sur eux-mêmes pendant que les
  médiums suivent la voix. Sans compression, la somme des trois bandes garde un volume plat.
- **RÉDUC. MAX** limite la baisse avant l'attaque et le retour : elle n'est jamais dépassée.
- **ATTAQUE et RETOUR** disent le temps pour faire 90 % du chemin. Avec **RETOUR SUR** 1/4, la bande est
  donc remontée quand la noire suivante arrive, même si le tempo change.
- **SIDECHAIN G / SIDECHAIN D** n'écoutent qu'un côté : la voix à gauche et le kick à droite d'une même
  piste de renvoi peuvent creuser deux bandes différentes. Avec un sidechain mono, c'est pareil des deux côtés.
- **POMPE** : la bande baisse en rythme sans sidechain, de 1/16 à une mesure. La vitesse et les quatre points
  de la courbe sont communs aux trois bandes, la profondeur est la RÉDUC. MAX de chacune. La position vient
  d'Ableton à chaque bloc : elle reste calée après un saut ou un changement de tempo, et revient à 0 dB à l'arrêt.
- **SUIVEUR 303** (bande des médiums) : 31 filtres au sixième d'octave cherchent la résonance entre 300 Hz et
  5 kHz, et les deux coupures la suivent ensemble, une octave autour, en 30 ms. Sans pic net (6 dB au-dessus
  du reste), la bande reste où elle est.
- **SEUIL AUTO** écoute 10 s de son (le silence ne compte pas), puis rejoue la compression sur ce
  qu'il a entendu pour trouver le seuil où les passages forts atteignent tout juste la RÉDUC. MAX.
- **DIFFÉRENCE** fait entendre ce qui est retiré. **BYPASS** rejoue le son d'origine au même volume
  perçu que le son traité.
- **Aucune latence**. Le son d'origine du MIX passe par les mêmes filtres : pas de creux de phase.
- **Une bande étroite baisse un peu moins que sa RÉDUC. MAX** : avec « PLACE À LA VOIX » (2 à 4 kHz),
  les pentes des filtres se recouvrent, et 3 dB de réduction donnent environ 2 dB au centre.

### Presets

**PLACE A LA VOIX** (la voix en sidechain creuse 2-4 kHz, à utiliser avec Larynx), **KICK / BASSE** (le
kick en sidechain creuse le grave), **DOMPTER LA 303** et **COLLER LE BUS**. Le seuil dépend de chaque
morceau : règle-le à la main ou avec SEUIL AUTO.

## Larynx — chaîne voix

**En une phrase :** Larynx rend une voix claire, stable et un peu sale avec cinq boutons, dans l'ordre
du signal. À 0 %, un bouton ne change rien.

```
 voix ─► CALIBRAGE ─► CLEAN ─► DE-ESS (1) ─► LEVEL ─► DIRT (x4) ─► AIR ─► DE-ESS (2) ─► calibrage inverse ─► (+ THROW) ─► MIX ─► SORTIE
```

### Ce qui se passe

- **CLEAN** : coupe-bas de 24 dB/oct qui monte de 20 à 200 Hz, et creux de 6 dB au plus autour de
  300 Hz, seulement quand cette zone ressort.
- **DE-ESS** compare les 5-9 kHz au son entier : un « s » se repère donc pareil sur une voix faible ou
  forte. Deux passages de 5 dB au plus, un avant LEVEL et un après AIR.
- **LEVEL** : un compresseur rapide 4:1 pour les pics, puis un lent 2:1 qui lisse. 12 dB au plus à eux deux.
- **DIRT** : jusqu'à 30 dB de drive, suréchantillonné 4 fois, à volume compensé. Grain **CHAUD** (doux,
  harmoniques paires), **CRUNCH** (coude franc, haut-médium en avant) ou **GABBER** (écrêtage dur avec repli).
- **AIR** : cloche large à 3 kHz (+4 dB) et plateau à 10 kHz (+6 dB).
- **CALIBRER** écoute 10 s de voix (les silences ne comptent pas), règle le niveau d'entrée et le compense
  en sortie. Le volume ne bouge pas, mais les presets réagissent pareil sur toutes les voix.
- **DIFFÉRENCE** fait entendre ce que Larynx change ; **BYPASS** rejoue l'original au même volume perçu.
- **Latence** : 38 échantillons (moins de 1 ms), déclarée à Ableton. Le son sec du MIX est recalé dessus.
- **THROW** : tant qu'il est enfoncé, la voix entre dans un delay calé au tempo (1/8, 1/4 ou 1/4 pointé),
  filtré de 300 Hz à 4 kHz et sali avec le grain choisi. Relâché, les répétitions finissent seules. Clic droit
  pour ses réglages. Sans THROW, rien ne tourne et le son ne change pas d'un bit.
- Le rappel « Instru dégagée à 2-4 kHz ? » ouvre les réglages conseillés pour l'instru, à faire avec Étau.
  C'est aussi un **voyant** : gris sans Étau dans le projet, orange si aucun Étau n'a baissé les 2-4 kHz
  pendant les 10 dernières secondes de voix, vert s'il les a baissés d'au moins 1 dB. Les deux plugins se
  parlent par une petite mémoire partagée (`shared/src/EtauLink.cpp`) que le fil audio ne touche jamais.

### Presets

**VOIX BRUTE**, **ACAPELLA RAP**, **HARDCORE** (grain GABBER) et **TRANCE**. Ni SORTIE ni le calibrage ne
changent quand on charge un preset.

## Brancher MIDI et sidechain dans Ableton

| Plugin | Ce qu'il peut recevoir | Comment le brancher |
|---|---|---|
| Acid303, Hammer, Anthem, Hoover, Euclide | Notes MIDI | Ce sont des instruments : la piste MIDI joue directement dessus. |
| Anthem → un autre synthé | Le MIDI produit par Anthem | Sur la piste du synthé : *MIDI From* = la piste d'Anthem, puis « RAVIE Anthem ». |
| Euclide → un Drum Rack | Le MIDI produit par Euclide | Sur la piste du Drum Rack : *MIDI From* = la piste d'Euclide, puis « RAVIE Euclide ». |
| AcidFilter, Shred, Rift | Notes MIDI (déclenchement, effets au clavier, KEYS) | Sur une piste MIDI : *MIDI To* = la piste de l'effet, puis le nom du plugin. |
| Pump | Notes MIDI (TRIGGER MIDI : chaque note relance la courbe) | Sur une piste MIDI : *MIDI To* = la piste de Pump, puis « RAVIE Pump ». |
| Strobe, AcidFilter, Orbit, Pump | Sidechain (le kick) | Déplie le plugin (triangle à gauche du titre), section *Sidechain*, choisis la piste du kick. |
| Verdict (page KICK / BASS) | Sidechain (la piste à comparer) | Verdict sur la basse, *Sidechain* = la piste du kick. |
| Surge FX, Shred (geste F / F#) | Notes MIDI | Sur une piste MIDI : *MIDI To* = la piste de l'effet, puis le nom du plugin. |
| Rift | Pédale de sustain (CC64) | Sur la piste MIDI branchée vers Rift : la pédale fait FREEZE. |

Ableton n'accepte pas les « effets MIDI » au format VST3 : c'est pour ça qu'Anthem et Euclide
sont des instruments qui produisent aussi du MIDI, et que leurs notes se récupèrent avec *MIDI From*.

## Récupérer les plugins compilés

Pas besoin de compiler soi-même :

- **Dernière version de dev** : onglet *Actions* du repo → dernier build vert → section
  *Artifacts* → `RAVIE-plugins-Windows` (contient l'installeur `RAVIE-plugins-Setup.exe`
  et le zip des VST3).
- **Versions publiées** : onglet *Releases*. Pour en publier une :
  `git tag v0.1.0 && git push origin v0.1.0` (compile Windows + Mac et crée la release).

Instructions d'installation : [`docs/LISEZMOI-installation.txt`](docs/LISEZMOI-installation.txt).
Prism Live (appli autonome, DMX, MIDI, mapping) : [`docs/PRISM-LIVE-guide-de-test.md`](docs/PRISM-LIVE-guide-de-test.md).

## Structure

```
ravie-plugins/
├── libs/JUCE/            JUCE 8 (sous-module git)
├── shared/include/ravie/ code commun à tous les plugins
│   ├── dsp/              oscillateur PolyBLEP, filtres ladder / diode ladder, biquad,
│   │                     delay ping-pong, aléatoire lissé, limiteur de sécurité
│   └── ui/               look & feel RΛVIE, sélecteur à cases, potards / menus / rangée de pas,
│                         coque d'éditeur (presets, A/B, undo, zoom), infobulles
├── plugins/
│   ├── Acid303/          un dossier par plugin
│   ├── AcidFilter/
│   ├── Rift/
│   ├── Hammer/
│   ├── Shred/
│   ├── Strobe/
│   ├── Anthem/
│   ├── Verdict/
│   ├── Hoover/
│   ├── Euclide/
│   ├── Prism/
│   ├── Grind/
│   ├── Stab/
│   ├── Orbit/
│   ├── Surge/
│   └── Pump/
├── installer/            script Inno Setup de l'installeur Windows
├── tools/                outils de dev : rendu WAV hors-ligne + capture de l'UI
└── .github/workflows/    compilation automatique Windows / Mac
```

## Compiler en local (Windows)

Prérequis : [Visual Studio 2022](https://visualstudio.microsoft.com/) (charge de travail
« Développement Desktop en C++ »), [CMake](https://cmake.org/) ≥ 3.22 et Git.

```bash
git clone --recurse-submodules https://github.com/CharlesDestombes/ravie-plugins
cd ravie-plugins
cmake -B build
cmake --build build --config Release --target ravie_vst3
```

Les VST3 sont dans `build/plugins/<Plugin>/<Plugin>_artefacts/Release/VST3/`.

Option `-DRAVIE_LTO=OFF` : désactive l'optimisation à l'édition de liens (compilation
nettement plus rapide, binaires très légèrement moins optimisés) — pratique pour itérer.

### Vitesse de la CI

La compilation GitHub utilise **sccache** (cache des fichiers compilés dans le cache
GitHub Actions) : après un premier build, seuls les fichiers modifiés sont recompilés.
La LTO n'est activée que sur les tags de version (`v*`), pas sur les builds de dev.
Une version *Standalone* (appli autonome) d'Acid303 existe aussi : cible `Acid303_Standalone`.

### Outil de rendu hors-ligne

```bash
cmake -B build -DRAVIE_BUILD_TOOLS=ON
cmake --build build --config Release --target Acid303Render
Acid303Render acid.wav 138 8            # 8 mesures à 138 BPM, pattern par défaut
Acid303Render acid.wav 140 8 --random   # pattern aléatoire
Acid303Render --ui capture.png          # capture de l'interface

AcidFilterRender out.wav 138 8 seq --dry dry.wav   # boucle de test filtrée (+ version sèche)
AcidFilterRender out.wav 138 8 input               # mode suiveur d'enveloppe
AcidFilterRender --ui capture.png

RiftRender out.wav 120 8 --dry dry.wav --ui capture.png   # boucle de test + capture du nuage
RiftRender out.wav 170 16 --stress --mix 1                # réglages extrêmes (test de stabilité)

HammerRender presets presets.wav          # une frappe de chaque preset d'usine
HammerRender loop loop.wav TERROR 200     # 4 mesures en 4/4 avec un preset
HammerRender ui capture.png "ROTTERDAM 95"
HammerRender stress                       # combinaisons extrêmes + rafales de notes
```

Chaque plugin a son outil de test dans `tools/` (rendu audio, vérifications chiffrées,
captures d'écran), par ex. `VerdictRender` vérifie l'étalonnage loudness (sinus 997 Hz),
le true peak et que la sortie reste intacte pendant un export. Les tests des nouveautés :

```bash
HammerRender tests              # rumble, couche importée, export WAV, dé par style
Acid303Render --tests           # chaînes de banques, ratchets, probabilité, delay, export MIDI
AcidFilterRender --tests        # modes LP / HP / BP, LFO, spread, sidechain
RiftRender --tests              # KEYS, gamme, freeze calé, duck, pad X/Y
```

Les outils de Shred, Strobe, Anthem, Verdict, Hoover, Euclide, Grind, Stab, Orbit, Surge et Pump
lancent leurs tests à chaque rendu :

```bash
HooverRender hoover.wav --ui capture.png 1   # justesse, glide, legato, poly, dés, état + une phrase par son d'usine
EuclideRender euclide.wav --ui capture.png 0 # motifs, calage, swing, accents, polyrythmie, choke, Play/Pause, pas cliquables, export MIDI + 2 mesures par kit
GrindRender grind.wav --ui capture.png      # silence, son sec recalé, réponse plate, AUTO GAIN, LISTEN, harmoniques, extrêmes + chaque réglage d'usine
StabRender stab.wav --ui capture.png        # hauteur REPITCH / STRETCH, durée, accords, reverse, one shot, 8 bits, WAV importé, vol de voix
OrbitRender orbit.wav --ui capture.png      # calage des échos, ping-pong, RT60, freeze, ducking, shift, queue qui s'éteint, stabilité
SurgeRender surge.wav --ui capture.png      # montée et impact calés sur la phrase, 40 coups de roulement, grille GRID (pas 16 seul = 8 coups dans le dernier temps, BUILD, PITCH), hauteur, relâchement, saut de boucle
PumpRender pump.wav --ui capture.png --demo demo.wav  # courbe statique, knee, sidechain, AUTO, filtre de détection, lookahead, release, ducking TEMPO / MIDI / KICK, multibande, LISTEN, MIX, état, mono, stabilité
EngineTest                                  # moteur commun d'Étau et Larynx, sans interface
EtauRender etau.wav --ui capture.png --demo demo.wav  # réponse plate, sidechain par bande, G / D, pompe, suiveur 303, réduction max, seuil auto, retour au tempo, clics, état, volume égal, A/B
LarynxRender larynx.wav --ui capture.png --demo demo.wav  # identique à zéro, chaque module, volume de Dirt, calibrage, différence, volume égal, clics, état, A/B, rappel, THROW, voyant
LarynxRender --watch 9 & EtauRender --live 5  # le voyant entre deux programmes : gris, orange, vert, gris
PrismRender captures/                        # son intact, détection, bandes, dossier d'images, anciennes sessions, texte, raccourcis clavier, limite de flashs, plein écran + captures des scènes, des effets d'image, du calque et du texte
```

`PrismRender` ouvre une vraie fenêtre OpenGL : sous Linux sans écran, lance-le avec
`xvfb-run` et un gestionnaire de fenêtres (ex. `openbox`).

## Ajouter un nouveau plugin

1. Copier un plugin récent (ex. `plugins/Strobe`) vers `plugins/MonPlugin`, renommer les classes.
2. Son `CMakeLists.txt` tient en une ligne :
   `ravie_add_plugin(MonPlugin CODE Mon1 PRODUCT "RAVIE MonPlugin" CATEGORIES Fx SOURCES ...)`
   — **`CODE`** (4 caractères) doit être unique pour chaque plugin.
3. Ajouter `add_subdirectory(plugins/MonPlugin)` dans le `CMakeLists.txt` racine.

## Licences

- Code de RAVIE (plug-ins, Prism, Prism Live, outils) : **GNU AGPL v3**, voir [LICENSE](LICENSE).
  Chacun peut lire, modifier et redistribuer le code, à condition de garder la même licence et de
  fournir le code source de ce qu'il distribue.
- JUCE : utilisé sous AGPLv3 (licence libre de JUCE 8, compatible avec celle du projet).
- Ableton Link (`libs/link`) : GPLv2 ou ultérieure, compatible avec l'AGPLv3.
- SDK VST3 de Steinberg (fourni par JUCE) : licence MIT (depuis la version 3.8).
- Spout (`libs/spout`) : BSD 2 clauses, voir `libs/spout/LICENSE`.
- QR Code generator de Project Nayuki (`libs/qrcodegen`) : MIT.
- Police JetBrains Mono : SIL Open Font License, voir `plugins/Prism/Resources/fonts/OFL-JetBrainsMono.txt`.
- Vignettes des motifs laser (`plugins/Prism/Resources/laser-motifs.jpg`) : tirées d'une vidéo filmée par l'auteur.
