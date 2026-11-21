#!/bin/bash
# Rebuilds everything from params.json: the FreeCAD model and STEP, the overlap check,
# the preview pictures, the drilling templates, the glue-on cutting templates and the cut list (all in out/).
set -e
cd "$(dirname "$0")"
ENC_DIR=$PWD freecadcmd build_cad.py 2>&1 | sed 's/\x1b\[[0-9;]*m//g' | grep -E '^(parts|wrote|no overlaps|PROBLEMS|  )' || true
rm -f out/*.FCBak
ENC_DIR=$PWD freecadcmd check_fit.py 2>&1 | sed 's/\x1b\[[0-9;]*m//g' | grep -E '^\*\*Result|rror|Traceback' || true
# the GUI's own save, off-screen: without it FreeCAD opens every part hidden
ENC_FCSTD=$PWD/out/pytanyano_enclosure.FCStd QT_QPA_PLATFORM=offscreen timeout 180 freecad resave_gui.py 2>&1 | sed 's/\x1b\[[0-9;]*m//g' | grep -E '^gui resave|rror|xception' || true
rm -f out/*.FCBak
python3 templates.py
python3 glue_templates.py
python3 face_layers.py
ENC_DIR=$PWD freecadcmd check_templates.py 2>&1 | sed 's/\x1b\[[0-9;]*m//g' | grep -E 'template holes|^cut-outs|^part sizes|^  |rror|Traceback' || true
python3 render.py
python3 views.py
python3 shopping.py
