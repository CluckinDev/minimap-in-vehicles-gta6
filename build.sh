#!/bin/sh
# Compiles the native module and puts the release archives in dist/.
set -eu
cd "$(dirname "$0")"
${CC:-cc} -shared -fPIC -O2 -s -Wall -Wextra -fvisibility=hidden minimap_voiture/src/minimap_voiture.c -o minimap_voiture/libminimap_voiture.so -lpthread
rm -rf dist
mkdir -p dist/pengvin
cp -r minimap_voiture dist/pengvin/
cp README.md LICENSE dist/pengvin/minimap_voiture/
if [ -d licenses ]; then cp -r licenses dist/pengvin/minimap_voiture/; fi
(cd dist/pengvin && zip -qrX ../minimap-in-vehicles-0.3.0-pengvin.zip minimap_voiture)
rm -rf dist/pengvin dist/vise
