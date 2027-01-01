# Flying under a rock shelf

The contact implementation at `56196c0` and `118a3ce` used the same
downward triangular prisms. A vertical line through an overhang can cross
a floor, a ceiling and the top of the ledge. Filling every prism down to
sea level would close that pocket. The [folded wall test](../../tests/contact_cliff.cpp)
puts a wing through the opening, then raises it into the underside. Its
witness is at 1004.390 m with an outward normal pointing down. One nearby
column has a floor at 986.881 m and a top at 1016.319 m.

## Collision model

[Seyb et al.](https://cs.dartmouth.edu/~wjarosz/publications/seyb19nonlinear.pdf)
trace curved paths through undeformed distance fields. Here the
[measured fracture directions and joint charts](../outcrop/README.md)
supply an inverse for constant gain. Varying exposure and interpolation
between moved vertices complicate that inverse. The solver instead rebuilds
the renderer's finite triangles around each query. It uses the same
elevation cuts, pinned edges and two dependent shear samples at each
octave. It always uses the closest level, 32 intervals per strip edge.
Changing zoom or switching F4 cannot change an impact.

[Pelletier-Guénette et al.](https://www.alexandremercieraubin.com/Work/papers/SCA25_TriSDF_ccd.pdf)
treat the moving triangle as a continuous domain. A wing edge can hit
between vertices. [Time-dependent inclusion bounds](https://xw-c.github.io/publication/siga24/)
motivate clipping a single common time interval against all moving
supports. We bound the 29 articulated parts, their panels and the tilt of
each moving face. The narrow test uses the separating directions of a
rock triangle and a moving triangle expanded by the existing rotational
chord error box. It refines surviving intervals to a componentwise
25 µm motion tolerance. This tolerance describes the path approximation.
[Chen et al.](https://xw-c.github.io/publication/sig26/) distinguish
representation and floating-point errors. The solver uses local doubles
with small roundoff allowances and has no exact-arithmetic guarantee.

A periodic min/max pyramid bounds each bilinear chart query. Only
accepted strips need child bounds or deformed vertices. Cache entries
belong to one immutable exposure and also check the source vertices.
The exterior boom uses a tapered clearance box. If retraction would
bring the eye within 9 m of its aim point, it tries alternative sight
lines starting at the local tangent. The camera can change direction
abruptly at this limit. Recovery expands each survey fan by the maximum
horizontal slip along its boundary normals.

## Reproduce

Run from the repository root with the Norwegian survey assets and a
Vulkan device that supports multi-draw indirect. Capture each map with
the stream disabled and again at an eight-pixel target pitch.

```sh
make -f Makefile -f research/ledge/lab.mk build/contact-cliff build/cliff-measure
build/contact-cliff
for map in olden fjord; do
    for pitch in 0 8; do
        rays="/tmp/$map-$pitch.rays"
        EF3_OUTCROP=$pitch tools/validate build/cliff-measure capture "$map" "$rays"
        build/cliff-measure compare "$map" "$rays"
    done
    build/cliff-measure flight "$map" 5
    build/cliff-measure safety "$map"
done
```

## Depth agreement

The [probe](measure.cpp) uses the ten wall stations in the outcrop
study. Each aircraft starts 12 m from the surveyed face along the
approach axis. The wide F4 cockpit uses the seated lens. The exterior
uses the 17.4 m chase rig and the offset framing of the live observer.
Read the terrain pass at 1920 × 1080 on AMD Radeon 780M with RADV. Keep
reversed D32 returns 2–50 m from the lens on a 17 × 9 pixel lattice.
The depth pass isolates geometry from the aircraft, lighting and optics.
Compare each ray with both the undeformed and displaced CPU meshes.

The first measurement column is the error if collision stays on the
original heightfield while the renderer displaces the cliff. The other
three use the finite cliff mesh. These results use the 10 m exposure
grid and chart gains of 1.04, 0.214 and 0.061.

| View | Rays | Heightfield median, m | Cliff median, mm | Cliff p95, mm | Cliff max, mm |
| --- | ---: | ---: | ---: | ---: | ---: |
| Olden F4 | 754 | 1.309 | 4.20 | 39.9 | 196 |
| Olden chase | 727 | 1.150 | 2.48 | 17.6 | 91 |
| Geiranger F4 | 765 | 0.463 | 2.31 | 22.2 | 306 |
| Geiranger chase | 765 | 0.398 | 0.98 | 9.5 | 50 |

All 3,011 rays hit CPU rock within 60 m. No indirect draw overflowed.
For the 215 returns within 12 m the 95th percentile error was 13.5 mm
in Olden and 8.0 mm in Geiranger. The worst was 37.6 mm. On the GPU,
projected size controls the strip level and morph. The CPU keeps full
detail. Texture filtering, float projection and grazing incidence also
affect depth. A distant silhouette can differ by decimetres. With the
stream off and CPU displacement off the worst error on 3,014 returns
was 0.764 mm rounded up.

## Sweeps and camera safety

For each station, integrate toward the wall at 240 Hz from five approach
distances and three initial speeds from 125 m/s to Mach 3. Apply pitch,
roll and yaw inputs with no wind. All 150 sweeps hit. Freezing the aircraft
1 mm of travel on either side of each reported impact gave a clear pose
and an intersecting pose in every case. Median absolute movement of the
first hit along the flight path relative to the old ground was 1.328 m
for Olden and 0.209 m for Geiranger. The largest change was 2.760 m.

The table reports median and p95 CPU microseconds per call on a shared
Ryzen 7 7840HS. There were 4,208 clear ticks during the approaches.
Height and camera times are separate from sweep times.

| Query | Olden | Geiranger |
| --- | ---: | ---: |
| Clear sweep with cliffs disabled | 0.20 / 12.5 | 0.08 / 8.6 |
| Clear sweep with cliffs | 8.3 / 128 | 4.6 / 91 |
| Impact sweep with cliffs | 1025 / 1932 | 763 / 1506 |
| Height below aircraft | 44 / 189 | 25 / 163 |
| Exterior camera | 1.7 / 6.4 | 0.38 / 3.2 |

The slowest measured clear and impact sweeps took 2.07 and 2.27 ms
in this run. The 4.17 ms physics period also has to accommodate the
rest of the tick. These timings exclude graphics, sound and recovery.

One costly case occurred when a tilted aircraft panel overlapped a
large box of rock triangles. Testing each tile against the moving
panel's normal before descending cut p95 impact time in paired runs
from 3.13 to 2.02 ms in Olden and from 2.28 to 1.54 ms in Geiranger.
A separate comparison with 12 starting distances gave identical first
hit fractions, points and normals on all 360 approaches.

At each final clear pose, test 36 requested camera directions. An
independent segment–triangle test checks the sight line and eight rays
to the corners of a 38 cm cube around the eye. All 360 passed with at
least 9 m from target to lens. The solver shortened 63 booms, changed
direction on 101 and kept 196 unchanged. Each of the ten recoveries
flew clear for eight seconds.

## A pass alongside the wall

[Record](pass.cpp) the same Olden flight with the in-game controls,
wind, contact and camera sampling. The start position is beside the
underside at station 3. Look left over the wing in F4, then repeat
from the exterior. Render both recordings through the offline player.

```sh
make -f Makefile -f research/ledge/lab.mk build/cliff-pass build/fly
build/cliff-pass /tmp/shelf
EF3_OUTCROP=8 tools/validate build/fly --single --route 1 --size 1920x1080 --mute \
    --replay /tmp/shelf-f4.eft --mount cockpit --glasses --seconds .5 --fps 30 --film /tmp/f4.mkv
EF3_OUTCROP=8 tools/validate build/fly --single --route 1 --size 1920x1080 --mute \
    --replay /tmp/shelf-chase.eft --mount chase --no-glasses --seconds .5 --fps 30 --film /tmp/chase.mkv
```

At 125 m/s both flights completed 120 ticks with no impact. At all 121
states per flight, replay reproduced the eye position and the forward
and up vectors with zero measured error. A horizontal ray from the port
wingtip along bearing 118° reached rock 0.932–3.434 m away, hitting a
downward-facing triangle 32 times. Translating the whole aircraft
along the same bearing found the earliest contact after 0.916 m at
tick 29. These are directional clearances. The nearest point in any
direction could be closer. The two 15-frame films show rapid wall
motion past a steady wing, with the cockpit image visibly softer.
