#!/bin/sh
# One flight or one still per process. Angles in degrees, offsets in metres.
# Adapted terrain data © Kartverket CC BY 4.0, see assets/SOURCES.md.
# Contains modified Copernicus Sentinel data 2018 and 2026.
set -eu

usage() {
    echo 'inspection.sh VIEW OUTPUT [sun-heading elevation | start-time]' >&2
    exit 2
}

[ "$#" -ge 2 ] || usage
name=$1
out=$2
build=${BUILD:-build}
case "$name" in
    lens)
        [ "$#" -le 3 ] || usage
        exec "$build/fly" --route 8 --mount cockpit --glasses --single \
            --start "${3:-2}" --size 1920x1080 --capture "$out" ;;
    side|bank|gully)
        [ "$#" -eq 2 ] || [ "$#" -eq 4 ] || usage
        az=${3:-193.1}
        el=${4:-51.4}
        case "$name" in
            side) set -- 4610 5120 542 51.26 -43.3 0 "$az" "$el" 40 1120 168 12 700 ;;
            bank) set -- 4750 4920 535 -12.55 -17.78 0 "$az" "$el" 40 1120 168 12 700 ;;
            gully) set -- 4956.3 3521.44 645.495 -10.3936 -5.19889 3.7876 \
                          "$az" "$el" 13.5547 345 168 12 564 ;;
        esac
        exec "$build/look" "$out" "$@" assets/olden.efh ;;
esac

[ "$#" -eq 2 ] || usage
case "$name" in
    traverse) set -- olden 4610 5120 542 51.26 -43.3 193.1 51.4 1120 32 30 ;;
    approach) set -- olden 4750 4920 535 -12.55 -17.78 193.1 51.4 1120 32 60 ;;
    low) set -- olden 4665 5030 525 8.4 -27.8 246 23 1120 32 50 ;;
    dawn) set -- olden 4665 5030 525 8.4 -27.8 82 14 1120 32 50 ;;
    face) set -- olden 4665 5200 482 125.6 -31 193.1 51.4 960 28 8 ;;
    contact) set -- olden 4674.8 5176.8 446.8 63.8 -6.9 193.1 51.4 960 28 8 ;;
    glance) set -- olden 4674 5190 465 120 -16 193.1 51.4 960 28 8 ;;
    crossing) set -- fjord -7320 -5140 -10 156.9556 -4 322 55 960 28 11 ;;
    valley) set -- fjord -6975.78 -5372.67 1597.65 -2.38783 -33.617 245 49 1536 32 125 ;;
    *) usage ;;
esac
# Twelve warm frames precede the timed run. PERF avoids readback.
if [ "${PERF:-0}" = 1 ]; then
    exec "$build/uplands-probe" "$out" "$1" "$2" "$3" "$4" "$5" "$6" \
        "$7" "$8" "$9" 53 "${11}" 0
fi
exec "$build/uplands-probe" "$out" "$@" 8
