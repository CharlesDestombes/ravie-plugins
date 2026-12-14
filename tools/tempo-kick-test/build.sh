#!/bin/sh
# Compile le banc d'essai (Linux / Mac, sans JUCE). Usage : ./build.sh [dossier des en-têtes à tester]
here=$(cd "$(dirname "$0")" && pwd)
src=${1:-$here/../../plugins/Prism/Source}
c++ -std=c++17 -O2 -I"$src" -I"$here/../../shared/include" -I"$here" "$here/Main.cpp" -o "$here/tempo-kick-test"
