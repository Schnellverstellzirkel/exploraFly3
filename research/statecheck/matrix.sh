#!/usr/bin/env bash
# Standalone CPU checks. No change to the default build or renderer.
set -euo pipefail
cd "$(dirname "$0")/../.."
statecheck_cpu() {
    if [[ -x .cache/reserved ]]; then
        env FLY_JOB=cpu .cache/reserved "$@"
    else
        "$@"
    fi
}
statecheck_run() {
    local build=$1
    shift
    "$build/statecheck" "$build/trace.bin" | tee "$build/states.log"
    # Allow for additional regions being generated independently.
    local regions=(assets/fjord.efh assets/olden.efh)
    local file
    for file in assets/{skye,dunes,tafjord,canyon,tundra}.efh; do
        if [[ -f $file ]]; then
            regions+=("$file")
        fi
    done
    "$build/statecheck-water" "${regions[@]}" | tee "$build/water.log"
    "$build/statecheck-terrain" "${regions[@]}" | tee "$build/terrain.log"
    local program
    for program in "$@"; do "$program"; done | tee "$build/base.log"
}
statecheck_build() {
    local build=$1 compiler=$2
    shift 2
    local programs=(statecheck statecheck-water statecheck-terrain)
    if [[ $build != */sanitize ]]; then
        programs+=(lens rotation timeline visibility turn patches lakes)
    fi
    local paths=("${programs[@]/#/$build/}")
    mkdir -p "$build"
    "$compiler" --version | head -n 1
    statecheck_cpu make -s -j2 -f Makefile -f research/statecheck/lab.mk \
        "BUILD=$build" "CXX=$compiler" "$@" "${paths[@]}"
    export -f statecheck_run
    statecheck_cpu bash -euo pipefail -c 'statecheck_run "$@"' \
        statecheck "$build" "${paths[@]:3}"
}
statecheck_build build-statecheck/gcc g++
statecheck_build build-statecheck/clang clang++
traces=(build-statecheck/{gcc,clang}/trace.bin)
if [[ ${1:-} == --sanitize ]]; then
    sanitizers=-fsanitize=undefined,float-cast-overflow
    statecheck_build build-statecheck/sanitize g++ \
        "CXXFLAGS=-O1 -g0 -std=c++20 -ffp-contract=off $sanitizers -fno-sanitize-recover=all" \
        "LDFLAGS=$sanitizers"
    traces+=(build-statecheck/sanitize/trace.bin)
fi
statecheck_cpu python3 research/statecheck/compare.py "${traces[@]}"
