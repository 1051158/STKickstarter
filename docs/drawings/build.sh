#!/bin/sh
# Rebuild all PDFs in pdf/. Needs Blender, KiCad 10, Google Chrome and python3 with Pillow.
set -eu
cd "$(dirname "$0")"
BLENDER=$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)
CLI=$(command -v kicad-cli || echo /Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli)
HW=../../hardware/carrier-pcb/buddy-carrier
CASE=../../assets/3d/enclosure
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

"$BLENDER" -b $CASE/enclosure.blend -P $CASE/views.py -- "$T/views.json" >/dev/null
python3 case.py "$T/views.json"

layer() { name=$1; shift; "$CLI" pcb export svg --mode-single --page-size-mode 2 --exclude-drawing-sheet --black-and-white --drill-shape-opt 2 -o "$T/$name.svg" "$@" $HW.kicad_pcb >/dev/null; }
layer outline -l Edge.Cuts,F.Mask,F.SilkS
layer front -l F.Cu,F.Mask,Edge.Cuts
layer back --mirror -l B.Cu,B.Mask,Edge.Cuts
layer assembly --mirror -l B.SilkS,B.Mask,Edge.Cuts
"$CLI" sch export svg --exclude-drawing-sheet --no-background-color -o "$T" $HW.kicad_sch >/dev/null
python3 pcb.py "$T"

python3 poster.py
