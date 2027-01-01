# Sections through the Norwegian walls

A row of smooth steps can have ample relief and still look like the same cut
copied across a cliff. In the 20 m Geiranger view on `cdcce04` an entire rib
also sits over a metre from the surveyed face. We can test scale, shape and
registration separately.

## Building the faces

[Oppikofer et al.](https://nhess.copernicus.org/articles/9/1003/2009/nhess-9-1003-2009.pdf#page=9)
report overhangs at folds in the gneiss at Åknes. The
[2025 site description](https://www.frontiersin.org/journals/earth-science/articles/10.3389/feart.2025.1612208/full)
describes steep joints and undulating foliation. These suggest two different
length scales for a face and the ledge that crosses it. They do not specify
the location of an individual lip on either test wall.

[Paris et al.](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04360946/)
generate rock with fracture-bounded implicit blocks. Here a small set of
tilted faces competes for each sample of the two [slip charts](relief.md).
The fourth powers of the offsets make the cells more rectangular. In each
chart the first scale has 8 × 16 m cells with scattered centres. Most offsets
are small. A seventh power of a uniform variate gives a long upper tail.
The [2026 iso-contour study](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70389)
illustrates directional artefacts when growth follows a lattice. To break
regular cross sections here, fold the coordinates and let twelve irregularly
spaced contacts traverse the 256 m chart independently of the blocks. Vary
both the width of the transition and the signed offset along strike.

The result stays in the existing periodic signed atlas, limited to 1.75 m per
chart sample before the three scales and the oblique axes are combined.
The CPU builds it once. Two interleaved timing pairs on a shared machine gave
25–31 ms before and 25–26 ms after. There are no additional texture reads,
changes to the displacement phases, material changes or private collision
geometry. The core choice is to keep both horizontal shears invertible at
fixed support. This representation allows an underside, but cannot create a
detached piece of rock.

## Check the complete contact mesh

```sh
make -j2 -f Makefile -f research/outcrop/lab.mk build/coast build/rock-profile build/outcrop-scan
python3 research/outcrop/profiles.py .cache/sections --sites
SCAN_SAMPLES=25 tools/validate build/outcrop-scan /tmp/walk.d32 /tmp/face- --massif
SCAN_SAMPLES=25 tools/validate build/outcrop-scan /tmp/walls.d32
python3 research/outcrop/planes.py /tmp/walls.d32 --count 720
python3 research/outcrop/inclination.py /tmp/walls.d32
python3 research/outcrop/oracle.py build/outcrop-scan /tmp/fine.d32
python3 research/outcrop/shape.py /tmp/fine.d32 /tmp/walls.d32
```

[The profile probe](profiles.py) uses the [existing Kartverket export
reader](../geology/outcrop.py) with NumPy, SciPy, tifffile and imagecodecs.
It caches ten 0.5 m elevation images. Terrain and surface elevations are
DTM and DOM, © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The game reads its usual assets. Sample the full 32-way contact grid after
splitting each original triangle. Follow the same barycentric position into
the deformed triangle so a roof and floor remain distinct.

Choose centres independently of displacement on the host's 2.5 m grid.
Require support over 0.75 and grade 1.2–5.5 after Gaussian smoothing at
3.25 m. Jitter inside the cell. Exclude centres differing from the DTM by
more than 3 m along the host normal. For each centre and both endpoints
require the two surveys to agree within 1.6 m vertically. This discards
many trees but also some abrupt breaks. A height raster cannot establish
what lies under a lip, and a 0.5 m export need not contain that much
independent detail.

Across 2,502 centres at the massif and the Olden knee the median absolute
normal offset from the DTM falls from 928 to 570 mm. The undeformed host
alone gives 382 mm. At 3,428 centres in three more windows (knoll, strand,
overlook) the medians are 814, 552 and 365 mm respectively. The new shape
recovers some alignment while retaining physical relief.

At a tangent distance of 2 m on each side along dip, project the midpoint
of the chord minus the centre onto the same normal. Absolute values in mm
include both protrusions and recesses. The last percentile represents only
about nine or fourteen observations per group.

| Windows | Surface | Mean | p50 | p90 | p98 | p99.5 |
|---|---|---:|---:|---:|---:|---:|
| Massif and knee, 1,813 chords | DTM | 65 | 46 | 142 | 254 | 330 |
| | DOM | 89 | 60 | 204 | 361 | 461 |
| | Before | 117 | 90 | 250 | 416 | 588 |
| | Folded | 92 | 68 | 207 | 336 | 444 |
| Three more sites, 2,768 chords | DTM | 71 | 48 | 163 | 271 | 427 |
| | DOM | 91 | 62 | 211 | 362 | 492 |
| | Before | 121 | 94 | 254 | 423 | 543 |
| | Folded | 96 | 70 | 214 | 358 | 496 |

Across strike, the first pair's 2 m median goes from 166 to 138 mm, still
above 103/121 mm in the surveys. At 1 m along dip it goes from 45 to 35 mm,
also high against 13/22 mm. At ten steeper 280 m stations the independent
[plane fits](README.md) show the opposite limitation. Median RMS at radii
0.5/2/8 m falls from 15/92/412 to 13/77/358 mm. The Swiss terrestrial scan
had 29/109/443 mm. Of the retained wall returns, 13.13% are past vertical
and 2.34% by more than 10° (previously 17.17% and 4.49%). At fixed 16-way
dicing these become 14.70% and 3.44%. The adaptive pass has no missing
returns out of 23,592,960, and its median/p95 plane error against that fixed
mesh falls from 10.7/56.2 to 8.6/46.4 mm.

## Native views and motion

Use `build/look` with the positions in [scan.cpp](scan.cpp), heading
47.71912°, pitch 9.41393°, no roll, sun 193.1°/51.4°, vertical FOV 41°,
1120 × 700, density 168 and exposure 9.35 on `assets/fjord.efh`.
Compare the [Geiranger blocks](https://commons.wikimedia.org/wiki/File:Geiranger_fjord_rocks_and_vegetation.jpg)
and the [registered Hoven crop](../geology/niches.md). On Hoven, the
460 × 380 subwindow at (124, 190) maps to (1004, 929) in the original
panorama. The photo has a darker, more interrupted wall with substantial
vegetation in narrow gullies. The simulated wall still has longer streaks
and a greener upper slope. At 20 m the Geiranger crop at (370, 140),
466 × 470, shows the small shelves crossing a central rib. At 100 m the
thinner edges merge and the dominant clefts persist. At 500 m the middle
half of the 700-row view is unchanged. The 41° lens takes the 0.71 fade
endpoint to about 415 m here, or 641 m if repeated at 1728 × 1080. The
higher-resolution capture shows changes on the central face at 500 m.

A separate projection of the 0.5 m DTM gives a check against the face
actually in the image. Keep front-facing DTM samples near the nominal
range, where the DOM and DTM differ in axial depth by less than 2 m and
the game is within 6 m. Exclude a 1.8 m projected border for the broad
normal test. Project the game-to-DTM point difference onto the local
survey normal. At 20 m the median magnitude falls from 1.10 to 0.35 m.
At 100 m it falls from 0.69 to 0.53 m. This visible-sample check is
sensitive to occlusion and sampling on steep raster cells.

Repeat the [two moving Geiranger passes](transport.md#motion-and-cost)
with the same 120 Hz camera step, 13 frames and a readback every second
frame. The tracked 8-bit luma RMS changed from 3.05 to 2.94 levels at
20 m and 3.90 to 3.96 at 200 m. These small changes are mixed. Surface
details can still move as subdivisions change.

With the [two-map collision checks](../ledge/README.md#reproduce) and
`compare` pitch 8, all 3,016 F4 and chase rays hit. Reconstructing the
renderer's subdivision on the CPU gives p95 errors up to 0.56 mm.
Against the camera-independent physical mesh p95 reaches 35 mm and a
single ray differs by 375 mm. The independent physical checks pass all
150 impact brackets at ±1 mm and all 360 camera orbits.

The [125 m/s pass](../ledge/README.md#a-pass-alongside-the-wall) replayed
120 ticks each in F4 and chase with zero camera error. Of 121 horizontal
rays from the port tip, 49 met an underside. The minimum aircraft translation
toward the wall before contact was 0.867 m. This measures clearance in one
direction. Both 1920 × 1080 films rendered 15 frames under Vulkan validation.

## Camera and light cost

A single radius for all possible joints was expensive near the eye.
At upload, take the largest absolute displacement of each signed chart.
Multiply by the sum of absolute gains across scales. Every bilinear sample
lies in those bounds. Project both into the dual axes. The larger length
of the sum and difference bounds every point of the resulting parallelogram.
This adds four bytes to the page directory.

Before splitting, enclose the original triangle about the midpoint of the
lowest and highest vertices. After splitting, centre each test on the strip
centroid. Use the farthest vertex, plus 12 cm for curvature and rounding.
The slip radius scales by the largest of the three support weights. It
contributes only in the horizontal plane. For a side plane with normal N,
expand by the undeformed radius times |N| and the slip radius times |N.xy|.
Take the larger horizontal length of each opposing pair, allowing for lens
offset. The light pass keeps the enclosing sphere. Keep subdivision demand
unchanged when a strip survives. Holding the charts fixed, a check against
the previous wide bounds changed zero of 16,384,000 depth samples across
64 rolled, decentered views from 10, 20, 50 and 100 m.

Radeon 780M, 36 timed terrain draws per revision per view, alternating in
ABBA order after warm-up. Both versions ran in one process with separate
atlases and split pipelines. Their depths matched separate runs. Times
are median GPU milliseconds excluding readback. Counts include only the
cliff strips. The timing excludes materials, shadows, optics and aircraft.

| View | Triangles before | After | ms before | After |
|---|---:|---:|---:|---:|
| Massif 500 m | 3,743 | 2,615 | .467 | .461 |
| 100 m | 295,166 | 189,836 | .686 | .562 |
| 50 m | 492,689 | 203,603 | .676 | .446 |
| 20 m | 1,069,467 | 376,888 | .939 | .485 |
| 10 m | 1,266,826 | 399,674 | .958 | .447 |
| Olden 50 m | 434,517 | 262,664 | .700 | .534 |
| Hoven | 120,409 | 101,762 | 1.044 | .994 |

Across ten scans the triangle sum falls from 4,248,882 to 3,043,421.
For the [telephoto comparison](telephoto.md), 80 static cuts at 1080p,
95 at 2160p and 85 rotated and decentered cuts at each resolution gave
identical horizon-on/off depth with no host fallback. The 4K 1.5° crag
now uses 3,970,069 triangles without occlusion and 3,570,802 with it.
Both keep the requested grid. The four-million limit still applies and
other camera positions may trigger coarser dicing. In the complete game
films above, GPU time including capture was 28.1 ms median for F4 and
28.2 ms for chase on the 780M. Measure again on the target GPU before
drawing frame-rate conclusions.
