#!/bin/sh
# Rebuild everything: schematic, board, routing, checks, production files.
# Usage: ./build.sh path/to/freerouting.jar    (needs KiCad 10 and Java)
# Overwrites manual edits: once you edit the board in KiCad, stop using this script and run only the part after "checks".
set -eu
cd "$(dirname "$0")"
APP=/Applications/KiCad/KiCad.app/Contents
PY=$APP/Frameworks/Python.framework/Versions/Current/bin/python3
CLI=$APP/MacOS/kicad-cli
N=buddy-carrier
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
# stock library tables, so the checks also work when KiCad was never opened on this computer
export KICAD_CONFIG_HOME="$T/config"
mkdir -p "$T/config/10.0" && cp "$APP"/SharedSupport/template/*-lib-table "$T/config/10.0/"
export KICAD10_SYMBOL_DIR=$APP/SharedSupport/symbols KICAD10_FOOTPRINT_DIR=$APP/SharedSupport/footprints KICAD10_TEMPLATE_DIR=$APP/SharedSupport/template
quiet() { "$@" 2>"$T/err" || { cat "$T/err" >&2; return 1; }; }

quiet "$PY" generate.py sch
quiet "$PY" generate.py pcb "$T/b.dsn"
# routed without network access and with usage statistics off
sandbox-exec -p '(version 1)(allow default)(deny network*)' java -Djava.awt.headless=true -jar "$1" -de "$T/b.dsn" -do "$T/b.ses" -mp 40 -da --gui.enabled=false > "$T/route.log" 2>&1 || true
grep -iE 'unrouted|incomplete|score' "$T/route.log" | tail -2
quiet "$PY" generate.py finish "$T/b.ses"

# ---- checks ----
quiet $CLI sch erc --severity-all -o "$T/erc.rpt" $N.kicad_sch; sed -n "/^\*\*\*/,\$p" "$T/erc.rpt"
quiet $CLI pcb drc --severity-all --schematic-parity -o "$T/drc.rpt" $N.kicad_pcb; cat "$T/drc.rpt"

# ---- output ----
rm -rf output && mkdir -p output/gerbers
quiet $CLI sch export pdf -o output/schematic.pdf $N.kicad_sch
quiet $CLI pcb export gerbers -l F.Cu,B.Cu,F.Mask,B.Mask,F.SilkS,B.SilkS,F.Paste,B.Paste,Edge.Cuts --subtract-soldermask -o output/gerbers/ $N.kicad_pcb >/dev/null
quiet $CLI pcb export drill -o output/gerbers/ --excellon-separate-th $N.kicad_pcb >/dev/null
quiet $CLI sch export bom --exclude-dnp --fields 'Reference,Value,Footprint,${QUANTITY}' --labels 'Refs,Value,Footprint,Qty' --group-by Value,Footprint -o output/bom.csv $N.kicad_sch >/dev/null
quiet $CLI pcb export pos --format csv --units mm --side both --exclude-dnp --smd-only -o output/positions.csv $N.kicad_pcb >/dev/null
(cd output/gerbers && zip -q ../gerbers.zip ./*) && rm -rf output/gerbers
for s in top bottom; do quiet $CLI pcb render --side $s --quality basic --background transparent -w 2400 --height 2400 -o output/$s.png $N.kicad_pcb >/dev/null; done
ls output
