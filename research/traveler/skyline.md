# Daylight and the Kerrville valley

## Where the blue strip came from

At field level the original optics removed half the contrast every 1,449 m.
At 8.2 km less than 2% remained. The finite atmospheric source was darker
than the sky source along the same ray. A whole swath of different terrain
heights approached one colour and then stepped abruptly to the sky at the
last triangle. Looking aft from 210 m above the field also exposed the end
of the elevation raster just 6 km behind the threshold. In [the pilot's
footage](https://youtu.be/SvJ_o_QdmI0?t=74) at 74 and 99 s, open ground,
distant ridges and sparse high streaks stay distinct through the haze.
The track used for numerical comparison starts at 118 s.

[Bruneton and Neyret](https://ebruneton.github.io/precomputed_atmospheric_scattering/)
and [Hillaire](https://doi.org/10.1111/cgf.14050) share
transport between sky and finite paths. The [Prague model](https://cgg.mff.cuni.cz/publications/skymodel-2021/)
also treats altitude and downward radiance explicitly. For this one fixed
daylight condition we approximate the slant column analytically. Exponential
and first-order transmission weights separate the clearer overhead light
from the multiply scattered horizon. A narrow, nearly white solar aureole
sits inside the broader angular return.

The two finite layers still use their integrated densities. We average
transmission over clearer and dustier paths. The weights at field level
preserve the short-path extinction since 0.69 × 1.31 + 0.31 × 0.31 = 1.
The local diffuse ground contribution decays with path depth. A fitted
cubic onset brings the higher orders toward the sky source. Coefficients
are empirical scene-linear RGB values. This approximation assumes low
flight over the field under a fixed sun.

Following the [Frostbite cloud lighting discussion](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/s2016-pbs-frostbite-sky-clouds-new.pdf),
the ice return at 9.2 km includes attenuation through the air below it.
The main view and water sample the same shear pattern from the game's
weather lattice. A spherical chord bounds slant length. Projecting 135 m of
depth filters streaks at grazing incidence. This layer is static, with a
single-scatter approximation and no cloud shadows.

## Survey

[The processor](valley.py) reads the [USGS elevation service](https://elevation.nationalmap.gov/arcgis/rest/services/3DEPElevation/ImageServer)
and [USDA NAIP mosaic](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer).
All ten exports use NAD83 UTM zone 14N, EPSG 26914. On 1 January 2027 the
96 km elevation square was sampled at 80 m. The 18,432 m material square
was exported as nine 6 m four-band tiles. Exact bounds, bands and request
parameters are available below. Both services can change.

The two source GeoTIFFs for the older 40 m grid were unavailable. Repeated
heights on oblique boundary rows identify a 40 m source bounded by sample
centres 481020–521940 E and 3283020–3323940 N, plus a finer square extending
to 503475 E and 3326475 N. Replaying [the original extrapolation](pack_ground.py)
from the inferred support reproduces **all 175,222** filled heights within
one 7.813 mm code. The worst error was 0.986 codes. The build checks that
assumption before blending any data.

The new 384² outer height layer uses 160 m cells and half-metre codes.
It is filtered before projection into the runway frame. Its weights
cover only the extrapolated corners and new region, with a 480 m transition.
All 873,354 supported original heights survive unchanged. The 1536²
merged grid spans x −30720…30720 m, y −26480…34960 m. The [clipmap
principle of filtering levels before joining them](https://hhoppe.com/gpugcm.pdf)
is useful here. One shared mesh serves visibility, shadowing and contact.
Beyond its edge the air integral can continue to a distant spherical
ground intersection starting at the last measured edge height. That
simplification has mean ground reflectance and no additional contact mesh.

The material estimate uses visible brightness, [red–infrared vegetation
contrast](https://www.usgs.gov/landsat-missions/landsat-normalized-difference-vegetation-index)
and [green–infrared water contrast](https://pubs.usgs.gov/publication/ofr20241029/full).
The 2048² atlas stores woody, mineral, open water and live herbaceous
area fractions, with dry ground implicit. Each axis uses 6 m samples
within 3,072 m of the centre and 12 m outside that band. The GPU projects
both footprint axes through the same map. Linear mip filtering preserves
mixed area. The pack carries no aerial colours.

On the centre tile, projected lidar crown disks and the higher resolution
material estimates give checks on classification. Sampling 6 m cells
inside the original 4 km survey, excluding 100 m at the boundary, and
taking alternate 120 × 132 cell blocks gives 214,435 check samples. The
correlation is 0.801 for crowns and 0.686 for hard surfaces. Water is much
less reliable at 0.353, particularly under overhanging trees. These are
comparisons between estimates acquired at different dates.

### Reproduce the pack

Use Python with NumPy, SciPy, tifffile and imagecodecs, plus curl and zstd.
Use an empty destination directory.

```sh
out=.cache/valley
mkdir -p "$out"
python3 research/traveler/valley.py --urls | while read -r name url
do
    curl -fsSL --retry 2 -o "$out/$name" "$url"
done
python3 research/traveler/valley.py "$out" "$out/kerrville.valley.zst"
cmp assets/kerrville.valley.zst "$out/kerrville.valley.zst"
```

Source pixel SHA-256 in request order was
`50ada5433e528e8b053aca01069993518a9136a3ae0afc3757b61a8c156b3225`.
Uncompressed `EFVALE01` SHA-256 was
`3dc7b508de3e745d3685bc4b16d4090b0bbb1ee61cdc9e8ab1a8a2a48bd5bece`.
A fresh cook reproduced the 2,546,587-byte archive exactly.

### Outer woodland

At the test location (0, −1150) m the camera lies 126 m past the
edge of the 4,096 m tree survey. A side look from 19 m exposed a sharp end to the
stand even after improving distant surfaces. A [2026 Texas canopy study](https://www.sciencedirect.com/science/article/pii/S1618866726004796)
uses lidar to estimate cover from NAIP in unsurveyed places. Here the
overlap gives a smaller conditional model. Group the 134,330 surveyed
crowns by interpolated woody fraction at the stem and estimate available
area on a 4 m grid. At woody fractions of 50–60% and 90–100%, observed
density per 6.4 m square was 0.58 and 0.80 crowns, with median radii
2.04 and 3.55 m.

Outside that survey, sample this distribution with jittered positions
and a deterministic seed. Avoid water and predominantly hard cells.
Density tapers from 190 to 819.2 m past the survey edge. The 77,958 extra
crowns share terrain contact, sky occlusion, branch geometry and lighting
with surveyed trees. Their positions and sizes are estimates. Beyond
the existing 4,608 m sun map they receive the diffuse canopy estimate
without detailed direct shadows.

As in [Bruneton and Neyret’s forest rendering](https://doi.org/10.1111/j.1467-8659.2012.03016.x),
distant stands approach an area response. Once an estimated crown's
projected radius falls below a fixed per-tree threshold of 1.35–3.20
pixels, the averaged valley material carries the distant stand. Stable
per-tree ranks spread the transitions in space, though an individual
small crown can still appear or disappear at that threshold.

## Tests

The native 1920 × 1080 F4 comparison uses `4d1c4a5` with the lower-air
ground return from `2b8eab1` as control and runs through `fa34f56`,
including the outer trees. Each pair is control → new.
Six stills calibrated the source. Eight other poses gave RGB MAE
12.09 → 9.98 on exterior surfaces beyond 2 km and 4.56 → 4.04 on sky
below 6.9° elevation, using fixed positive camera-depth support in
columns 581–1659 and a three-pixel inset from the sky edge.

| All 930 delivered frames | RGB MAE | Temporal luma MAE |
|---|---:|---:|
| −0.75° to +1.5° | 8.932 → 7.933 | 2.947 → 2.818 |
| 1.5° to 6° | 5.796 → 5.269 | 1.885 → 1.879 |
| 6° to 12° | 6.317 → 6.162 | 2.123 → 2.156 |
| Whole frame | 9.597 → 9.569 | 4.054 → 4.054 |

The angular test samples every third native pixel across 800 central
columns and includes the propeller and any structures crossing the rays.
Temporal differences require both frames in the band. The upper sky has
a small increase in temporal error. The whole-frame fraction within 16
codes in every channel changed from 79.52% to 79.28%.

```sh
build/fly --airfield --glasses --film .cache/landing.mp4 --fps 30 --seconds 31 --mute --size 1920x1080
python3 -m research.traveler.compare "$SOURCE" .cache/landing.mp4
python3 -m research.traveler.skyline "$SOURCE" .cache/landing.mp4
make -f Makefile -f research/traveler/lab.mk build/survey-surface build/survey-progressive build/traveler-timing
make -f Makefile -f research/traveler/lab.mk build/survey-order build/survey-light build/traveler-probe
build/survey-surface
build/survey-progressive
tools/validate build/survey-order
tools/validate build/survey-order fallback
tools/validate build/survey-light
build/traveler-probe .cache/side.png 13 13 1920 0 1 0 -1150 19 82 0 43
build/traveler-timing 1920 390 120 1
```

We also checked four cardinal directions at (0, −1150) m, heights
25, 95, 210, 440, 820 and 1620 m relative to the field, pitch −2° and
vertical field 43° without the cabin. For each of the central 960
columns take the largest adjacent-row drop in display luma between
rows 355 and 552 + 0.31 × height. At 210 m the median drop
relative to `4d1c4a5` fell from 34.1 to 9.9 codes forward
and from 57.9 to 15.6 aft. At 1620 m aft the change was 58.2 to 11.6.
Banked and side looks in the cabin still show distinct nearer ridgelines.

The mesh has 4,113,521 paired interior edges and 2,944 checked alternate
index ranges. The two runway swaths retained 1.71 and 1.92 mm peak
residuals. Packed terrain grew from 38,322,780 to 42,433,140 bytes.
Texture storage increased by 21.3 MiB of material plus 2.5 MiB of
elevation. Four interleaved pairs on an AMD Radeon 780M gave medians
of 4.976 → 5.133 ms total and 1.504 → 1.613 ms for terrain plus airfield
after 96 warmup frames per run at frame 390, before adding outer trees.

Including the new trees, both indirect draw paths passed 43,943,566
visibility comparisons over 207 views, skipping 50 floating-point ties.
All 1,133,824 repeated sun-page samples agreed. A 36-frame right head
turn from 210 m, advancing one metre each frame, gave mean absolute
frame-to-frame luma differences of 6.19 → 6.27 after the turn
(frames 11–35, x 420…1499, y 455…784). The mean 95th percentile changed
from 24.08 to 24.24. This compares the new valley without and with the
outer trees. It checks for large flashes during motion.

For the trees alone, four more interleaved pairs at frame 390 gave
0.650 → 0.754 ms for culling plus drawing and 4.518 → 4.708 ms total.
Across the first 120 frames, all changes together took 5.491 → 5.718 ms
total, with terrain plus airfield at 1.609 → 1.694 ms and the camera
resolve at 2.021 ms in both cases. These are medians of four runs per
version. Costs depend on hardware, load and view. A fresh release
archive also passed a 1280 × 720 F4 capture under Vulkan validation.
