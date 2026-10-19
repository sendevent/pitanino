#!/bin/bash
# Rebuilds everything from params.json: the FreeCAD model and STEP, the overlap check,
# the preview pictures, the drilling templates and the cut list (all in out/).
set -e
cd "$(dirname "$0")"
ENC_DIR=$PWD freecadcmd build_cad.py 2>&1 | sed 's/\x1b\[[0-9;]*m//g' | grep -E '^(parts|wrote|no overlaps|PROBLEMS|  )' || true
rm -f out/*.FCBak
python3 templates.py
python3 render.py
