#!/bin/sh
# Builds universal.kicad_pcb from the schematic: netlist, placement, hand routes, Freerouting, planes, DRC.
#   FREEROUTING_JAR=/path/to/freerouting-2.5.0.jar ./build_pcb.sh [RUNS]
# Freerouting gives the same result for the same input, so RUNS (default 8) runs go in parallel with
# other via and ripup costs; the board with the fewest DRC errors, then the fewest vias, is kept.
# Overwrites the board: changes belong into gen_schematic.py, place_pcb.py and route_pcb.py.
set -e
cd "$(dirname "$0")"
: "${FREEROUTING_JAR:?set FREEROUTING_JAR to the Freerouting jar (github.com/freerouting/freerouting)}"
[ -f "$FREEROUTING_JAR" ] || { echo "$FREEROUTING_JAR not found"; exit 1; }
RUNS=${1:-8}
K="flatpak run --command=kicad-cli org.kicad.KiCad"
P="flatpak run --command=python3 org.kicad.KiCad"
python3 gen_schematic.py
$K sch erc --severity-all -o erc.rpt universal.kicad_sch >/dev/null
$K sch export netlist -o universal.net universal.kicad_sch >/dev/null
python3 ../tools/check_nets.py
$P place_pcb.py
$P route_pcb.py prepare
mkdir -p runs
cp universal.kicad_pcb runs/prepared.kicad_pcb
COSTS="50 35 70 25 100 40 60 30 80 45 20 90"
for i in $(seq 1 "$RUNS"); do
    c=$(echo $COSTS | cut -d' ' -f$(( (i - 1) % 12 + 1 )))
    sed -e "s/(via_costs [0-9]*)/(via_costs $c)/" \
        -e "s/(start_ripup_costs [0-9]*)/(start_ripup_costs $((80 + 10 * i)))/" universal.dsn > "runs/$i.dsn"
    rm -f "runs/$i.ses"
    java -jar "$FREEROUTING_JAR" --gui.enabled=false -de "runs/$i.dsn" -do "runs/$i.ses" -mp 100 \
        > "runs/$i.log" 2>&1 &
    [ $((i % 12)) -eq 0 ] && wait        # at most 12 at once (memory)
done
wait
best=""
best_score=999999
for i in $(seq 1 "$RUNS"); do
    [ -f "runs/$i.ses" ] || { echo "run $i: Freerouting failed, see runs/$i.log"; continue; }
    cp runs/prepared.kicad_pcb universal.kicad_pcb
    cp "runs/$i.ses" universal.ses
    $P route_pcb.py import > "runs/$i.import.log" 2>&1 || { echo "run $i: import failed"; continue; }
    $K pcb drc --severity-error -o "runs/$i.drc.rpt" universal.kicad_pcb >/dev/null
    errors=$(grep -c "^\[" "runs/$i.drc.rpt" || true)
    vias=$($P -c "import pcbnew; print(sum(1 for t in pcbnew.LoadBoard('universal.kicad_pcb').GetTracks() if t.GetClass() == 'PCB_VIA'))" 2>/dev/null | tail -1)
    score=$((errors * 1000 + vias))
    echo "run $i: $errors DRC errors, $vias vias"
    if [ "$score" -lt "$best_score" ]; then
        best=$i
        best_score=$score
        cp universal.kicad_pcb runs/best.kicad_pcb
    fi
done
[ -n "$best" ] || exit 1
cp runs/best.kicad_pcb universal.kicad_pcb
cp "runs/$best.ses" universal.ses
cp "runs/$best.drc.rpt" drc.rpt
echo "kept run $best"
! grep -q "^\[" drc.rpt
