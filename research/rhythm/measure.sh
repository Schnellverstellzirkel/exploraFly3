#!/usr/bin/env bash
# Run from the repository root. Read only the native luma plane, no rescaling.
set -euo pipefail
out=.cache/rhythm
src=research/rhythm
mkdir -p "$out"
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1
cpu=()
if [[ -x .cache/reserved ]]; then
    cpu=(env FLY_JOB=cpu .cache/reserved)
fi

for name in cuts track horizon arch; do
    "${cpu[@]}" g++ -std=c++20 -O3 -march=native -Wall -Wextra "$src/$name.cpp" -o "$out/$name"
done

measure() {
    local id="$1" tag="$2" start="$3" n="$4" helper="$5"
    shift 5
    local offset
    offset="$(awk -v start="$start" 'BEGIN{printf "%.6f", start*(1001/60000)}')"
    "${cpu[@]}" bash -o pipefail -ec '
        ffmpeg -v error -threads 2 -ss "$1" -i ".cache/footage/$2.mp4" -frames:v "$3" \
          -vf extractplanes=y -pix_fmt gray -threads 1 -f rawvideo - | "${@:4}"' \
        sh "$offset" "$id" "$n" "$out/$helper" "$@" > "$out/$tag"
}

measure 743229 743229.cuts 0 5115 cuts
measure 720624 720624.cuts 0 10800 cuts

patches() {
    measure "$1" "$2.csv" "$3" "$4" track "$3" "${@:5}"
}
# Co-ordinates of static hardware in each first frame. No helmet or horizon.
patches 743229 takeoff 120 1323 451 222 498 199 451 262 435 342 432 383
patches 743229 bank 1443 1210 450 224 449 264 433 344 430 385
patches 743229 approach 3990 1005 345 497 242 486 195 493 319 469
patches 720624 entry 0 112 326 113 357 203 388 277 415 339 464 396 492 441
patches 720624 turn 2998 162 283 108 282 195 285 270 295 338 310 399 363 501
patches 720624 steep 7993 157 317 70 317 165 330 250 348 319 370 385 390 443 420 494

for start in 180 4680; do
    measure 743229 "horizon-$start.csv" "$start" 300 horizon "$start"
done
for start in {0..9720..1080}; do
    measure 720624 "arch-$start.csv" "$start" 1080 arch "$start"
done
"${cpu[@]}" python3 "$src/stats.py"
