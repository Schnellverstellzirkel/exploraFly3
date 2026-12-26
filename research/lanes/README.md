# Roads, paths and three crossings

A sparse vector index covers the two Norwegian islands. One immutable storage
buffer serves the ground, planar reflections, airframe probes, tree placement
and boulder rejection. Sampling the index at a terrain hit keeps the painted
surface on the same relief in every view. Bridges need independent height
and silhouettes. They use the existing structures pass.

See [the road credit](CREDIT.md), [the bridge credit](BRIDGES.md) and
[the game credits](../../assets/SOURCES.md) for attribution and licences.
The game changes the terrain and shoreline. The results are for visual use
in fictional islands and are unsuitable for navigation.

## Reproducing the data

Run from the repository root. The game and its normal checks use the shipped
files offline. Rebuilding the derived geometry needs Python 3, pyproj
(tested with 3.8.0), curl, zstd and a working project toolchain.

```sh
research/lanes/fetch
(cd .cache/lanes && sha256sum -c ../../research/lanes/source.sha256)
python3 research/lanes/source.py
python3 research/lanes/bridges.py
make -s -f Makefile -f research/lanes/lab.mk BUILD=build-lanes -j2 build-lanes/lanes-build
build-lanes/lanes-build .cache/lanes/bridge.efl
cmp .cache/lanes/bridge.efl assets/lanes.efl
```

The public feeds are refreshed in place. The checksum file identifies the
2026-12-26 snapshot. A mismatch means the source edition changed and can
also mean a truncated or stale local cache. Refresh whole data series
together, especially pages of one API response. Compare the output before
replacing game data. Byte equality requires the same source, relief and
compression implementation.

### Sources and coordinate frame

