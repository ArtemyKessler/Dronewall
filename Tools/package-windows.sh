#!/usr/bin/env bash
# Packs the built plugin as Dronewall.zip: plugin, README, licence and source.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT; mkdir "$work/Dronewall"
cp -r build-win/Dronewall_artefacts/Release/VST3/Dronewall.vst3 "$work/Dronewall/"
sed 's/$/\r/' docs/README-Windows.txt > "$work/Dronewall/README.txt"; cp LICENSE "$work/Dronewall/LICENSE.txt"
mkdir "$work/Dronewall/source"; git ls-files -z --cached --others --exclude-standard | xargs -0 cp --parents -t "$work/Dronewall/source"
rm -f Dronewall.zip; (cd "$work" && zip -qr - Dronewall) > Dronewall.zip; ls -l Dronewall.zip
