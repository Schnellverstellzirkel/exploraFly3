#!/bin/sh
# From the repository root, make build/look and run one view at a time.
#   research/ecotone/inspection.sh approach /tmp/gully.png
# E, N and altitude in local Olden metres. Angles in degrees.
# Terrain adapted from © Kartverket (CC BY 4.0), see assets/SOURCES.md.
# Contains modified Copernicus Sentinel data 2018.
set -eu

usage() {
    echo 'usage: inspection.sh approach|bank|side OUTPUT.png' >&2
    exit 2
}

[ "$#" -eq 2 ] || usage
output=$2

# Keep route 1 sun, patch density and manual light exposure fixed.
# The same wall at (4691, 5185, 444) projects near (232, 345) in
# approach and near the centre of both closer views.
render_gully() {
    "${BUILD:-build}/look" "$output" "$1" "$2" "$3" "$4" "$5" "$6" \
        193.1 51.4 "$7" "$8" 168 12 "$9" assets/olden.efh
}

# Locate the narrow June snow deposits west of the launch using the
# 10 m cover grid and the switchback on the east rim. The approach is
# a fitted crop camera. The two other eyes inspect the bank from about
# 287 m and 143 m, with a 64 degree change in horizontal bearing.
case "$1" in
    #                      east   north   height  heading  pitch    bank   vfov    w   h
    approach) render_gully 4956.3 3521.44 645.495 -10.3936 -5.19889 3.7876 13.5547 345 564 ;;
    bank)     render_gully 4750   4920    535     -12.55   -17.78   0      40     1120 700 ;;
    side)     render_gully 4610   5120    542      51.26   -43.3    0      40     1120 700 ;;
    *) usage ;;
esac
