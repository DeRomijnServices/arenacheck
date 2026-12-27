# usage: rnd.sh secs base  "file T asym" ...
S=$1;B=$2;shift 2;i=0
for a in "$@"; do set -- $a; ./s $((B+i)) $S $2 $1 $3 > l$((B+i)) 2>&1 & i=$((i+1)); done; wait
j=$((B+i-1)); for k in $(seq $B $j); do grep DONE l$k; done | sort -k5 -n
