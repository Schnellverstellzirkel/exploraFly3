#!/usr/bin/env bash
# Local video and native CPU tests. All intermediates are numerical logs.
set -euo pipefail
out=.cache/rhythm/meta
src=research/rhythm
build=${BUILD:-build-rhythm}
mkdir -p "$out"
export PYTHONPATH="$out/lib${PYTHONPATH:+:$PYTHONPATH}"
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1
cpu=()
if [[ -x .cache/reserved ]]; then
    cpu=(env FLY_JOB=cpu .cache/reserved)
fi

if [[ ${1:-} != --reuse ]]; then
    for start in 0 960 1920 2880 3840 4800; do
        stop=$((start+960))
        if ((start == 4800)); then stop=5832; fi
        "${cpu[@]}" python3 "$src/glasses.py" "$start" "$stop"
    done
    "${cpu[@]}" python3 "$src/glasses_panel.py"
    "${cpu[@]}" python3 "$src/glasses_track.py" 118 149
fi

"${cpu[@]}" make -s -j2 -f Makefile -f "$src/lab.mk" BUILD="$build" "$build/rhythm-glasses"
"${cpu[@]}" "$build/rhythm-glasses" assets/olden.efh assets/fjord.efh assets/skye.efh >"$out/game.csv"
"${cpu[@]}" python3 "$src/glasses_stats.py" "$build/rhythm-glasses"
