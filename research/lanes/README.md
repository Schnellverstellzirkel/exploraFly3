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

## Current release

The [short span survey](SLABS.md) restores five off-ground crossings near Olden.
The current build includes [surveyed markings](v02/README.md), 101 inferred
property approaches and 5 gate approaches. These supersede the historical
baseline timings, dimensions and paint assumptions below. Final file SHA256
`fae255e7176e61d8364fac1c389a1e695077467cb493f12172a8e6e6d0b781e9`,
2,409,153 disk bytes and 3,717,320 device bytes. There are 10,153 pages,
62,851 occupied cells and 281,041 local segments. A 7,099 point comparison
against the source widths had 14.6 mm RMS error and 137.3 mm maximum.
CPU and Vulkan evaluation agreed to within 0.87 micrometres.

The derived crossings and barriers include data under the
[Norwegian Licence for Open Government Data](https://data.norge.no/nlod/en/2.0)
distributed by [Statens vegvesen](https://dataut.vegvesen.no/dataset/nasjonal-vegdatabank),
NVDB object types 5 and 14, accessed 2026-12-26. Gate positions also use
©NIBIO AR50 public WFS under NLOD 1.0, see [plots](../plots/README.md).
The 1 m DTM and DOM come from ©Kartverket under CC BY 4.0.
These synthetic routes are estimates. They do not establish property access.

The offline search follows the least-cost approach in [Galin et al.,
Procedural Generation of Roads](https://perso.liris.cnrs.fr/egalin/Articles/2010-roads.pdf)
and [Emilien et al., Procedural Generation of Villages on Arbitrary Terrains](https://perso.liris.cnrs.fr/egalin/Articles/2012-villages.pdf).
Starting with the wider vehicle entrances, a 16-direction lattice aligned to
each doorway favors earlier tracks and gentler terrain. A 0.68 m node pitch,
curvature, transverse slope, terrain roughness and vegetation costs constrain
the route. Roofs, landings, trunks, water, barriers and infeasible grades
exclude routes. Of 120 entrances 78 connect by footpaths (1,415.5 m), 23
by gravel drives (424.8 m), two already touch the network, six are blocked
and eleven are remote or unsuitable. Independent checks found zero roof
or landing overlaps and 0.559 m minimum estimated trunk clearance.

The optional `lanes::structures` batch adds 37 measured barrier runs,
2.527 km retained after station and grade checks. Timber and steel posts
carry folded beams. Cast walls taper, and surveyed ground returns ramp
down. Eight joins use observed barrier endpoints on Sunde and Gytri.
[Road safety equipment](https://www.vegvesen.no/fag/teknologi/vegsikringsutstyr/rekkverk/bd-veg-sigma-cc2-n2-2m/)
informed visual proportions. Exact product dimensions remain unknown.
The 49 roadside batches without joins cost 627,728 GPU bytes, 16,168
triangles and roughly 1 ms setup. At most seven were visible in the
1080p low approach. The paired median village pass delta was 0.001 ms
on the RTX 4060 Laptop GPU. Eight connector extensions subsequently
passed CPU checks and rendered in the private Sunde and Gytri views. The new road material incurred a
0.69 ms median land delta in a second low-altitude run with high timing
variance, so the baseline timings below cannot predict the current cost.

## Vertical alignment in v0.3.0

A road painted on top of a mountainside inherited the full cross-slope and
every convexity of the ground. We now fit the longitudinal profile on the
connected network and carve a graded corridor into the same surface that
the renderer, ground cover and contact queries see. Bridge approaches
taper back toward the abutments. Only occupied 40 m pages need residuals
on the 2.5 m grid. The coarse elevations retain bounds for culling.

The fit takes inspiration from [network optimization](https://arxiv.org/abs/2508.15953)
and separates the measured road width from the terrain blend. The
[N100 road design guidance](https://www.vegvesen.no/globalassets/fag/handboker/hb-n100.pdf)
is context for the geometry. The scenery makes no claims of compliance.

| Network | Probes | Median departure from a 10 m chord | 95th percentile |
| --- | ---: | ---: | ---: |
| Oldedalen | 34,009 | 60 → 15 mm | 289 → 67 mm |
| Geiranger | 64,120 | 65 → 12 mm | 355 → 62 mm |

The 4,405 paved probes in the 1 m survey have median absolute crossfall
17.3% before grading, 1.9% after and 2.3% in the survey. This is a fit
diagnostic because the alignment also uses that survey. The largest
remaining 10 m chord departure is 1.897 m on the fjord island. Steep cuts
and junctions can still have local discontinuities.

After preparing the lane inputs and Oldedalen lidar, install NumPy and
SciPy and run the following in the project root. The roadbed step
regenerates both shipped grade files.

```sh
make -s -f Makefile -f research/lanes/lab.mk build/road-input build/roadbed build/lanes-grades
build/road-input
python3 research/lanes/profile.py
build/roadbed
build/lanes-grades
```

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
research/lanes/v02/fetch
python3 research/lanes/v02/paint.py
research/lanes/barriers-fetch
python3 research/lanes/barriers.py
build-lanes/lanes-build .cache/lanes/low/v2.efl
# Generate the village, tree and plot inputs described below.
python3 research/villages/access.py
python3 research/crowns/export.py assets/olden.efc .cache/crowns/olden.tsv
make -s -f Makefile -f research/lanes/lab.mk BUILD=build-lanes -j2 build-lanes/lanes-access build-lanes/lanes-guards build-lanes/lanes-grades
build-lanes/lanes-access
# Rebuild the five gate paths with the plots facilities workflow.
python3 research/plots/facilities.py
build-lanes/lanes-build .cache/lanes/low/gates.efl --gates
cmp .cache/lanes/low/gates.efl assets/lanes.efl
build-lanes/lanes-guards assets/lanes.efl > .cache/lanes/low/rails.inc
cmp .cache/lanes/low/rails.inc engine/lanes_rail.inc
python3 research/lanes/roadside_check.py
```

The access stage needs the four Olden DTM and DOM tiles from `tools/lidar`,
the village and tree TSV inputs above, and `.cache/plots/farms.bin`.
Use the plots facility sources and build `plots-farms` and `plots-ground`
via `research/plots/lab.mk`. Run the former before the access stage and
the latter before `facilities.py`. Use the pre-access `v2.efl` when
rebuilding tree data to break the circular dependency. Its SHA256 is
`6e4cb0d0ce721d215234390eadea9b8a3d6058f25e7280181d5366662bab31f5`.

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
