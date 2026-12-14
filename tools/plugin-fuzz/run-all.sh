#!/bin/bash
# Passe tous les VST3 compilés au banc d'essai PluginFuzz (Linux, sous Xvfb si pas d'écran).
#   cmake -S . -B build -DRAVIE_BUILD_TOOLS=ON && cmake --build build --target ravie_vst3 PluginFuzz
#   tools/plugin-fuzz/run-all.sh [--quick]
# Résultats : build/fuzz/<plug-in>.log ; les lignes PROBLEME sont à regarder.
# Pour enquêter sur un réglage : PluginFuzz <x.vst3> --set "Tone=383;Drive=12" [--sec 4] [--tail 2] [--wav out.wav]
set -u
cd "$(dirname "$0")/../.."
F=build/tools/plugin-fuzz/PluginFuzz_artefacts/Release/PluginFuzz
mkdir -p build/fuzz
for v in build/plugins/*/*_artefacts/Release/VST3/*.vst3; do
  n=$(basename "$v" .vst3 | tr ' ' '_')
  timeout 1200 "$F" "$v" "$@" > "build/fuzz/$n.log" 2>&1
  echo "$n : $(grep -c '^PROBLEME' "build/fuzz/$n.log") probleme(s)"
done
