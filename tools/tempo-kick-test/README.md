# Banc d'essai : kick et tempo de Prism Live

Teste `plugins/Prism/Source/Analyzer.h` (reconnaissance du kick) et `TempoDetector.h` (tempo AUTO + `TempoFollower`)
sans JUCE, sous Linux ou Mac, sur 14 boucles synthétiques réalistes (techno avec basse roulante, basse en
contretemps aussi forte que le kick, house au sub pompé par le sidechain, psytrance K-B-B-B, rumble, break
de 8 mesures puis drop, breakbeat, vinyle pitché à 126,6 très faible avec souffle, enchaînement 128 -> 131,
hard techno, kick sourd sous une basse acide, volume baissé par le DJ, dub techno, intro sans rythme).

    ./build.sh                       # compile (c++ -std=c++17)
    ./tempo-kick-test                # tableau : kicks trouvés / faux / manqués, BPM affiché, erreur, calage des temps
    ./tempo-kick-test --check        # code de sortie 1 si un scénario sort des seuils
    ./tempo-kick-test --wav /tmp/x   # écrit aussi les boucles en WAV pour les écouter
    BENCH_TRACE=techno128-break-drop ./tempo-kick-test   # détail d'un scénario (horloge, faux kicks, kicks manqués)
    ./build.sh /chemin/vers/anciens/en-tetes             # mesure une autre version (avant/après)
    ./tempo-kick-test --sans-grille  # pire cas : aucune grille des temps (ni hôte, ni tempo détecté)
    ./tempo-kick-test --sens 0.01    # bouton SENS de Prism (0 à 1, 0.5 par défaut)
    ./tempo-kick-test --calibrer     # bouton CALIBRER (KickCalibration.h) : SENS choisi sur 10 s de chaque boucle, à 3 volumes
    ./tempo-kick-test --reel morceau.wav [--verite real/morceau-verite.txt]   # morceau réel (WAV ou f32 brut 48 kHz)

Morceau réel : `real/fem6-verite.txt` donne les 272 vrais kicks de « FEM 6 » de Charles (141 BPM, relevés hors
ligne). Le son n'est pas dans le dépôt : `ffmpeg -i "FEM 6 - 2026-10-10.mp3" -ac 1 -ar 48000 -f f32le fem6.f32`.
Un enregistrement fait avec RÉGLAGES > SON > ENREGISTRER 30 S se passe directement (sans vérité : kicks par minute
et BPM trouvé). Colonne `secours` : temps où le filet de sécurité ferait battre les lumières sur l'horloge.

Colonnes : `faux` = kick annoncé là où il n'y en a pas (souvent la basse) ; `break` = faux kicks pendant le break ;
`err moy` / `err max` = écart entre le BPM de l'horloge et le vrai (après 12 s) ; `<0.1%` = part du temps à moins
de 0,1 BPM ; `cal ms` = écart moyen entre les temps de l'horloge et les vrais temps ; `cale a` = dernier moment
où l'horloge n'était pas calée.

## Avant / après (2026-12-12)

| | avant | après |
|---|---|---|
| Faux kicks (13 boucles rythmées) | 1720 pour 1631 kicks (105 %) | 131 (8 %), dont 129 sur la boucle « kick sourd sous une basse acide » ; 2 sur les 12 autres (0,1 %) |
| Kicks manqués | 518 (32 %) | 136 (8 %), dont 129 sur la basse acide ; 7 sur les 12 autres (0,5 %) |
| Intro sans rythme | 42 faux kicks, tempo « calé » 44 % du temps | 4 faux kicks, jamais calé |
| BPM (erreur moyenne) | 0,1 à 48 BPM (psytrance trouvée à 96,7, breakbeat à 90,9, house à 120) | 0,000 à 0,03 BPM sur toutes les boucles |
| Calage des temps | 3 à 230 ms | 0,1 à 4 ms (breakbeat : temps parfois sur le contretemps) |

Limite connue : un kick sourd (peu de chute de hauteur) sous une basse acide plus forte que lui dans le grave
ET dans le médium n'est pas distingué ; le tempo reste exact, mais les « kicks » suivent une note de basse
par temps.

## Refonte du 2026-12-13 (retour de Charles : « les kicks ne sont plus jamais détectés »)

Cause : la version du 12 apprenait le « punch habituel » d'un kick sur tous les coups, dès l'intro ; sur un vrai
morceau (intro presque muette, puis master très fort) elle apprenait une valeur absurde et refusait ensuite tous
les kicks, sans jamais se corriger. En MANUEL / TAP, il n'y avait en plus aucune grille des temps.
Nouvelle décision, sans état qui puisse rester bloqué : force du coup (punch 100-300 Hz, borné par le grave),
contraste avec les coups des 1,5 dernières secondes, niveau des kicks reconnus (oublié de moitié en 60 s),
grille d'analyse calée sur le tempo détecté dans tous les modes, réancrage après 3 temps nets si le niveau change.

| FEM 6 (272 kicks, grosse basse) | version du 12 | refonte |
|---|---|---|
| AUTO : trouvés / faux | 114 / 138 (122 dans les breaks) | 265 / 10 (5 dans les breaks) |
| MANUEL (avant : sans grille) | 8 / 45 | comme AUTO (grille d'analyse) ; sans aucune grille : 263 / 2 |
| SENS à 1 % | (rien) | 267 / 3 |
| BPM | 141,00 | 141,00, tenu tout le morceau (breaks compris) |

Boucles synthétiques : toutes dans les seuils (`--check` OK). Le mix très dense est maintenant calé en tempo
(les kicks reconnus confirment le rythme). Limites : kick sourd sous basse acide (faux kicks) et mix écrasé où
le kick est noyé (presque rien de reconnu) ; dans ces cas le filet de sécurité fait battre les lumières sur
l'horloge.
