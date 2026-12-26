# Shoreline geometry and pixel coverage

The terrain builder continues the bank underneath flattened water so
that changing the triangle spacing moves the shoreline less. The land
shader then integrates the water fraction of pixels on that boundary.
These two operations have separate error measurements. A beautifully
antialiased edge can still be tens of metres from the surveyed shore.

The Norwegian terrain adapts DTM 10, newer elevation surveys and N50
data from [© Kartverket](https://www.kartverket.no/) under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The paired cover data contain modified Copernicus Sentinel data 2018.
Skye uses NASA JPL [NASADEM HGT V001](https://doi.org/10.5067/MEaSUREs/NASADEM/NASADEM_HGT.001)
and modified Copernicus Sentinel data 2026. See the [world data notes](../../assets/SOURCES.md),
[survey fusion](../geology/README.md), [Tafjord credits](../bankview/CREDIT.md)
and [regional credits](../regions/README.md) for dates, licences and changes.
The [NVE lake database](https://www.nve.no/kart/kartdata/vassdragsdata/innsjoedatabase/)
supplies outlines for evaluation only. The outlines derive from N50,
which also informed the earlier Sunde adjustment. Camera registration
and local validation regions come from the [alignment study](../matching/README.md).
Neither photographs nor NVE polygons enter the renderer.

## Why the shoreline followed the grid

The old Oldevatnet surface was a level 33.5 m in the survey. A 34.05 m
shift and rounding to sixteenths of a metre put the submerged vertices at
−0.5625 m. The terrain rasterizer clips a rising edge a fraction
`d/(h+d)` of the way from its submerged endpoint to the dry endpoint,
where `d` is the positive depth and `h` is the bank elevation. With a
10 m bank, the intersection lies just 5.3% of the way along the edge.
Coarsening to 40 or 80 m triangles therefore produces long steps
approximately parallel to the grid axes and diagonals. Moving the
camera changes the spacing, which can move the steps across the shore.

[`contact.py`](contact.py) changes the hidden relief once during asset
generation. [Tao et al.](https://hess.copernicus.org/articles/30/2741/2026/)
discuss using topographic continuity and bank slope to infer submerged
terrain. Here the only objective is the zero crossing. All depths below
the flattened surface are geometric estimates unsuitable for navigation.

1. Select an eight-connected level footprint of at least 256 posts and
   adjacent shallow water within three axial steps. Use the local datum
   for that tile. A river with an existing graded bed needs no such pass.
2. Locate one contact on every horizontal and vertical edge whose
   endpoints differ in wetness. Interpolate the 0.5 contour of a
   Gaussian-filtered dry fraction with standard deviation one post,
   truncated at three. Clamp each crossing to the inner 1/16 to 15/16
   of its original edge. This keeps narrow channels and small islets
   represented even when smoothing would remove a sign change.
3. Use the normalized gradient of the filtered fraction as the dryward
   normal. Estimate rise per post from the median of positive observed
   elevations divided by distance at one, two and four posts inland.
4. Project the six nearest contact offsets onto their normals. Blend
   positive distances using weights `1/(0.04+r²)²`, where `r` is the
   horizontal separation in posts. Bound the estimate to 0.2–1 times
   the nearest separation. Blend rises using `1/(0.4+r²)²`. The product
   gives the depth of the continuation. Fade back to the original
   shelf from 16 to 32 posts offshore and limit depth to 1/16–112 m.
5. Abort on any change to a dry height, wet/dry label or outer seam.
   The existing terrain codec and renderer need no extra channel.

| Tile | Input shelf, m | Submerged posts changed |
|---|---:|---:|
| Olden | −0.5625 | 66,431 |
| Fjord | −2.5 | 161,122 |
| Tafjord | −2.5 | 103,141 |
| Skye | −1.75 | 430,360 |

### Keeping sloping ground out of lakes

A second source of steps was the flattening of gently sloping farmland
and ice into a series of spurious lakes. Near-flat local neighbourhoods
can join into a region with a substantial end-to-end slope.
[`terrain.cpp`](../geology/terrain.cpp) now requires at least half the
DTM 10 candidate elevations to agree within 1 mm of their median, or an
interquartile range of at most 0.16 m in the qualifying newer survey
samples. The first condition preserves a stable older water datum across
newer acquisitions taken at different levels. The original surveyed
Sunde channel adjustment still applies.

This upstream correction intentionally restores dry relief. Relative to
the earlier fusion, it changed 118,806 exposed posts in Olden, 40,158 in
Fjord and 15,150 in Tafjord, with 3, 3 and 25 changes of wetness
respectively. The subsequent bank continuation preserves the corrected
classification. Together the four compressed terrain files grew by
516,860 bytes. The three regenerated Norwegian cover files shrank by
1,469 bytes. Skye cover was byte-identical.

At load time [`lakes.cpp`](../../engine/lakes.cpp) also requires a level
3 × 3 neighbourhood somewhere in each otherwise accepted elevated
lake. The test occurs after the existing flood to preserve the traversal
order. This rejects long narrow terraces. A real narrow or rough lake
may also fail this check. Comparing the complete changes against NVE
polygons of at least 0.02 km² gives these counts of 10 m terrain posts.

| Region | Accepted bodies | Bodies with ≥50% mapped | Mapped posts | Other posts |
|---|---:|---:|---:|---:|
| Olden | 139 → 58 | 43 → 43 | 115,714 → 115,710 | 64,077 → 9,921 |
| Fjord | 96 → 69 | 59 → 59 | 351,315 → 351,315 | 27,128 → 12,215 |

Mapped overlap changes by four posts in aggregate. Individual lakes
can differ more. For example, NVE 1801 loses 23 posts. The reference
omits some small bodies and includes neither the fictional coastline
nor every connector. Unmapped posts need independent interpretation.

### Geometric validation

[`contact_test.py`](contact_test.py) intersects seven grades at 24
orientations each. On a 30% grade the 90th percentile perpendicular distance between
the intended line and the axial crossings falls from 2.97 to 0.90 m
at 10 m spacing, from 9.63 to 1.20 m at 20 m, from 22.97 to 1.06 m
at 40 m and from 49.63 to 1.08 m at 80 m. The 80 m spacing also shows
the limits of reconstruction. A 0.2% slope still has 14.25 m p90 error
due to quantized near-zero heights. A 900% slope reaches the depth
limit and retains 22.71 m p90 error.

[`hydroedge_intersection.cpp`](../../tests/hydroedge_intersection.cpp)
replays route 1 with the fin camera at 2560 × 1440. It uses the engine's
patch selector and reconstructs the indexed triangles with continuous
level transitions, curvature and clipping in double precision. A cut
is included when its midpoint projects inside the frame and lies in
the bounding box of the two Oldevatnet polygons plus 100 m. Hidden
cuts are included. [`verify.py`](verify.py) samples the segments and
NVE rings 1805 and 27288 at intervals of at most 0.25 m in ETRS89 /
UTM zone 32N. Each entry is the p50, p90 and p99 horizontal distance in
metres to the nearest sample in the other set.

| Query → reference | Earlier terrain | Updated terrain |
|---|---|---|
| Camera cuts at 19 s → NVE | 10.15 / 21.70 / 31.91 | 2.69 / 7.83 / 23.19 |
| All 12 sampled poses with cuts → NVE | 9.72 / 25.34 / 45.13 | 2.87 / 9.39 / 29.16 |
| NVE → uniform 10 m mesh | 2.74 / 8.65 / 23.54 | 2.39 / 7.42 / 23.42 |
| NVE → uniform 20 m mesh | 5.27 / 12.54 / 26.44 | 2.60 / 7.98 / 24.69 |
| NVE → uniform 40 m mesh | 11.75 / 24.00 / 35.02 | 3.09 / 10.31 / 28.26 |
| NVE → uniform 80 m mesh | 26.68 / 51.60 / 64.87 | 5.22 / 15.88 / 39.61 |
| NVE → uniform 160 m mesh | 62.98 / 109.49 / 133.71 | 11.71 / 33.91 / 67.14 |

The fraction of sampled cuts aligned within 3° of the axes or diagonals
falls from 73.9% to 20.6%. At 19 s it falls from 76.2% to 22.8%.
These tests measure the geometry before coverage, lighting and temporal
filtering. Remaining errors include survey disagreement, short islands
and small inlets lost to coarse sampling.

To isolate the movement caused by changing mesh resolution, query
the cuts of each uniform grid against the next coarser one. Pool both
directions and use the same bounding box as the camera audit, with
380 m of extra search space around it. The numbers below are distances
in metres between the two ends of a full resolution transition.

| Triangle spacing | Earlier p50 / p90 / p99 | Updated p50 / p90 / p99 |
|---|---|---|
| 10 ↔ 20 m | 3.15 / 7.91 / 10.43 | 0.76 / 2.74 / 8.19 |
| 20 ↔ 40 m | 6.01 / 17.27 / 21.19 | 1.48 / 5.23 / 15.35 |
| 40 ↔ 80 m | 12.47 / 37.58 / 44.53 | 3.42 / 11.79 / 29.04 |
| 80 ↔ 160 m | 34.99 / 78.14 / 88.88 | 8.06 / 27.16 / 59.84 |

In the separate photographic check the 60 Olden lake landmarks retain
the same median and p90 errors of 1.12 px and 3.92 px. The maximum
increases from 8.14 to 8.85 px. The 42 Olden skyline and 57 Vatn lake
landmarks retain the same median, p90 and maximum. Better registration
at coarse spacing does not guarantee improvement in every close view.

## What the camera sees

The two water surfaces enter the renderer in different ways.

* The sea intersects rendered relief. Mean sea level clips negative terrain
  heights. A sky or distant mountain depth may therefore sit immediately
  beside a beach depth. A moving, displaced crest can be nearer than the
  mean surface.
* An elevated lake is part of the relief itself. A bilinear R8 field
  encodes the result of a flood over nearly level cells followed by a
  five-tap binomial filter in both axes. The water material begins at
  the existing 0.448 contour.

These are renderer categories. The Oldevatnet headland uses the
mean-sea-level path in the current data. The Vatnedalsvatnet cove
uses the elevated-lake path.

A single centre test produces binary visibility as either contour crosses
a pixel. At a cliff, the water visible *behind* an unrelated foreground
face has a different projected depth and often a different atmospheric
path. That is a visibility discontinuity. A one-layer shoreline filter
cannot reliably reconstruct both surfaces.

## Design and references

[Windfoil](https://arxiv.org/abs/2610.02468) and
[anti-aliased triangle splatting](https://brent-zoomers.github.io/ats/)
integrate known primitives over a square pixel. The latter also compares
the error of temporal differences against dense reference frames.
[Analytic visibility with vectorization](https://research.nvidia.com/labs/rtr/publication/zhou2021vectorization/)
maintains visibility regions for multiple overlapping triangles.
[NVIDIA's differentiable rasterizer](https://nvlabs.github.io/nvdiffrast/)
documents the limitations of preserving a single visible surface per pixel.
Our problem is narrower. A local shoreline is the zero set of a scalar
field, so one straight crossing needs only a signed centre value and
two raster-space derivatives. The shader does not construct an edge mesh
or maintain a per-pixel list of visible triangles. Its local linearization
can miss a tiny island or an occluding face.

For an affine field with centre value `f`, take `a ≥ b` as the sorted
absolute derivatives per pixel. The projected coordinates of a uniformly
distributed point on the square contribute two independent uniforms of
widths `a` and `b`. The tail of their sum is quadratic and the middle
is linear. Let `t = (a+b)/2 − |f|`. The smaller area is

* zero for `t ≤ 0`,
* `t²/(2ab)` for `0 < t < b`,
* `(t−b/2)/a` otherwise.

The implementation uses a single expression after rejecting full and
empty pixels. It handles an axis-parallel edge without dividing by zero.
A double-precision polygon clipping oracle in
[`tests/hydroedge.cpp`](../../tests/hydroedge.cpp) independently computes
the area. Across 16,381 directions, magnitudes, zeros and degeneracies,
the maximum error on llvmpipe was 1.33e−7. For actual R16 output on an
83 × 75 oblique contour fixture the largest absolute errors were 0.000513
with terrain clipped at sea level, 0.000510 with a moving-surface depth
gradient, and 0.000459 on a tilted lake mask. The fixture also tests
empty sky, a disconnected foreground slab, and hidden distant depths.

### Elevated lakes

Use [ray differentials](https://pbr-book.org/4ed/Textures_and_Materials/Texture_Sampling_and_Antialiasing)
to map the projected pixel onto the depth surface. If `z` is reversed
depth, `n` the near plane, `r` the unnormalized camera ray with forward
component one and `p=n r/z`, differentiating gives
`dp=(n dr − p dz)/z`. The shallower of the forward and backward depth
changes per axis rejects many occluders. Multiplying the resulting
2 × 2 horizontal Jacobian in cells by the bilinear mask gradient supplies
the raster-space derivatives. A gather at the middle of the four taps
avoids hardware subtexel rounding. The interpolator retains fractions
relative to the eye so large atlas coordinates do not remove local
precision. Large footprints use a bounded four-quadrant integral.
An R8 endpoint allows an early out on small footprints. At a saturated
vertex all 25 source classifications agree. The separable weights are
`[1,4,6,4,1]`, with one count subtracted at the centre for 8-bit storage.
At 1½ cells of displacement per axis, the overlap with each original
support interval retains at least `(15+11)/2=13` of 16 units. Even the
worst diagonal shift thus changes the interpolated fraction by at most
`(256−13²)/255`, below the 0.448 threshold in either direction.

### Mean sea level

The first prototype fitted an affine difference between reversed terrain
depth and the tangent sea depth using the visible side of the coastline.
On the Olden headland it reduced mixed-pixel RMS error from 0.278 to
0.165. It overpredicted the water fraction when the next dry pixel lay on
a different facet. On the oblique Skye view it increased whole-image
error. Such a fit is accurate on a single plane, as the synthetic test
confirms. A single projected derivative cannot represent multiple facets.

The production version reuses the rendered terrain geometry. The mask
queries a four-neighbour depth cross. A half-plane crossing the pixel
must change the state of at least one axial neighbour, since the maximum
absolute component of its normal is at least half the L1 norm. Only
candidate pixels need further work. With camera clearance and mesh
density, the shader locates the active 16 × 16 patch level using the
same distance-to-tile criterion as the CPU. The main diagonal of a
2 × 2 group of cells may bend slightly during geomorphing. Its centre
vertex moves in two independently rounded absolute atlas coordinates.
[`patch_facet.glsl`](../../shaders/patch_facet.glsl) splits the block at
the actual centre vertex, resolves a rounded atlas boundary in
eye-relative metres, then folds the upper half to reduce eight possible
facets to four. Signed tests check both edges of the bent diagonal and
reject collapsed triangles. In 524,288 independent probes, including
points on grid lines, both llvmpipe and RTX selected noncollapsed
triangles with maximum exterior distance below 0.08 mm.
The three selected nodes sample the same 10 m terrain and curvature as
the raster pass. This reproduces the visible proxy under a changing
level of detail.

An intersection with the tangent water plane gives a local signed
terrain height. For local eye coordinates let the water plane satisfy
`N·x = D` and the terrain facet satisfy `n·x = B`. Any ray through
the initial contact `p` with pixel offset vector `s` hits the tangent
plane at `q = (p+s)D / (D + N·s)`. The sign of `n·q − B` therefore
equals the sign of `(n − NB/D)·(p+s)` while that hit lies in front
of the eye. This last expression is affine in the two pixel coordinates.
The shader integrates it over each of four pixel quadrants. A signed
centre disagreement rejects a foreground occultation. A true displaced
crest retains the depth-based calculation because the height field does
not encode the displaced water mesh.

## Study method

* Olden is a 284 × 174 crop at (330, 374) in the native 1280 × 786 photo
  alignment. Vatn is a 275 × 165 crop at (162, 426) in the 718 × 1280
  alignment. Off-axis projection preserves the original pixel centres.
* Bank, Upper, Outer and Skye cover unfamiliar viewpoints, a banked
  fjord approach, an elevated lake from 7.6 km, the outer coast from
  10.3 km, and foreground occlusion over the sea. Their deliberate
  320 × 180 sampling stresses minification.
* Fin and Down use the full 2560 × 1440 fin camera on route 1 at 19 s.
  Down adds a −48° tilt to inspect the shore beneath the aircraft.
* The reference rerasterizes terrain at 16 times the width and height,
  retaining the same patch density. A separate bounded shader classifies
  all 256 positions per pixel. The smoke test compares this reduction
  with native per-sample labels. Mixed pixels have fractional reference
  water coverage and no sky samples. Whole-frame statistics also count
  false coverage on purely wet and dry pixels.
* The four-position comparison uses the [Vulkan standard locations](https://docs.vulkan.org/spec/latest/chapters/primsrast.html#primsrast-multisampling)
  through four offset projections. Each position gets a fresh material
  lookup, so this is a quality comparison with four visibility and
  material tests. It does not time hardware MSAA. The latter alone
  [samples geometric coverage](https://docs.vulkan.org/samples/latest/samples/performance/msaa/README.html)
  while a centre-sampled texture classification can still alias.
* Temporal error is the RMS difference of consecutive errors over eight
  frames. The pan test translates by (0.173, 0.109) pixels each frame.
  The flight test advances the eye at 96 m/s while turning 1.2°/s at
  60 Hz. It rebuilds mesh selection and geomorphing. The edge metric
  includes every pixel with either a current mixed reference or a
  change in reference coverage. The all-pixel metric includes every
  valid consecutive pair, including spurious activity on stable dry
  and wet pixels. These tests run before history filtering. Lighting,
  atmosphere and post-processing are outside the mask comparison.
* The separate radiance comparison uses **full native frame dimensions**
  at the registered camera. A 4 × 4 grid of camera offsets rerasterizes
  the terrain and evaluates colour and surface labels at every tap. The
  baseline and candidate use the same fixed scene, reflection and
  atmosphere inputs. The footprint remains native at each tap to avoid
  changing material LOD as a side effect of oversampling. Errors are
  RMS over the three linear HDR components. Mixed pixels have both
  wet and dry labels across those 16 samples. Sky is excluded.

## Coverage results

Measured on the RTX 4060 Laptop GPU. Fractions use zero for wholly dry
and one for wholly wet. P, 4 and A denote the centre, four Vulkan
positions and the analytic method. Each row accumulates all eight pan
frames against the 256-position reference.

| View | Mixed pixels | Spatial RMS P / 4 / A | Temporal RMS P / 4 / A |
|---|---:|---|---|
| Olden | 3,281 | .2578 / .0955 / .0703 | .2872 / .1311 / .0551 |
| Vatn | 2,545 | .2440 / .0930 / .0226 | .2545 / .1111 / .0156 |
| Bank | 3,481 | .2513 / .0932 / .0734 | .2516 / .1115 / .0473 |
| Upper | 5,339 | .2584 / .0941 / .0253 | .2848 / .1276 / .0272 |
| Outer | 9,518 | .2572 / .1007 / .0242 | .2961 / .1356 / .0286 |
| Skye | 951 | .2860 / .0861 / .2612 | .3125 / .1240 / .2868 |

The entire visible image includes candidate changes outside the true
edge. The last column counts analytic errors larger than 1/64 on fully
wet or fully dry pixels. These counts include the margins of the crop,
where the shader's neighbour access clamps to the border.

| View | Visible samples | Spatial RMS P / A | Temporal RMS P / A | Outside |
|---|---:|---|---|---:|
| Olden | 395,328 | .02349 / .00661 | .02763 / .00536 | 63 |
| Vatn | 363,000 | .02043 / .00190 | .02229 / .00137 | 3 |
| Bank | 425,275 | .02274 / .00670 | .02377 / .00455 | 29 |
| Upper | 460,800 | .02781 / .00273 | .03235 / .00310 | 3 |
| Outer | 460,800 | .03696 / .00351 | .04512 / .00439 | 49 |
| Skye | 367,532 | .01455 / .01390 | .01675 / .01596 | 104 |

The largest remaining error is a visibility discontinuity. In the Skye
pan the analytic filter produced only 356 partially shaded pixels for
951 mixed reference pixels. Four independent visibility samples win
there. On Olden the largest remaining coverage error was 0.4937.
An earlier CPU replay experiment rejected back-facing contact facets. It reduced
Skye's single-frame false positives from seven to five but increased
Olden's mixed RMS from .0570 to .0682. A quadrant can still contain a
visible boundary when its centre lies on a hidden face. The measured
shader therefore retains the centre-sign guard and leaves general
silhouette antialiasing to the visibility and temporal stages.

The separate moving-camera run gives the following temporal RMS. The
first three columns condition on shoreline activity and the last two
count every common visible pixel.

| View | Centre | 4 | Area | All centre | All area |
|---|---:|---:|---:|---:|---:|
| Olden | .2941 | .1283 | .0947 | .02854 | .00932 |
| Vatn | .3101 | .1127 | .0321 | .02958 | .00307 |
| Bank | .2398 | .1185 | .1024 | .02249 | .00963 |

The Olden frame sequence therefore reduces edge error in consecutive
differences by 68%. The lower-contrast Vatn lake reduces it by 90%.
This statistic measures stability of the visible water fraction. A
radiance check is needed to evaluate how much of that gain survives
material shading.

## Native radiance

This test rerenders all 16 positions of the native image. The
Olden and Vatn crop rows select pixels inside those full frames, leaving
the neighbours outside the crop available to the shader.

| Region | Mixed | Centre RGB RMS | Area RGB RMS |
|---|---:|---:|---:|
| Fin, 2560 × 1440 | 2,413 | .004176 | .001193 |
| Down, 2560 × 1440 | 3,786 | .006869 | .002255 |
| Olden, 1280 × 786 | 2,050 | .004294 | .002511 |
| Olden headland | 315 | .003628 | .001779 |
| Vatn, 718 × 1280 | 2,361 | .002070 | .001259 |
| Vatn cove | 257 | .000761 | .000170 |
| Bank, 1280 × 720 | 1,411 | .002888 | .001405 |
| Skim, 1280 × 720 | 1,316 | .003263 | .002847 |

At the two fin angles the mixed-pixel HDR RMS falls by 71% and 67%.
At the photo-registered subregions it falls by 51% and 78%.
The all-visible-pixel gains are much smaller. On Olden the RMS over
845,254 visible pixels moves from .001597 to .001587, while on Vatn
the RMS over 919,040 pixels moves from .001038 to .001034.
The shoreline occupies a small part of each
image. These numbers compare two engine outputs to a denser rendering
of the same scene. They do not measure photographic fidelity.

## Rendering cost

The full-pass test initializes the renderer once and redispatches
the instrumented material pass over a preserved terrain prepass. Both
paths shade to the same RGBA16F target with an explicit barrier. The
scene-mask flag suppresses later geometry during setup, then the
comparison explicitly switches it off for radiance and timing. Aircraft,
temporal history, CPU readback and startup are outside the GPU interval.
At 1920 × 1080 the two registered views retain the vertical field of view
and change aspect. Skim is a 49 m pass approaching the coast over the
displaced crest mesh. Fin and Down retain 2560 × 1440. All six views
retained identical category and axial-depth outputs at 15,667,200
locations. The test also rejects
non-finite radiance on both paths.

The GPU series alternates AB and BA within every submission. Each view
warms up for 64 pairs and measures 256 pairs. Times in ms give p50,
p95 and p99 for the shader dispatches, including binding and target
ordering on the GPU timeline. The delta is the median of within-pair
differences. Individual p95 and p99 values are noisy on this busy laptop.
These measurements estimate the added cost on warm inputs. They exclude
the rest of the frame and do not provide a reliable upper bound.

| View | Centre | Area | Paired Δ median | Changed HDR pixels |
|---|---|---|---:|---:|
| Fin | .877 / 1.692 / 2.075 | .953 / 2.098 / 2.158 | .077 | 3,119 |
| Down | 2.130 / 3.476 / 3.826 | 2.188 / 3.797 / 4.497 | .016 | 4,960 |
| Olden | .614 / 2.290 / 2.873 | 1.033 / 2.391 / 2.932 | .209 | 3,597 |
| Vatn | .650 / 1.778 / 2.005 | .712 / 1.774 / 1.935 | .056 | 3,232 |
| Bank | .635 / 1.573 / 1.852 | .690 / 1.629 / 1.967 | .052 | 2,497 |
| Skim | .618 / .642 / 1.612 | .653 / .677 / 1.638 | .036 | 2,564 |

On the pinned Ryzen 7 7840HS, Vulkan command encoding for an existing
pipeline and descriptor set measured 126.80 ns median per bind, increasing
to 137.76 ns with the eight-byte push. The paired delta p50, p95 and p99
were 10.88, 23.56 and 130.95 ns. The CPU test alternates the frame slot on
128 binds per timed block, uses 32 warmup pairs followed by 256 measured
pairs and discards the command buffers. It estimates incremental API
cost. It excludes pipeline creation, submission and any second query for
terrain clearance.

The elevated-lake test adds no per-frame CPU work. During loading,
the span finder on the 8192² Skye / Olden / Tafjord / Fjord atlas took
20.37 ms median and 23.43 ms p95 without the level-core test, then
20.21 ms median and 24.00 ms p95 with it. These differences are small
relative to run variability. The comparison used the same updated
terrain for both versions, two ABBA sequences, ten runs per block and
one discarded warmup in each block. The test visits existing spans
and uses no additional heap storage. Lake bodies and the water
mask match [the scalar reference](../resident/legacy.hpp) over 2,000
random grids and all 326 lakes in the four-tile atlas.

The land shader reads two overlapping D32 gathers for the centre and
four neighbours. In the worst case these request eight 32-bit values
per visible pixel instead of one. At 1080p that corresponds to up to
58.1 MB of additional logical requests, before cache reuse. Actual DRAM
traffic depends on cache hits. A surviving mean-sea candidate uses at most
15 additional four-texel R16 gathers, three for the centre and three for
each of four quadrants. An inland candidate uses at most four additional
four-texel R8 gathers. The near-crest fallback can request two more land
and four crest gathers. Mixed pixels evaluate both materials. The method
adds no image, descriptor, persistent coverage buffer, CPU allocation,
transfer or dispatch to the game path. Readbacks, oversampling
and extra pipelines belong to the isolated experiment.

## Integration

[`land.comp`](../../shaders/land.comp) uses
[`hydroedge.glsl`](../../shaders/hydroedge.glsl) and
[`hydroedge_mesh.glsl`](../../shaders/hydroedge_mesh.glsl).
Only the comparisons use
[`hydroedge_point.comp`](../../shaders/hydroedge_point.comp).

1. The main `Relief::draw` provides the terrain density and squared
   camera clearance to the land pipeline through an eight-byte push
   constant. The standalone test recomputes them once outside timing.
2. The mean sea hit is separate from displaced crest depth. A gather
   on the clamped depth texture supplies the centre and two neighbours.
3. Categorical diagnostics and axial depth retain the centre test.
   The shader blends the two **linear** material radiances by
   `HydroEdge.water` before atmospheric travel. `HydroEdge.lake`
   selects the water level. Zero- and one-coverage branches avoid
   shading the unused material.

The facet lookup depends on the active patch topology, collapse curve,
height-displacement function near water, curvature and R8 lake filter.
Recheck them together when changing terrain selection or flood-mask
generation. Camera-dependent erosion would also have to match the
rasterized displacement at these contacts. Large foreshortened lake
footprints, tiny disconnected islands, sky boundaries, displaced waves
and separate foreground silhouettes remain approximate. One centre
radiance evaluation per material assumes a small depth and lighting
variation across the footprint. Integration with temporal reconstruction
should be tested for excess blur. The study measures sampling error
against the engine's active geometry. Survey elevation, hydrological
classification and physical agreement with the real coast are separate
sources of error.

## Reproduction

From the repository root, build the test targets with the project
toolchain. The check targets validate SPIR-V and compare the expected
descriptor numbers before dispatch. Run the tiny software tests first.

```sh
make -s -j2 -f Makefile -f research/hydroedge/lab.mk BUILD=build-hydroedge \
    hydroedge-check hydroedge-shading-check \
    build-hydroedge/hydroedge-basins build-hydroedge/hydroedge-intersection
for exe in hydroedge hydroedge-shading; do
    FLY_GPU=llvmpipe LP_NUM_THREADS=1 \
    VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json \
        tools/validate build-hydroedge/"$exe" smoke
done
```

Terrain generation adds a Python 3, NumPy and SciPy dependency to
`tools/dtm`, `research/bankview/rebuild` and `tools/regions skye`.
The following numerical checks also need the NVE validation download
used by the survey fusion study, including its tifffile dependency.
The NVE snapshot used here has SHA-256
`6d3b8cd265cca477cf506dbb83f4276a866e00d32477aac1a399a0f4c03eda3c`.
Earlier baselines require the earlier
assets and, for the lake-count comparison, the earlier flood code.

```sh
python3 research/hydroedge/contact_test.py
build-hydroedge/hydroedge-basins --selftest
mkdir -p .cache/geology
python3 research/geology/verify.py --fetch
out=.cache/hydroedge-audit
mkdir -p "$out"
for region in olden fjord; do
    build-hydroedge/hydroedge-basins assets/"$region".efh \
        "$out/$region.tsv" "$out/$region.r16"
    python3 research/hydroedge/basins.py "$region" "$out/$region.tsv"
done
build-hydroedge/hydroedge-intersection assets/olden.efh "$out/olden.tab"
python3 research/hydroedge/verify.py "$out/olden.tab" "$out/olden.r16"
```

The following commands select the measured discrete device. Replace
the selector and ICD path as appropriate for other hardware. The test
lab needs the corresponding local survey assets.

```sh
export FLY_GPU='RTX 4060'
tools/validate build-hydroedge/hydroedge smoke
for view in olden vatn upper outer bank skye; do
    build-hydroedge/hydroedge pan "$view"
done
for view in olden vatn bank; do
    build-hydroedge/hydroedge flight "$view"
done
build-hydroedge/hydroedge compare olden
build-hydroedge/hydroedge bench olden
build-hydroedge/hydroedge-shading bind
for view in fin down olden vatn bank skim; do
    tools/validate build-hydroedge/hydroedge-shading native "$view"
    build-hydroedge/hydroedge-shading "$view"
done
```

The one-frame `compare` test is useful when modifying the contour
solver. The `bench` test isolates mask work with a common RGBA16F output.
Use the full-pass timing to assess integration cost. All study shaders
are static. Each production integration loop uses four iterations.
Only the independent dense reference reads a 16 × 16 grid.
