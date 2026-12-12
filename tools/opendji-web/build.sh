#!/usr/bin/env bash
# Build the OpenDJI field client: bundle app.js + copy static files into dist/.
# Requires: esbuild (apt install esbuild), node + npm deps (@yume-chan/*).
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"
[ -d node_modules ] || npm install --no-fund --no-audit @yume-chan/adb @yume-chan/adb-daemon-webusb @yume-chan/adb-credential-web
mkdir -p dist
esbuild app.js --bundle --format=esm --outfile=dist/bundle.js --log-level=warning
cp index.html style.css dist/
echo "built: $DIR/dist/"
