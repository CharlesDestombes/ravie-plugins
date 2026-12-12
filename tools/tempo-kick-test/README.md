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
