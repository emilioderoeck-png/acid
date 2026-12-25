#!/bin/sh
# Rebuilds the display face and its specimen sheet (shots/type_specimen.png).
set -e
cd "$(dirname "$0")"
python3 typeface.py
python3 specimen.py
