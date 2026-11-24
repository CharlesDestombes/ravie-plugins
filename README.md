# RΛVIE plugins

Collection de plugins VST3 maison pour Ableton (et tout autre DAW compatible VST3),
faits avec [JUCE](https://juce.com) en C++.

| Plugin | Type | Description |
|---|---|---|
| **Acid303** | Instrument | Synthé basse façon TB-303 (+ mods Devil Fish, delay) + séquenceur 16 pas, 8 patterns enchaînables, ratchets / probabilités, export MIDI |
| **AcidFilter** | Effet | Filtre diode ladder façon 303 (LP / HP / BP), enveloppe d'accent (séquenceur / MIDI / suiveur / sidechain), LFO, saturation |
| **Rift** | Effet | Nuage granulaire jouable au clavier + glitch + delay ping-pong + reverb, pad X/Y, gamme, freeze calé, ducking |
| **Hammer** | Instrument | Générateur de kick gabber / hardcore : pitch, queue, click, distorsions, couche d'attaque importée, rumble, dé par style, export WAV |
| **Shred** | Effet | Découpe d'acapella selon les transitoires + rafales (chop / roll / tape stop) calées sur le tempo, jouable au clavier MIDI |
| **Strobe** | Effet | Trance gate 32 pas (niveaux, ratchets, probabilités, swing, ping-pong, gate au-dessus d'une fréquence) + pump dessiné ou en sidechain |
| **Anthem** | Instrument + MIDI | Progressions d'accords eurodance, voicings, strum / humanize, swing, lift de tonalité, arpégiateur, sortie MIDI, clip MIDI à glisser + supersaw intégré |
| **Verdict** | Analyse | Référence calée sur le transport (volume aligné), écart spectral commenté + EQ suggérée, profils de genre, photos de versions, LUFS / true peak / LRA, carte du morceau, plateformes, stéréo / mono, simulations d'écoute, rapport PNG |

Tous les plugins partagent un bandeau commun : presets en fichiers `.ravie` à échanger,
comparaison A/B, annuler / rétablir, fenêtre redimensionnable (75 à 200 %), infobulles en français.

## Récupérer les plugins compilés

Pas besoin de compiler soi-même :

- **Dernière version de dev** : onglet *Actions* du repo → dernier build vert → section
  *Artifacts* → `RAVIE-plugins-Windows` (contient l'installeur `RAVIE-plugins-Setup.exe`
  et le zip des VST3).
- **Versions publiées** : onglet *Releases*. Pour en publier une :
  `git tag v0.1.0 && git push origin v0.1.0` (compile Windows + Mac et crée la release).

Instructions d'installation : [`docs/LISEZMOI-installation.txt`](docs/LISEZMOI-installation.txt).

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
│   └── Verdict/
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
le true peak et que la sortie reste intacte pendant un export.

## Ajouter un nouveau plugin

1. Copier un plugin récent (ex. `plugins/Strobe`) vers `plugins/MonPlugin`, renommer les classes.
2. Son `CMakeLists.txt` tient en une ligne :
   `ravie_add_plugin(MonPlugin CODE Mon1 PRODUCT "RAVIE MonPlugin" CATEGORIES Fx SOURCES ...)`
   — **`CODE`** (4 caractères) doit être unique pour chaque plugin.
3. Ajouter `add_subdirectory(plugins/MonPlugin)` dans le `CMakeLists.txt` racine.

## Licences

- Code JUCE utilisé sous la licence JUCE 8 *Starter* (gratuite sous un seuil de revenus).
- SDK VST3 de Steinberg sous licence MIT (depuis la version 3.8).
