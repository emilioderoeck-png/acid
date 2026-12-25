#!/bin/sh
# Renders every hero asset and both previews.  ./build.sh [supersample, default 4]
set -e
cd "$(dirname "$0")"
mkdir -p build ../shots ../Assets
g++ -O3 -march=native -std=c++17 chrome.cpp -o build/chrome
g++ -O3 -march=native -std=c++17 fluid_dump.cpp -o build/fluid_dump
python3 typeface.py
python3 specimen.py
python3 rim.py "${1:-4}"
python3 background.py
python3 preview.py
