# Survey-fitted settlements

The Oldedalen flight area contains 120 inferred buildings in a 4,096 m square.
Their positions, dimensions and dominant ridges come from open Norwegian
measurements. The architecture is a reconstruction for flight, with original
timber, slate, metal, glass and masonry details. It is unsuitable for
navigation. Keep the [source credits](CREDIT.md) with the scene and images.

Beyond this core, [settlement evidence](holdings/README.md) covers the
two Norwegian islands with registered sites, additional height fits
and land use. Both share the dominant-gable solver and renderer.

## What the survey supports

[Matrikkelen Bygningspunkt](https://data.norge.no/nn/datasets/1709665c-99c0-30bf-8d16-bb821ebdc0bc/matrikkelen-bygningspunkt)
supplies a representative point, use code and registration status. There is
no footprint in that feed. The [building code list](https://www.ssb.no/a/metadata/codelist/datadok/2086734/no)
informs five visual families. Their counts describe the simulation.

| Family | Rendered | Interpretation |
|---|---:|---|
| Home | 31 | Dwellings including farmhouses |
| Barn | 22 | Agricultural buildings and warehouse halls |
| Cabin | 41 | Holiday dwellings, rental units and low visitor buildings including kiosks |
| Store | 16 | Remaining outbuildings and storage |
| Boathouse | 10 | Waterside boat and fishing stores |

The paired [DOM](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
and [DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer) grids
sample the surface and bare earth every metre. A roof is nearly level along
its ridge even above a hillside. Fitting the difference of these grids as
the roof elevation would build a slope into every house on a grade. Use
DOM minus DTM for above-ground support and absolute DOM for the fit.

Dense reconstructions such as [TU Delft Roofer](https://github.com/3DBAG/roofer/blob/main/docs/reconstruct_params.md)
can exploit much richer point clouds and known outlines. [PBWR](https://openaccess.thecvf.com/content/CVPR2024/papers/Huang_PBWR_Parametric-Building-Wireframe_Reconstruction_from_Aerial_LiDAR_Point_Clouds_CVPR_2024_paper.pdf)
investigates recovering wireframes from aerial lidar. Recent [piecewise planar reconstruction work](https://isprs-annals.copernicus.org/articles/XII-4-W1-2026/285/2026/isprs-annals-XII-4-W1-2026-285-2026.pdf)
motivated separating regularization from the observations. This source is
a resampled scalar grid. Some cabins have only a few dozen useful samples.
I fit one dominant symmetric gable per supported point. The largest
geometric limitation is missing connected wings and junctions.

### Fit and constraints

1. Query [Kartverket WFS](https://wfs.geonorge.no/skwms1/wfs.matrikkelen-bygningspunkt?service=WFS&Request=GetCapabilities)
   for EPSG 25832 east 382000 to 386096, north 6846000 to 6850096.
   The half-open bounds contain 146 of the returned 147 points. The
   extractor keeps only position, use and status, sorted south to north.
2. Seed twelve ridge orientations, tracing the supported spans and using
   a median ridge estimate near the registered location. Use a soft
   1.5 m occupancy transition through the roof edge. For each candidate
   with coverage `p`, observed support `q` and vertical error `e`, score
   the sum of `p (2 q σ² / (σ² + e²) − p)`. This downweights trees, cars
   and mixed edge pixels while penalizing empty area under a proposed roof.
3. Refine the three strongest candidates by coordinate search with steps
   from 0.65 to 0.075 m. Penalize drift, unsupported wall heights,
   implausible pitch and conflicts with registered road corridors or
   earlier accepted roofs. Require support on at least 79% of interior
   cells and close agreement on more than 52%. South-to-north processing
   makes conflict handling deterministic but order dependent.
4. Quantize accepted hypotheses and check separating axes again on the
   decoded oriented rectangles. The nominal and measured-width road checks
   find zero overlaps, as does the check between roof rectangles.
   A separate envelope check includes steps and rails.

The inference accepted 120 of 146 points. The remaining 26 had weak
support or inconsistent dimensions or proximity. The interior test
excludes a 0.68 m band around each border.

| Fit | Interior samples | Raised by >1.4 m and within 0.65 m of DOM | MAE (m) | RMS (m) |
|---|---:|---:|---:|---:|
| All inputs | 8198 | 92.0% | 0.216 | 0.489 |
| Held fold 0 | 1637 | 91.8% | 0.226 | 0.512 |
| Held fold 1 | 1672 | 91.3% | 0.226 | 0.487 |
| Held fold 2 | 1682 | 91.3% | 0.234 | 0.533 |
| Held fold 3 | 1634 | 91.8% | 0.220 | 0.487 |
| Held fold 4 | 1619 | 91.5% | 0.220 | 0.483 |

For each fold, the fitter skips cells with `(x + 2y) mod 5` equal to
the fold index, including during seeding. These are interleaved cells in
an interpolated grid. They measure agreement inside supported hypotheses
and do not establish positional accuracy, completeness or generalization
to another survey. Each fold may select slightly different hypotheses.

### Recreate the asset

Run from the project root. The live WFS and road feeds can change.
The original elevations are checked by `tools/lidar.sha256`. Follow
[the lane workflow](../lanes/) to prepare `.cache/lanes/olden.tsv` and
the optional measured-width comparison. Build a candidate outside
`assets/` to avoid overwriting the shipped version.

```sh
tools/lidar
research/lanes/fetch
python3 research/lanes/source.py
d=.cache/villages
mkdir -p "$d"
python3 research/villages/points.py >"$d/points.tsv"
make -f Makefile -f research/villages/lab.mk BUILD=build-villages \
  build-villages/villages-fit build-villages/villages-pack
build-villages/villages-fit "$d/points.tsv" "$d/fitted.tsv" -1 .cache/lanes/olden.tsv
build-villages/villages-pack "$d/fitted.tsv" "$d/candidate.efb" "$d/candidate.tsv"
python3 research/villages/clearance.py "$d/candidate.tsv" .cache/lanes/olden.tsv
python3 research/villages/clearance.py "$d/candidate.tsv" .cache/lanes/olden-metric.tsv
cmp assets/olden.efb "$d/candidate.efb"
for i in 0 1 2 3 4
do
  build-villages/villages-fit "$d/points.tsv" "$d/held$i.tsv" "$i" .cache/lanes/olden.tsv
done
```

The decoded columns are east and north relative to the island centre
(E 379200 N 6845000), radians counterclockwise from east, full length and
width, eave and ridge heights over local terrain, and original category code.
Distances are metres. The ridge leaves a choice of two entrance sides.
Prefer the downhill side, then evaluate the quantized doorway on all 17
terrain transition samples with the actual lake mask. Reverse it if the
stair descent cannot be encoded and fail if both sides are unsuitable.

Repacking on 2027-01-01 changed four half-turns. Three follow the current
terrain gradients. One prevents a 2.409 m descent exceeding the 1.992 m
stair range. The 120 footprints, 64 entry envelopes and road corridors
remain mutually clear in the nominal and measured-width tests. The
16,037-cell exclusion used by the plots bake is identical. The existing
crown bake predates these entrances. Its nearest crown clears the current
landings by 0.363 m and the nearest root flare clears a doorway approach
by 0.505 m. The revised runtime routes one connection to the opposite side.
Counts of drives, fields, props and planted trees remain unchanged.

| Input or output | SHA-256 |
|---|---|
| Extracted points, 2026-12-26 | `0ca4cbb58d087da3b932c012cd355b94d21a889c5b48f0da7150d8792522d98e` |
| Nominal lanes, 2026-12-26 | `6179a5f7a1411189929dc3178ce7de2710e65efa63599d3c3615bbc3445ea4c5` |
| Game height field | `ebc80dd8097f19a8bbd89dc6f0855e83f26171ec11b9132520ed0d75a168395c` |
| Decoded roofs | `a96708581b33c959599fa095872ab59f4b665d693ded2ff1cb1428acc572b261` |
| `assets/olden.efb` | `9f09e1a24b100b82d55aa4239137132e110c86e105c9ba1b3d6b7a8f3d718ab2` |

## Runtime

The [reader](../../engine/villages.cpp) looks for an optional per-region
`.efb` sibling of the terrain file. Oldedalen requires its packaged file.
The two Norwegian regions also read the separate
`assets/holdings.efz` when their road network is installed.
Independent surveys opt out through `Terrain::surveyPath`. The current
packer fits Oldedalen. Another island can reuse the renderer by supplying
its region ID, local coordinates and measured dimensions in the same format.

[The EFB1 layout](../../engine/villages_data.hpp) uses a little-endian 16-byte
header and 16 bytes per roof. The 120 records occupy 1,936 bytes on disk.
East and north are signed 1/64 m offsets, orientation is a 16-bit turn,
length and width are 1/4 m, and eave height and rise are 1/16 m.
Two more bytes encode visual family and a stable finish. Peak quantization
errors are 0.011 m horizontally, 0.125 m in extent, 0.057 m in ridge
height and 0.00275° in heading. These are storage errors only.

Place buildings in double precision relative to the loaded region centre.
Intersect the walls against a 5 by 5 grid of terrain probes per house.
A fitted plinth accommodates terrain differences and a buried skirt covers
the downhill side. In the actual terrain a separate denser 25 by 25 test
found a maximum foundation raise of 0.428 m and at least 2.408 m of skirt
below the ground. Very steep slopes and the simplified coast remain
approximations.

The call sites in the renderer follow the screen-sized cloud views and
the land pass respectively. Settle the land before uploading the canopy and
creating forest resources. The reference mask skips all structures.

```cpp
villages.settle(gpu, field, contactLakes, cover);
// Upload the vegetation and create the forest here.
villages.create(gpu, scene, shadow.field, clouds.shade, scatter, through,
                forest.grove.view ? forest.grove : shadow.field,
                aircraft.map, lanes::structures(field), &clouds.view);
if (!state.surfaceMask && villages.draw(cmd, frame, camera, hdr, depth)) {
    measure(timer, "villages");
}
```

[Bridge records](../lanes/BRIDGES.md) share the pass through the optional
[Structure interface](../../engine/villages_geometry.hpp). Static vertex
positions are local to a double precision anchor. A 16-byte GPU vertex
packs horizontal position, face normal, surface family, square-root
reflectance and occlusion, with a floating point vertical offset.
The optional deck casts a rectangular slab shadow.

[NVIDIA's Vulkan recommendations](https://developer.nvidia.com/blog/vulkan-dos-donts/)
and [AMD's performance guidance](https://gpuopen.com/learn/rdna-performance-guide/)
motivated the single immutable indexed template and per-frame instance
compaction. For this small active set, CPU culling lets the renderer fill
a persistently mapped slice from opposite ends with coarse and fine instances.
No allocation or sort occurs per frame. Each visible house streams 32 bytes
including its camera-relative origin, foundation depth, orientation, dimensions,
grade and receiver bounds. The index ranges reuse one body with a different
count. The fine range adds rainwater pipes, gutters, chimney caps, porch posts,
landings, rails and risers. The detail retracts as its projected size drops
and the silhouette of the main volume is shared across ranges. Both meshes
write reversed depth and the engine's positive axial distance in HDR alpha.
Cloud illumination, participating media and the cloud layer use the same
inputs as the landscape.

### Regional materials and filtering

The [Nordfjord collection](https://norskfolkemuseum.no/en/sunnfjord-and-nordfjord),
[local campsite](https://oldevatn.com/en/cabins/), [traditional exterior details](https://www.stavanger.kommune.no/bolig-og-bygg/byantikvaren/hvilken-stil-er-mitt-hus/)
and [regional roofing traditions](https://norskfolkemuseum.no/en/hardanger)
informed the visual families. They do not identify finishes on individual
buildings. The painted red is anchored to the [supplier's approximate NCS match](https://fargerad.jotun.no/fargerad/213958)
and an [indicative display reference](https://www.ncscolorguide.com/ncs/ncs-s-5040-y80r).
The latter's sRGB 123, 53, 44 decodes to approximately 0.198, 0.036, 0.025.
Real paint exposure, surface weathering and reflectance differ.

A short [hierarchical facade grammar](https://www.sciencedirect.com/science/article/pii/S2352710226028512)
is a useful design reference. Here the available wall length determines
bay count. Floor height sets the aperture and the gable slope limits
whether a second pair fits in the loft. A centre bay accommodates the
entrance. Recessed windows use viewer and solar rays through the casing,
with a partial curtain plane. Window lights, boards, louvres and masonry
joints use box-integrated interval coverage. The roof shader uses
staggered slate courses, clay courses or ribbed sheets. Independent
across-slope and downslope footprints suppress tile variation and
surface-normal perturbations beyond their sampling limit. See
[procedural shader antialiasing](https://web.eecs.umich.edu/~weimerw/p/dorn-pg2015.pdf).
All geometry and shader patterns here are original.

### Solar projection

[Deferred shadows in current production rendering](https://advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf)
and [analytic near-field occlusion](https://www.activision.com/cdn/research/Practical_Real_Time_Strategies_for_Accurate_Indirect_Occlusion_NEW%20VERSION_COLOR.pdf)
motivated processing the visible ground separately. These small gable solids
have an inexpensive analytic projection. At each receiver height the
horizontal base sweeps along the sun slope up to the eave and ridge.
Project the two roof planes separately to retain the overhang without
extruding it to ground level. The support normals of their outer edges
also bound the inset wall volume. The sign of the largest supporting-line
gap gives the convex hit test. The gap near corners is a conservative
distance approximation. Widen it by the projected pixel size and an
approximate solar radius to limit aliasing.

A bounded prism rasterized with front faces culled restricts the expensive
work to nearby receivers. Its centre plane follows the local terrain slope.
Nested error bounds preserve short shadows on flat ground even when a
nearby hillside has a very different slope. A separate GPU probe tests
131,072 randomized receivers against a double-precision CPU reference using
independent half-space clipping and ray/plane intersections. It found
58,892 gable and 20,229 slab hits with zero sign disagreements. A further
131,072 stripe and aperture pairs compared with a direct sum over repeated
intervals have a coverage RMS error of 0.0000042 and maximum of 0.000157.

The lighting blend estimates a direct / diffuse ratio and retains volume
in-scattering and destination alpha. It does not have the receiver's full
BRDF. Self-shadows of small details, interbuilding occlusion, reflections
in water, wet surfaces and contact with uneven ground remain approximate.
Ground projection fades at 61 to 72 m of reach. The terrain envelope
tests cover the native height lattice. Coarse terrain transitions, new
residual displacement and untested grazing sun poses merit rechecking.

### Roof highlight integration

A distant corrugated sheet exposed an error in the original shader.
Damping a sinusoidal perturbation to zero flattened the unresolved lobe
and concentrated its energy into a narrow highlight. [Normal distribution filtering](https://research.nvidia.com/publication/2016-06_filtering-distributions-normals-shading-antialiasing)
and [projected-space antialiasing](https://www.jcgt.org/published/0010/02/02/)
suggest retaining its slope statistics. For a known sinusoidal cross-section
we can derive two conditional distributions without extra texture samples.

* Integrate the visible slope with a polynomial approximation to the first
  sinc lobe. Peak absolute transfer error over zero to one period per pixel
  is 0.001305. Suppress further sidelobes.
* If the slope amplitude is `s` and visible gain is `g`, approximate the
  remaining amplitude by `r = s sqrt(1 − g²)`. This is a phase average.
* Split the unresolved sinusoid at zero crossing. On the two half periods
  the mean slopes are `±2r/π` and each residual variance is
  `r² (1/2 − 4/π²)`. Rotate each tangent frame accordingly, widen the
  corresponding GGX slope axis and weight the two responses by projected
  area. Use a single lobe for the low-amplitude slate profile.
* [The numerical experiment](roughness.py) compares a flat normal,
  isotropic and directional single lobes, and the two rotated lobes.
  It integrates 96 phases per view and light pair, including the projected
  area of tilted patches. The reference omits self-occlusion, so the test
  limits both direction cosines to 0.26 or greater. Results concern the
  specular term for these profiles at full minification.

| Material | Flat RMS | Isotropic RMS | Directional RMS | Two-lobe shader model RMS |
|---|---:|---:|---:|---:|
| Corrugated sheet | 0.69466 | 0.32497 | 0.18920 | 0.05555 |
| Clay courses | 0.26168 | 0.13812 | 0.07791 | 0.00944 |

The table shows relative RMS over 32,768 seeded held-out direction pairs.
[The independent GPU test](../../tests/villages_sun.cpp) uses 16,384
pairs per material and reports 0.04974 and 0.00935, with mean biases
−1.30% and −0.42%. The shader uses residual variance scales 2.45 and 1.90.
The corresponding least-squares sweep on 4,096 training pairs preferred 2.55
and 1.95. The broad optimum permits a small trade between peak accuracy and
mean bias. Slate already had 0.00878 relative RMS with one flat lobe.

Ground reflection previously inherited the eave's direct visibility on
a wall. This produced a false diagonal line across the unlit end of the barn.
For a vertical Lambertian receiver at height `z`, a shaded ground strip of
width `w` leaves a sunny fraction `z / sqrt(z² + w²)` of the projected
lower hemisphere. The shader estimates strip width from local wall height
and solar direction. A separate quadrature in `roughness.py` over 2,049
width / height ratios agrees with the analytic fraction to 4.5e−9. A finite
building on uneven terrain differs from that infinite-strip model.

## Verification

The default game build links the independent pass through
[`addons/villages.mk`](../../addons/villages.mk). Run the optional CPU and
GPU checks, then build the private comparison binary as needed.

```sh
make -s -j2 BUILD=build-villages check-villages
tools/validate build-villages/villages-sun
python3 research/villages/roughness.py
make -s -j2 BUILD=build-villages -f Makefile -f research/villages/lab.mk \
  build-villages/villages-lab
d=.cache/villages/manual
mkdir -p "$d"
export VILLAGE_BRIDGES=1
tools/validate build-villages/villages-lab "$d" 0 16 1
build-villages/villages report >"$d/points.log"
python3 research/villages/match.py "$d" "$d/points.log"
build-villages/villages-lab "$d" 0 16 2
build-villages/villages-lab "$d" 0 16 3
build-villages/villages-lab "$d" 160 24 1
```

The lab's [instrumentation](hook.py) substitutes two call sites in a
private copy of the active renderer. It can withhold the pass, record CPU
time around the draw and read frame timestamps. An unset `VILLAGE_BRIDGES`
isolates the houses. `VILLAGE_SKIP_SHADOWS=1` withholds the receiver pass.
The native photo comparison needs the local 1280 × 786 user photograph.
No photo is distributed. The probe never projects photo data into the game.

### Geometry and image tests

* 384 synthetic flight orientations, a shifted atlas origin and the native
  Olden camera checked reprojection and the nonoverlapping instance bins.
  The independent survey and other-region checks produced no Olden houses.
* The 120 oriented roof rectangles and 64 conservative landing envelopes
  clear each other and the tested nominal and measured road corridors.
  The closest roof pair has 0.39 m of separating-axis clearance.
* Six terrain radii, 10, 16, 24, 36, 52 and 74 m, store five-bit
  square-root residual bounds. A progressively coarser 2.5 / 5 / 10 m
  placement scan took a median 1.99 ms for all 120 roofs over 21 repeats.
  The uniform 2.5 m scan took 3.76 ms. A uniform 5 m scan took 1.05 ms but
  increased the mean bound at the innermost radius from 1.98 to 2.41 m.
  The selected scan retained the finer three inner bounds. All 115,200
  sampled bilinear receiver heights were inside their encoded bounds.
* As a separate overdraw control, start the loop over `bands` in
  [the receiver vertex shader](../../shaders/villages_shadow.vert)
  at index 5. This always takes the broadest bound. All 15 native
  unjittered renders matched the adaptive version byte for byte. An
  exploratory 96-frame run on the same renderer measured median GPU
  intervals of 237.6 and 164.9 µs respectively at 27 m, and 43.0 and
  30.7 µs at 325 m. Shared-device preemption strongly affected tails.
* The static and approach probes compare final display luma against
  the average of 16 subpixel offsets in a 4 by 4 box. Both use a
  fixed sensor. Selection requires more than 14 luma steps of change
  when withdrawing the structures at the centre sample. This measures
  visible output, including silhouettes and shadows. It is an estimate
  of temporal reconstruction error, with the same material filtering
  at every offset.

The 1280 × 786 static renders used a single centre sample and a separate
16-frame temporal sequence. Values below are RMS error in 8-bit luma.

| Static camera | Selected pixels | Centre | Temporal |
|---|---:|---:|---:|
| Olden | 2,529 | 20.938 | 8.134 |
| Farm group, 325 m | 21,749 | 9.625 | 3.782 |
| House, 27 m | 233,055 | 6.432 | 2.898 |
| Entrance, 15 m | 329,436 | 5.758 | 2.859 |

For the moving test, each 16-frame approach travels at 120 m/s at 120 Hz
with heading 136°, pitch −28° and field of view 47°. All samples for the
reference use the time and pose of the last frame. This tests an actual
camera translation with reprojection. It omits simultaneous roll and yaw.

| End range (m) | 325 | 248 | 210 | 172 | 108 | 64 |
|---|---:|---:|---:|---:|---:|---:|
| Centre | 9.626 | 8.334 | 8.038 | 8.325 | 7.344 | 5.745 |
| Temporal | 5.524 | 4.755 | 4.938 | 5.325 | 4.778 | 3.853 |

### Registered photograph

[The numerical comparison](match.py) uses the 300 × 188 pasture and
track patch at (168, 583) in the native Olden photograph. The first
selection uses a change greater than 16 levels in any channel after
withdrawing the pass, dilated by one pixel. This favours high-contrast
synthetic edges. The other three selections use only the 27 projected
ridge centres inside a 21-pixel border. These disks can overlap and
include obstructed roofs, trees and terrain. Every control translates
the same pixels by one of the 1,000 integer offsets of length 11–21 pixels.

The values are RMS of display luma after subtracting a Gaussian with
σ = 3.2 pixels. The shifted column gives the 10th, 50th and 90th
percentiles on the photograph.

| Selection | Pixels | Photo | Shifted photo | Withheld | Rendered |
|---|---:|---:|---:|---:|---:|
| Visible changes | 1,750 | 28.01 | 15.35 / 20.00 / 23.35 | 17.30 | 40.10 |
| 3 px disks | 761 | 26.12 | 13.36 / 18.97 / 22.68 | 17.09 | 42.21 |
| 6 px disks | 2,696 | 26.28 | 13.80 / 19.08 / 22.45 | 16.98 | 31.64 |
| 9 px disks | 5,201 | 24.07 | 14.23 / 19.03 / 22.03 | 17.79 | 27.46 |

Photographic contrast is elevated at the projected locations across all
three radii. The smallest rendered disks are too contrasty. At 6 and
9 pixels, adding structures brings the measured RMS closer to the photo.
The images still differ in foliage, colour, shadows and edge spread.
The whole-patch mean RGB was (63.7, 81.9, 47.2) in the photo and
(82.9, 97.4, 88.7) in this renderer snapshot. A cluster of trees, the road
and a house can all contribute to the same few pixels. The comparison
supports the rough placement of the settlement. Exact facade, roof finish
and individual building identity remain uncertain.

### Runtime measurements

The RTX 4060 Laptop GPU passed Vulkan validation at 15 poses plus the
withheld control, with three bridge spans and both shadow types enabled.
The main geometry has 40 triangles in the coarse range and 398 in the
fine range. The house-only GPU buffers use 15,228 bytes for immutable
geometry and 7,680 bytes for the two mapped instance slices. The three
spans bring these to 106,668 and 7,872 bytes. The 120-entry host building
vector occupies 5,760 bytes. These counts exclude pipeline and descriptor
storage, extension records and driver allocation overhead.

One thread pinned to logical CPU 14 of the Ryzen 7 7840HS packed an average
of 94.6 houses per view in 0.529 µs median, 0.545 µs p95 and 0.559 µs p99
per call over 128 batches of 100 views. Creating the entire pass with
bridges took 5.42 ms in one warm-cache run. The first recorded validation
run took 168.6 ms for creation. Validation and the driver cache can both
affect startup.

At 1920 × 1080 the instrumented renderer recorded 160 frames per camera
after 24 warm-up frames. CPU covers village command recording including
culling. GPU is the interval between consecutive renderer timestamps.
All times are in microseconds on the shared machine.

| Stage | Camera | Mean | p50 | p95 | p99 | Maximum |
|---|---|---:|---:|---:|---:|---:|
| CPU | Olden | 7.01 | 6.33 | 11.30 | 15.40 | 27.92 |
| CPU | Farms | 6.63 | 5.89 | 8.87 | 32.83 | 35.11 |
| CPU | House | 7.98 | 5.69 | 14.86 | 61.23 | 92.99 |
| CPU | Low | 6.36 | 5.39 | 9.76 | 11.81 | 62.59 |
| GPU | Olden | 22.61 | 21.50 | 25.60 | 33.79 | 49.15 |
| GPU | Farms | 51.17 | 34.82 | 35.84 | 48.13 | 1,453.06 |
| GPU | House | 268.71 | 179.20 | 1,364.99 | 1,483.78 | 1,624.06 |
| GPU | Low | 125.24 | 68.61 | 71.68 | 1,475.58 | 1,495.04 |

The low view looks across the farms from 124 m. The nearby house fills
much of the display. Several GPU intervals showed millisecond spikes
under concurrent load. Both the interval and the full-frame cost include
scheduling effects. These measurements describe the sampled renderer
and device. They cannot establish a frame-rate guarantee.
