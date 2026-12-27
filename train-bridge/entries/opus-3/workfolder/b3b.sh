#!/bin/bash
# batch.sh prefix secs sym Tb  "start Ta"...
p=$1;t=$2;s=$3;tb=$4;shift 4;i=0
for a in "$@"; do set -- $a; i=$((i+1)); ./brsim3 $1 $p$i $((RANDOM)) $t $s $2 $tb > logg_$p$i & done; wait
for k in $(seq $i); do echo "$k: $(tail -1 logg_$p$k)"; done; date
