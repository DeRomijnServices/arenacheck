#!/bin/bash
# run.sh <folder> [seconds]: the fixed search for the film, chosen on 22 December 2026, before we knew any result of twenty minutes. Without a second word: 1200 seconds, and that is the real run.
# Four starting bridges that we drew (arch, under, over, hanging), starting number 1, one process each, at the same time on one computer, with the same eight hundred coins and all three materials.
# S = the strongest of the four. N = how many bridges were really calculated together (the fifth number on each line).
# Every process also writes down what it built on the way (spoor-*.txt) and where it started (begin-*.txt): the film shows those, so they come from the same run as S and N.
set -e; d=$1; s=${2:-1200}; mkdir -p "$d"; echo "$s" > "$d/seconds.txt"; for f in arch under over hang; do SPOOR=1 ./search find rules.txt $f 1 $s wsc > "$d/$f.txt" 2> "$d/spoor-$f.txt" & done; wait
for f in arch under over hang; do SHOW=1 ./search find rules.txt $f 1 1 wsc 2>/dev/null > "$d/begin-$f.txt"; done
for f in arch under over hang; do echo "$f $(cut -d' ' -f1-5 "$d/$f.txt")"; done | tee "$d/uitkomst.txt" | awk '{if ($2 > s) s = $2; n += $6} END {print "S", s, "N", n}'