* The two municipal Geonorge extracts cover Stryn 4651 and Stranda 1525.
  [N50 Kartdata](https://data.norge.no/nb/datasets/59771edf-0c13-3ae0-8527-2c8f70c20af7/n50-kartdata)
  from ©Kartverket supplies paths and tractor tracks.
  [NVDB Vegnett](https://data.norge.no/nb/datasets/d8c80b8e-4cc4-3297-ad1d-a817c8248137/nvdb-vegnett)
  from Statens vegvesen, Statens kartverk and the municipalities supplies
  vehicle links, paved walking links and roundabouts. Both are adapted under
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
  [Kartverket publishes the terms](https://www.kartverket.no/en/api-and-data/terms-of-use).
  The full SOSI download URLs are in [fetch](fetch).
* The [NVDB road network and regulation dataset](https://dataut.vegvesen.no/dataset/vegnett-og-vegregulering-i-nvdb)
  and [bridges](https://dataut.vegvesen.no/dataset/bruer) are from Statens
  vegvesen under [NLOD 2.0](https://data.norge.no/nlod/en/2.0). See sections
  5 and 9 on attribution and compatibility. The [NVDB Les API](https://nvdbapiles.atlas.vegvesen.no/swagger-ui/index.html?urls.primaryName=Vegobjekter)
  and [data catalogue](https://nvdb-docs.atlas.vegvesen.no/nvdbapil/Datakatalog/)
  describe object types, filtering and pagination.
* Decode SOSI northing, easting in centimetres. Reproject the horizontal part
  of the NVDB export from ETRS89 UTM 33N to UTM 32N. N50 and the API's
  SRID 5972 already use zone 32. Subtract (379200, 6845000) for Olden and
  (397000, 6879200) for Fjord. Local X points east and Y north. The GPU
  instead measures from each island's southwest corner, adding 20480 m
  on each axis. This keeps local precision independent of the world origin.
* The generated `{olden,fjord}.tsv` files carry nominal widths. Each row
  contains `x0 y0 x1 y1 width_m type` without a header. Surveys for plots
  and buildings can consume these unmodified before asset packing.
  `*-metric.tsv` contains the calculated widths. `olden-bridge.tsv` also
  cuts road ends back from the elevated decks.

### Width and assignment

The [earlier NVDB width specification](https://tfprod1.sintef.no/datakatalog/eksport/produktspesifikasjon/583.pdf)
points to object type 838 for calculated pavement width. Match property
9537 to a source segment only when the midpoint falls within 0.10 m of a
projected width link and the absolute tangent dot product exceeds 0.985.
The spatial index has 8 m cells. Of 7415 records in the two municipalities,
matching covers 113670 of 118569 m of major routes near Olden and 144856
of 162564 m near Fjord, before the water mask. This measures correspondence
between products and says little about their shared positional uncertainty.

| Class | Nominal full width in metres |
| --- | ---: |
| Trail, marked or unmarked | 0.85 or 0.65 |
| Tractor track | 2.75 |
| Private or forestry road | 3.25 |
| Walking or cycling link | 2.50 |
| Local paved link | 4.00 |
| County or other major route | 5.50 or 6.50 |

The fallback classes use the [FKB tractor path mapping instruction](https://register.geonorge.no/data/documents/kartleggingsinstrukser_fotogrammetrisk-registreringsinstruks-for-fkb-traktorvegsti_v4_fotogrammetrisk-registreringsinstruks-fkb-traktorvegsti-5_0-2022-01-01_.pdf)
and [2025 forestry road guidance](https://cdn.skogkurs.no/wp-content/uploads/Normaler-for-landbruksveier-rev-2025.pdf)
for scale. Widths, pavement, clearances and markings without matched
measurements are estimates. Ferry links, underground links, viaducts,
construction and closed roads do not generate ground strokes. There are
gaps at unsurveyed structures and administrative boundaries.

## Index and material

[Bruneton and Neyret](https://onlinelibrary.wiley.com/doi/abs/10.1111/j.1467-8659.2008.01128.x)
give a terrain framework for vector features.
[Nehab and Hoppe](https://www.microsoft.com/en-us/research/publication/random-access-rendering-of-general-vector-graphics/)
describe random access to cell-local geometry. Recent [Slug work](https://terathon.com/blog/decade-slug.html)
and [quadratic stroke distance](https://github.com/tuzhong007/quadratic-stroke-sdf)
address detailed curved artwork. Here the source is a surveyed polyline.
A bounded finite segment has a short distance path, permits a tiny packet
and preserves surveyed corners. No per-frame tessellation or additional
draw call is required for ground strokes.

* Split chains at class or width changes. Douglas–Peucker simplification
  limits source-vertex error to 0.075 m on vehicle and walking surfaces,
  0.15 m on trails and tractor tracks. Reject segments whose endpoints
  and midpoint are all more than 2 m below the island water plane.
* A 128 m root entry has a 16-bit occupied-cell mask and a 16-bit page
  index. Empty 32 m cells need one root lookup. Active cells fetch one
  32-bit list header, counting consecutive 8-byte records. The shader
  can operate directly on the expanded, little-endian payload.
* Clip duplicates only beyond a larger 15.95 m guard. A compact record
  holds four 11-bit coordinates on a 1/32 m lattice, eight width bits
  in 5 cm steps, three class bits and nine bits of periodic arc length.
  Width is capped at 12.75 m. Radius plus 6.65 m selects overlapping
  cells, accounting for the 6 m filter limit, verge and quantization.
* The EFL1 prefix contains two 32-bit words, magic and decoded word
  count. A single checksummed zstd frame follows. The loader bounds
  decompressed size, validates the canonical page and list layout and
  rejects zero-width or zero-length records before the one-time upload.
  Imported surveys have an empty 819200-byte root to prevent the packaged
  roads from leaking through reused Fjord climate IDs. Atlases with no
  Norwegian climate only need a valid eight-byte descriptor.
* `fly::loadLanes` supplies the main binding 26 and reflected binding 21.
  `laneSurface` consumes the **unexpanded** pixel scale at the terrain
  hit before illumination. Its coverage removes conflicting grass and
  tree response. `laneClearance` and `fly::lanes::clearance` give the
  same signed dry distance, capped outside at 6 m, for placement.

### Filtering and wear

[PBRT's ray differentials](https://pbr-book.org/4ed/Textures_and_Materials/Texture_Sampling_and_Antialiasing)
motivate intersecting the two angular derivatives with the local tangent
plane. For a normalized ray `v`, camera basis vector `u`, plane normal
`n` and distance-scaled angular increment `s`, the tangent increment is
`s (u - v dot(u,n) / dot(v,n))`. The shipped dual-paraboloid aircraft
reflection still shares the mirror-lens approximation. The [staged
revision](v02/README.md) uses each probe face’s stereographic basis.
Pixel projection onto the road’s cross direction gives independent
uniform widths `a` and `b`.

[Prefiltered lines](https://diglib.eg.org/items/180fa65c-b842-405d-b5e6-e0f39338373e)
and [diffvg](https://people.csail.mit.edu/tzumao/diffvg/diffvg.pdf) discuss
the value and limits of analytic integration. For this straight strip,
the projected density is a trapezoid. Its integral at distance `x` from
the pixel centre has a smaller tail `m*(2*s-m)/(2*a*b)` with
`s=max(0,(a+b)/2-abs(x))` and `m=min(s,a,b)`. Subtracting the two
edge integrals resolves subpixel paths and narrow paint under camera bank.
Only the straight interior has this exact solution. Endcaps, curves,
junctions and marginally visible surfaces use the nearest capsule and its
tangent. Support is capped at 6 m and fades out for projected widths of
8 to 20 m. Along-road paint integration is separable.

[ROADEX on gravel wear](https://www.roadex.org/e-learning/lessons/gravel-and-forest-road/4-wearing-course-material-and-maintenance/)
and [drainage](https://www.roadex.org/e-learning/lessons/drainage-of-low-volume-roads/components-of-road-drainage-system/)
motivate a compacted pair of tyre paths and a crossfall. In the
shipped material, two filtered bands approximate tyre paths,
and world-space noise modulates the grit and verge. Explicit crossfall,
normal perturbations and filtered aggregate are staged in v0.2. The large
variation found in [measured asphalt](https://hero.epa.gov/reference/6872463/)
and [pavement reflectance](https://www.mdpi.com/2071-1050/18/4/1876)
makes exact colour uncertain. The dry tints and verge geometry model
generic surfaces. The [N302 diagrams](https://kudos.dfo.no/documents/348110/files/45332.pdf#page=34)
guide nominal patterns. Width-based inference and fixed dash periods can
misrepresent the real paint. See the [current publication](https://store.vegnorm.vegvesen.no/n302)
for official guidance. This visual model does not encode traffic rules.

## Bridges and channel continuity

[Parametric bridge reconstruction](https://pureportal.strath.ac.uk/files/291473414/Mansour-Blankenbach-EG-ICE-2025-Automated-bridge-modelling-for-digital-twins.pdf),
[point-cloud segmentation](https://www.mdpi.com/2076-3417/10/20/7346)
and [recent digital reconstruction research](https://www.sciencedirect.com/science/article/pii/S0926580526003675)
use structural priors to interpret sparse observations. Here the available
information is a top surface and a line inventory. A fit constrained by
known crossing geometry recovers deck height, long slope and crest. The
underside, bearings and rails remain uncertain.

1. Extract active beam bridges from the 371 NVDB object type 60 records.
   Require a surveyed axis, length consistent with the end-to-end span and
   the whole deck inside the 1 m Olden survey. Three qualify. Project nearby
   major road cross-sections 10 and 20 m beyond each end. Remove 25.54 m
   of road ends in total to avoid painting through raised approaches.
2. Keep the centre 52% of each surveyed width to reduce rail contamination.
   Fit a quadratic in normalized axial metres with ten reweighting passes,
   Huber threshold 0.08 m. Hold out each of five spatially interleaved
   subsets for validation. Register the DOM height to the fused island by
   comparing the unmodified DTM with the game ground or water plane at
   the four enclosing vertices.
3. At startup `fly::lanes::bridges` returns three indexed structures. Their
   local positions are relative to double-precision origins. The model
   sweeps deck, beams, supports and rails, and builds approach skirts
   into the ground. The structures pass receives a compact shadow box
   centred on the mean of the quadratic. Pier count and placement follow
   the longest span and available space. This geometry is visual only.

| Crossing and NVDB object | Length × width, m | Centre elevation, m | Samples | Held-out MAE / RMS, m |
| --- | ---: | ---: | ---: | ---: |
| Sunde 272321276 | 33.98 × 4.30 | 5.953 | 77 | 0.058 / 0.117 |
| Sundeelva 272321691 | 12.59 × 4.21 | 16.791 | 28 | 0.079 / 0.145 |
| Gytri 1016291096 | 14.00 × 7.58 | 12.129 | 56 | 0.126 / 0.279 |

The cross-validation estimates local fit within one survey. It cannot
certify absolute geodetic accuracy or the underside of a structure.
Regenerate the small coefficient table using the four pairs of 1 m
`.cache/relief/olden{00,01,10,11}-{DOM,DTM}.tif` grids from the game's
[canopy survey](../../assets/SOURCES.md#oldedalen-canopy-survey),
the unwarped 10 m `.cache/geology/olNE.tif` and the final terrain.

```sh
make -s -f Makefile -f research/lanes/lab.mk BUILD=build-lanes -j2 build-lanes/lanes-fit
build-lanes/lanes-fit > .cache/lanes/spans.inc
cmp .cache/lanes/spans.inc engine/lanes_spans.inc
```

The original 10 m surface closed an equal-level lake connector under
Sunde. [Hydro-flattening practice](https://www.usgs.gov/ngp-standards-and-specifications/lidar-base-specification-appendix-2-hydro-flattening-reference)
and [elevation-derived hydrography](https://www.usgs.gov/ngp-standards-and-specifications/elevation-derived-hydrography-acquisition-specifications-0)
motivate checking topology against independent heights. Of 52 mapped river
polygons, exactly one joins distinct lake faces at equal mapped heights.
The modal portal elevations independently agree at 33.5 m. The even–odd
scan of the mapped banks finds 46 inner vertices. Nineteen have a positive
error between 0.01 and 2 m. Lowering only those vertices by 0.758 m on
average, 1.4 m maximum, restores the connection. The fused terrain at the
bridge centre changes from +0.412 to −0.55 m relative to water.

Run `python3 research/lanes/channels.py DIRECTORY` on uncorrected fused
`{olden,fjord}-h.f32` and the unchanged `.cache/terrain/{olden,fjord}.f32`
prior. This step requires NumPy. After conditioning the inputs there is
no residual from which to reproduce the cuts. The output
`.cache/lanes/olden-channels.tsv` matches the shipped
[correction table](../geology/olden-channels.tsv). See the
[geology procedure](../geology/README.md#narrow-channels-over-an-equal-lake-level)
for the application before coast formation.

## Verification

Run the standard checks first. Add `--source` after rebuilding the local
survey extracts to test the packed data against the input lines.

```sh
make -s BUILD=build-lanes -j2 build-lanes/lanes-check build-lanes/lanes-bridge
tools/validate build-lanes/lanes-check
build-lanes/lanes-bridge
tools/validate build-lanes/lanes-check assets/lanes.efl --source
```

On an RTX 4060 Laptop GPU these passed Vulkan validation. The tests
include invalid and non-Norwegian coordinates, an imported-survey root,
bad page and list references, zero-width and degenerate segments, and
two occupied witnesses. Independent double-precision polygon clipping
of 65536 random straight strips disagreed with GPU coverage by
0.00000003 RMS and 0.00000023 worst case. Across 7081 clearance probes,
the simplified geometry differed from source distances by 0.0147 m RMS
and 0.1279 m maximum. CPU and GPU decoded distances agreed to
0.00000087 m. The bridge check exercises winding, face normals, approach
grades, terrain penetration of supports, projected road area, shadow
envelopes, an unrelated climate and a ±170000000 m origin shift.

* The confirmed EFL SHA-256 is
  `7941634766cb55b9dd619e9cc436e528659e3d5641833c03a94322f247ecd1a7`.
  Source regeneration and the bridge table both matched byte for byte.
* The dry network contains 91816 strokes, approximately 1149 km across
  both islands. Its 10152 pages contain 62801 active 32 m cells and
  280079 clipped references. The mean list length is 4.46 with median
  3, 95th percentile 12, 99th percentile 19 and maximum 56.
* The decoded SSBO uses 3709560 bytes. The disk package uses 2414281
  bytes. The two CPU vectors coexist briefly during decompression.
  Runtime queries require no CPU allocation or frame-by-frame upload.
  The three bridges total 2280 triangles and 91440 GPU bytes using
  the structures pass layout. Mesh generation averaged 0.0667 ms
  over 256 repeats on a Ryzen 7 7840HS.

### GPU measurement

The private lab makes adjacent enabled and disabled ground and mirror
passes. It leaves the structures and placement system enabled on both
sides. It isolates shading cost, excluding bridge drawing, placement,
asset upload, the aircraft probe and shader compilation. The recipe
checks its insertion points and will fail if the renderer changes.

```sh
python3 research/lanes/lab.py
make -s -f Makefile -f research/lanes/lab.mk BUILD=build-lanes -j2 \
    build-lanes/lanes-bench build-lanes/lanes-look build-lanes/lanes-reference
for scene in olden low vatn; do
    build-lanes/lanes-bench 96 "$scene"
done
build-lanes/lanes-reference olden .cache/lanes/olden-active.png
NO_LANES=1 build-lanes/lanes-reference olden .cache/lanes/olden-off.png
```

The table gives paired GPU timestamp differences in milliseconds, with
one warmup of 28 pairs per scene followed by 96 pairs alternating AB/BA.
Each pair shares the same moving pose. Motion covers 120 m for reference
views or 55 m at low altitude. Density was 168, temporal filtering off,
1920 × 1080 or 1080 × 1920 for Vatn. The CPU timing thread was pinned
to CPU 14. These 2026-12-26 measurements used a busy shared laptop.

| Scene | Land p50 / p95 / p99 | Mirror p50 / p95 / p99 | Total p50 / p95 / p99 |
| --- | --- | --- | --- |
| Olden | .01946 / .16282 / 1.19398 | .00154 / .00522 / .01094 | .02038 / .19542 / 1.06925 |
| Low village | .07168 / .07885 / .20685 | .00986 / .01222 / .02048 | .07939 / .09373 / .23034 |
| Vatn | .00205 / .00512 / .47174 | .00022 / .00237 / .00342 | .00230 / .02570 / 1.01654 |

Clock and contention outliers make the upper tails unstable. Medians give
the more useful comparison here. Warm cached CPU reads, decompression and
validation took 2.73–2.94 ms median across scenes, excluding upload.

A separate 16 m occupancy experiment used four spare header bits and an
incidence bound. With the optional stream geometry it rejected 185570 of
366816 quadrants and avoided 38.2% of candidate reads under uniform area
sampling. A low village frame was byte-identical. The 128-pair median
land delta improved from .06874 to .05530 ms low but worsened from
.03072 to .03174 ms for Olden. Mirror cost also rose. The reduced
address range and extra branch did not justify adoption.

### Native camera checks

Run `python3 research/lanes/measure.py` after constructing the runoff
comparison below and the geology height grids. This needs NumPy, SciPy
and the dependencies of [the matching utilities](../matching/README.md).
The script projects sparse, manually recorded native marks with the
existing camera and bilinear terrain. It neither fits the pose nor changes
the renderer. Nearest projected segment is an optimistic residual
where several paths overlap.

| Olden feature | Marks | Median / p90 / maximum, native pixels |
| --- | ---: | --- |
| Farm drive, gravel section | 9 | 1.89 / 3.84 / 4.45 |
| Road across pasture | 7 | 3.80 / 5.47 / 7.56 |
| Road at drive junction | 6 | 3.20 / 4.88 / 5.53 |

In the 300 × 188 pasture crop at native (168, 583), the photograph
has luminance standard deviation 25.93 and one-pixel band RMS 6.09.
With the lab layer disabled the same measures are 24.39 and 6.04.
The shipped road treatment gives 27.34 and 8.79. A staged change to
aggregate and edge filtering brings these to 25.99 and 7.69. The
game remains too sharp at one pixel and too low in contrast over
several larger bands. Camera, vegetation, atmosphere and seasonal
state all influence these whole-crop statistics.

## Research-only stream experiment

The visible N50 trail near Vatnedalsvatnet projects to the eastern bank,
roughly (383, 198) through (738, 366) in the native 718 × 1280 view.
The pale western streaks cannot all be explained by that path.
Several follow mapped watercourses. Seasonal snow and bare bedrock are
plausible alternatives at other locations.

```sh
python3 research/lanes/runoff.py
make -s -f Makefile -f research/lanes/lab.mk BUILD=build-lanes -j2 build-lanes/lanes-runoff
build-lanes/lanes-runoff .cache/lanes/bridge.efl
build-lanes/lanes-build .cache/lanes/culverts.efl --runoff
python3 research/lanes/measure.py
LANES_ASSET=.cache/lanes/culverts.efl build-lanes/lanes-reference vatn .cache/lanes/vatn-streams.png
```

N50 ElvBekk width bands use the [water feature specification](https://register.geonorge.no/data/documents/Produktspesifikasjoner_FKB%20Vann_v3_produktspesifikasjon-fkb-vann-4_6_.pdf).
Representative widths of 1.75 and 6.70 m are estimates.
[Stream alignment research](https://www.sciencedirect.com/science/article/abs/pii/S1364815216311124)
and [adaptive stream conditioning](https://www.mdpi.com/2072-4292/18/2/362)
motivate using the actual terrain. Dynamic programming tries offsets
from −5 to +5 m at roughly 9 m intervals, favouring confinement, smooth
steering and descent. Reject poor-accuracy and coast-warped sections,
uphill and very short fragments. Exclude road crossings using dry
clearance sampled every 0.5 m.

The 557.03 km of eligible inland centreline have 1501 m of cumulative
local ascent before alignment and 1148 m after alignment. Further
rejection leaves 524.13 km and about 123 m of ascent. This last number
reflects changed coverage. The combined table uses 5068080 GPU bytes
and 3561245 disk bytes. Shallow bed and aeration shading remain a
diffuse approximation. Field observations of [proglacial streams](https://onlinelibrary.wiley.com/doi/full/10.1002/hyp.70003)
show the importance of varying discharge, which is unknown here.

On three tentative groups of western-bank photo marks the median pixel
residuals change from 5.74 to 5.67, 6.99 to 6.69 and 8.78 to 9.29.
The worst remaining residual is 35.99 pixels. This uncertainty and the
unresolved flow width are reasons to keep the stream layer out of the
shipped file. The equal-level Sunde channel correction is independent.

## Staged follow-up

The [v0.2 experiment](v02/README.md) adds explicit NVDB markings, replaces
the probe differential and tests compacted wheel strips, gravel normals
and crossfall. It has separate build outputs. Production game assets,
shader dependencies and offline placement stay unchanged.
