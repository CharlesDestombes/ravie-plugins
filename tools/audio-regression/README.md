# Non-régression du son

La CI (job `audio` de `.github/workflows/build.yml`) compile les outils `tools/render-*`
sous Linux, lance leurs auto-tests, puis compare chaque WAV rendu à une **empreinte**
enregistrée dans `references/` :

- niveau RMS par tranche de 250 ms (tolérance 1 dB) : attaque, enveloppe, rythme ;
- crête du fichier (1 dB) ;
- spectre moyen en tiers d'octave de 31,5 Hz à 16 kHz (1,5 dB) : timbre, filtre, saturation ;
- rapport side / mid (2 dB) : largeur stéréo ;
- durée exacte.

On ne compare pas les échantillons un par un : le moindre changement de compilateur
les ferait bouger. Le hash des échantillons est quand même noté ; s'il change mais
que tout reste dans la tolérance, le rapport le signale sans échouer.

Les cas (outil, arguments, fichiers à comparer, tolérances) sont dans `cases.json`.

## En local

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRAVIE_BUILD_TOOLS=ON -DRAVIE_LTO=OFF
cmake --build build --target ravie_tools
python3 tools/audio-regression/check.py --build build           # compare
python3 tools/audio-regression/check.py --build build --only hammer
```

Sous Linux sans écran, le script lance lui-même Xvfb et openbox (Prism ouvre une
vraie fenêtre OpenGL). Dépendance Python : `numpy`.

## Quand le son change exprès

1. Vérifier à l'oreille : en cas d'échec, l'artifact **audio-rendus** de la CI contient les WAV.
2. Accepter le nouveau son : télécharger l'artifact **audio-nouvelles-references** et recopier
   ses fichiers dans `references/`, ou lancer en local
   `python3 tools/audio-regression/check.py --build build --update`, puis committer.

Les références actuelles ont été générées sous Linux (GCC, Ubuntu 24.04), comme la CI.

## Échecs connus

Un cas avec `"known_failure"` dans `cases.json` est affiché ⚠️ mais ne bloque pas la CI.
Retirer la clé une fois le bug corrigé.
