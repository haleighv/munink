#!/bin/bash
# regenerate, hand pre-route, fan out, autoroute (plus up to 3 incremental passes for leftovers),
# pour, and print the DRC summary
set -e
JAR=${FREEROUTING_JAR:-freerouting-2.0.1.jar}
python3 gen_sch.py > /dev/null
python3 gen_pcb.py > /dev/null
python3 preroute.py
python3 fanout.py | tail -1
cp munink.kicad_pcb munink_placed.kicad_pcb
for i in 1 2 3 4; do
  python3 -c "import route; route.py(route.STEP_EXPORT)"
  timeout 1400 java -jar "$JAR" --gui.enabled=false -de munink.dsn -do munink.ses -mp ${1:-100} > /tmp/fr.log 2>&1 || true
  python3 -c "import route; print(route.py(route.STEP_IMPORT))" | head -1
  n=$(python3 check.py | head -1 | grep -o "'unconnected_items': [0-9]*" | grep -o "[0-9]*$" || true)
  echo "pass $i: unconnected ${n:-0}"
  [ -z "$n" ] && break
done
python3 -c "import route; route.py(route.STEP_POUR)"
python3 check.py | head -${2:-20}
