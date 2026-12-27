#!/bin/bash
# Usage: ARC_BIN=hedge_bench (compile tools/net_sim/hedge_bench.cc with arc_net) ; head -c 48M /dev/urandom > sim.bin ; PSLOW=0.25 BIN=hedge_bench ./run_sweep.sh HEDGE(0|1) SEGS CHUNK_KB
# par.sh HEDGE SEGS CHUNK_KB  -> median/mean over 8 seeds run in parallel, each against its own fresh server
cd "$(dirname "$0")"
rm -f res_*.txt
for seed in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16; do
 ( PORT=$((20000+seed*10+RANDOM%9)); python3 throttled_server.py sim.bin 8 0.5 ${PSLOW:-0.25} 0.03 $seed $PORT >/dev/null 2>&1 & SP=$!; for i in $(seq 100); do (exec 3<>/dev/tcp/127.0.0.1/$PORT) 2>/dev/null && break; sleep 0.1; done
   ARC_OUT=out_$seed.bin ARC_HEDGE=$1 ARC_CHUNK_KB=$3 ./${BIN:-hedge_bench} $2 1 $PORT 2>&1 | sed -n 's/.*median \([0-9.]*\) s.*/\1/p' > res_$seed.txt; cmp -s sim.bin out_$seed.bin || echo CORRUPT$seed; kill $SP ) &
done; wait
cat res_*.txt | sort -n | awk '{a[NR]=$1; s+=$1} END{printf "median %.2f  mean %.2f  worst %.2f\n", a[int((NR+1)/2)], s/NR, a[NR]}'
