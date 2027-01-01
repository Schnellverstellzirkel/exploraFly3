# Receiving the sun on a cliff

## Why another depth pass?

A horizon sweep on the terrain grid cannot distinguish the underside of a
ledge from a valley floor on the same vertical line. Keep that sweep for the
long-range contribution and draw geometry for near-field blockers. The page
addresses follow [virtual shadow mapping](https://graphics-programming.org/blog/virtual-shadow-maps)
and [Epic's cached pages](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine).
Like [sample distribution shadow maps](https://advances.realtimerendering.com/s2010/Lauritzen-SDSM%28SIGGRAPH%202010%20Advanced%20RealTime%20Rendering%20Course%29.pdf#page=13)
we want to spend resolution where there are visible receivers. Here the coarse
terrain and lens give CPU access to a useful estimate before depth is rendered.

The camera and the sun need different mesh rules. A shadow shared between
frames must keep the same blockers as a pilot turns. Each of two 4 × 4
toroidal grids retains the depth of a fixed world slab, with signed depth
origin encoded relative to a nearby origin. Byte zero means unavailable.
Inner pages cover 60 m each, outer pages 192 m each, both with 320 useful
texels and a one-texel guard on each side. The two grids use 6.33 MiB of
D16. The sun sees the host, the actual clipped strips and fixed per-edge
subdivisions of four and two intervals respectively. Discard history when
the light changes. On subsequent frames prioritise the closest missing page
in each grid. The first update can cost considerably more. Continuous
changes to sun direction would invalidate this cache too often.

[The receiver](../../shaders/ridge_shadow.glsl) compares the four texels of
one depth gather against their individual depths on the local triangle
plane. See [Pettineo on receiver-plane depth bias](https://therealmjp.github.io/posts/shadow-maps/)
and [percentage closer filtering](https://developer.nvidia.com/gpugems/gpugems/part-ii-lighting-and-shadows/chapter-11-shadow-map-antialiasing).
Using a perturbed material normal in the receiver plane leads to stripes
at grazing light. Local sky flux separately tracks the tilted exposure
of the face and the visible fraction of the sky at the larger scale.
The remaining indirect term uses the neighbouring terrain reflectance.
See [terrain irradiance in a mountain glacier basin](https://www.cambridge.org/core/services/aop-cambridge-core/content/view/60DAD209E6812B197AA6194176A56F37/S0022143000012405a.pdf#page=3)
and [the smooth shadow terminator](https://www.yiningkarlli.com/projects/shadowterminator/shadow_terminator_v1_0.pdf#page=1).

## Keeping a turn from changing a shadow

Let t be the tangent of the largest ray angle to the lens axis including
optical offsets, and c the corresponding cosine. A four-page ring snapped
to the nearest integer always covers a circle of radius 1.5 pages. Reserve
a margin, so R = 1.45. Move the centre A = min(1.05, R/t) pages ahead.
Intersecting a sphere of radius R about that point with the outer ray gives
the exit distance D = A c + sqrt(R² − A² (1 − c²)). All rays from the eye
are covered to at least D. Fading by squared distance to the eye avoids
brightening a receiver simply because its image moved towards a corner.

With magnification the outer grid travels farther ahead. On a near-tangent
view, choosing the first hit of the optical axis can jump from one mountain
to another in one tick. [The estimator](../../engine/ridge_light.cpp)
integrates the surviving fraction of a growing cone at terrain intervals,
tracking the most restrictive silhouette so far. The transfer from ordinary
view to this estimated range depends only on the lens.

## Measuring it

Tested at `7cd905c` with kernel `9c64da3`, before further asset changes.
Keep the same survey, heights, optics and cliff controls for both halves of
the test. An old ray table is invalid after a change to the mesh.

```sh
make -f Makefile -f research/ledge/lab.mk -f research/outcrop/lab.mk \
    -f research/color/lab.mk build/cliff-rays build/ridge-pass build/ridge-cost build/color-probe
export EF3_OUTCROP=8
check_wall(){
    label=$1
    shift
    base=/tmp/$label
    build/cliff-rays "$base.csv" "$@" 50 1120 168 12 700 assets/olden.efh 10 120 4096 8
    build/color-probe olden "$base" --visibility --look "$@" 50 1120 168 12 700
    build/ridge-pass "$base.csv" "$base.v" "$1" "$2" "$3" "$4" "$5" "$7" "$8" 144
    python3 research/outcrop/visibility.py "$base.csv" --width 1120 \
        --frame "$base.f32" --sequence "$base.v"
}
check_wall wall50 3081.481780365 3641.04363005 1008.22890728 -16.75 -14 0 193.1 51.4
check_wall graze50 3081.481780365 3641.04363005 1008.22890728 -16.75 -14 0 90 13
check_wall view50 3049.5476909 3644.5060959 1006.0615845 20 -12 0 193.1 51.4
build/ridge-cost 380 4.7
```

[The CPU reference](../ledge/shadows.md) traces up to 120 m towards the
sun. Retain the same receiver if the primary range agrees within 2 cm.
Compare soft geometric visibility in [the replay](../color/README.md)
to binary rays, excluding colour, exposure and atmosphere.

| Pose | Matched rays | Blockers | Mean absolute difference | Blocked rays below ½ light | Open rays below ½ light |
|---|---:|---:|---:|---:|---:|
| wall50 | 7,603 | 345 | 2.54% | 74.49% | 0.54% |
| graze50 | 5,864 | 2,387 | 1.03% | 98.49% | 0.26% |
| view50 | 7,391 | 298 | 1.67% | 82.55% | 0.39% |

The path runner isolates page movement. It uses a fixed 4 cm footprint on
the same world positions, including some stations the main camera would
occlude. It does not measure total image shimmer. Across the three 144-step
runs per path, maximum consecutive visibility change was 0.00041 in a ±142°
pan, 0.01492 during the 4.5° telephoto pan and 0.12982 through a 4–46° zoom.
Partial light on thin blockers remains important at the smaller incidence.

On a shared Radeon 780M, 380 steps of 4.7 m, mean GPU update cost was
0.068 ms in the first case and 0.101 ms at grazing incidence. The respective
99th percentiles were 1.136 and 0.774 ms. First fills took 26.54 and 18.16 ms.
These are cache measurements, excluding the cost of the receiver in the
land pass. `EF3_RIDGE_LIGHT=0` keeps the jointed mesh and disables this cache.
