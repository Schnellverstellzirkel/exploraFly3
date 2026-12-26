# Near-ground scree, boulders and shore cover

ExploraFly3 uses this pass for the two Norwegian surveys. A field of stones gets its own silhouettes, gaps between blocks, parallax, contact darkening and local sun occlusion. The distributed instances are synthetic. Surveyed relief, surface cover, hydrology and roads constrain their positions.

Adapted terrain and canopy © [Kartverket](https://www.kartverket.no/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Contains modified Copernicus Sentinel data 2018. Surface microstructure uses [Poly Haven Rock Face 03](https://polyhaven.com/a/rock_face_03), CC0. Roads and trails adapt © Statens vegvesen, Statens kartverk and the municipalities under CC BY 4.0 and NLOD. See [world data](../../assets/SOURCES.md) and [road credits](../lanes/CREDIT.md) for sources, licences and modifications. Rendered views carry these credits. The original photographs stay local.

## What resolves at the reference poses

[probe.cpp](probe.cpp) traces rays from the calibrated cameras through the unchanged pixel coordinates in [areas.json](../matching/areas.json). The ray step is 2 m and each fourth pixel in both axes contributes. Approximate minimum and mean slant ranges to land were 371 and 634 m in Vatn area 10, 427 and 1,085 m in area 12 and 331 and 387 m in area 15. The last covers about 0.31 m per pixel. The sampled Olden land patches were all over 1.6 km away.

At native 718 × 1280, the entire Vatn view admitted five stones on the tested build. In area 15, the measured 1 / 2 / 4 / 8 / 16 / 32 pixel luminance residual RMS was 1.98 / 1.62 / 2.34 / 4.73 / 9.59 / 16.17 with the pass disabled and 2.00 / 1.63 / 2.34 / 4.73 / 9.59 / 16.17 with the pass enabled. The photograph gave 5.57 / 6.91 / 9.13 / 10.56 / 11.32 / 12.89. This is a negligible change at that pose. Most of the missing variance at that range falls to terrain refinement, materials, vegetation and snow coverage. Increasing rock size until it filled the difference would violate the ground scale. The shoreline, plateau and talus cameras selected in [places.cpp](places.cpp) expose the intended low-altitude range.

## Deposit model

* [Matthews and Mourne, Jostedalen](https://journals.sagepub.com/doi/10.1177/09596836241296068) measured talus on granitic and gneissic slopes near Jostedalsbreen. The upper parts are commonly around 33–38°, with a gentler concave toe. The shader tests local grade, slopes 45 and 120 m up the fall line, and concavity from the terrain climate field. It admits large blocks more often at a supplied toe. [Wegner et al.](https://nhess.copernicus.org/articles/21/1159/2021/nhess-21-1159-2021.html) found size sorting varies between sites. The model retains smaller material at the toe and large outliers above it. Summit debris responds to a broad elevation band and gentle slopes, consistent with regional variation in [Norwegian blockfields](https://onlinelibrary.wiley.com/doi/full/10.1002/esp.5528).
* [Fragmentation and rockfall size scaling](https://www.sciencedirect.com/science/article/pii/S0013795224003041) motivate a multiscale population. Six levels cover nominal long axes of 0.1–6.4 m. Each candidate lattice pitch doubles, and so does the diameter band. Within a band, the inverse cumulative sample is 0.2 × pitch / √(1 − 0.75u). This gives a continuous baseline cumulative count proportional to D⁻² with equal aggregate nominal area per octave. This exponent is a design choice. Habitat and transport then change the count and size distribution. Survey cloud-free vegetation, crown, seasonal snow and lake channels suppress inappropriate deposits. A signed distance to the [road geometry](../../shaders/lanes.glsl) keeps them off mapped paths. Two spatial scales of noise modulate exposed pockets.
* [Natural fragmentation](https://pmc.ncbi.nlm.nih.gov/articles/PMC7414180/) and [shape scaling in brittle solids](https://www.nature.com/articles/srep09147) motivate a few major joint planes and unequal axes. The former includes dolomite observations. It gives a geometric prior, without site-specific shape statistics for Norway. Instead of storing a large mesh collection or evaluating a [fracture simulation](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04360946/) in flight, [shoreflora_mesh.cpp](../../engine/shoreflora_mesh.cpp) makes 64 convex shapes at startup. Three pairs of inclined fracture planes intersect to form eight corners. A projective deformation preserves each plane and tapers the block. Each corner is cut back by a different distance along its three incident edges. Adjacent cuts leave a positive edge length. The resulting 14 faces, 24 vertices and 44 triangles share one index sequence for every variant. Tests check topology and the support of the local ground anchor.
* [Rock abrasion](https://link.springer.com/article/10.1007/s00603-024-04253-2), [collisional and frictional wear](https://agupubs.onlinelibrary.wiley.com/doi/full/10.1029/2025JF008693) and [rocky shoreline morphology](https://www.mdpi.com/2077-1312/8/9/644) motivated a distinct mobile shore fraction. Sixteen variants have deeper, more regular corner wear, reduced taper and smoother normals. Probability falls as the long axis rises from 0.2 to 1.2 m. Sea and elevated lake margins share the same rule. Exposure history and wave fetch are unknown.

## Work budget and coordinates

[Recent GPU procedural generation](https://gpuopen.com/download/Real-Time_Procedural_Generation_with_GPU_Work_Graphs-GPUOpen_preprint.pdf) moves spatial expansion and pruning to the GPU. This implementation keeps the existing Vulkan 1.3 device feature set. [CPU selection](../../engine/shoreflora_pages.cpp) queries at most four 160 m terrain nodes per 128 m page, reusing the existing tree and [page visibility](../../engine/visibility.hpp). It emits one 8-byte job per nearby tile, each covering 8 × 8 candidate cells. The [compute pass](../../shaders/shoreflora.comp) culls individual candidates by distance, frustum and habitat, then writes 32-byte instances and indirect counts. No per-frame geometry upload, allocation, CPU readback or persistent full-island instance map is required. The maximum tile radius is 5.5 tile spans. Selected tile area at one scale fits within a disk of radius 5.5 + √2 tile spans, below 151 tiles. Six octaves therefore fit the 1,024 group limit and one emission per lane fits the 65,536 instance limit.

The jitter is an integer [PCG permutation](https://jcgt.org/published/0009/03/02/paper.pdf) keyed by octave and island-local lattice position. [Recursive blue-noise Wang tiles](https://johanneskopf.de/publications/blue_noise/paper/Recursive_Wang_Tiles_For_Real-Time_Blue_Noise.pdf) are another way to generate a persistent pattern. A bounded jitter margin tied to candidate size works with direct random access here. It allows clusters and occasional interpenetration between octaves. Locations use 1/512 m bins relative to a page. Workgroup order may vary without changing a location or its shape.

The 2.5 m ground triangles have a SW to NE diagonal. Given the four 10 m control heights and bilinear mixed difference B, the exact correction at local fine-grid fractions (u,v) is B × (min(u,v) − u v) / 16. Hardware gather fetches the four heights and the shader computes weights from integer cell offsets. The chosen facet supplies the local tangent. Chart drop uses the engine's curved ground convention. Maximum draw distance is min(550 m, 1.75 × terrain density, diameter × clamp(focal length in pixels / 5, 48, 110)). It ends inside the finest unmorphed terrain. A continuous scale transition suppresses abrupt distant entry. As a result, apparent dimensions shrink at the visibility limit.

The [Vulkan pass](../../engine/shoreflora.cpp) uses a transfer reset and [synchronization2](https://docs.vulkan.org/guide/latest/synchronization_examples.html) before compute. A second dependency makes transfer and compute writes visible to the indirect reader and vertex stage. Each [indirect draw](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdDrawIndexedIndirect.html) contains one command and firstInstance zero. This also works without multiDrawIndirect. A contact pass blends onto terrain colour with terrain depth sampled read-only. The indexed stone pass writes reverse-Z and axial HDR depth for later surfaces and temporal resolve. Use the same jittered camera as terrain.

## Materials and contact

World-scale triplanar gneiss uses the existing 4.8 m material with a second 0.68 m grain only for sufficiently small pixel footprints. Survey brightness is decoded in linear units and normalized by estimated rock/vegetation fraction, following [geology](../geology/README.md). Rock, cavity and dampening factors are approximations. A double-sided horizon correction for the projected solid angle of a small sphere gives local diffuse loss, inspired by [ambient occlusion volumes](https://research.nvidia.com/sites/default/files/pubs/2010-06_Ambient-Occlusion-Volumes/McGuire10AOV.pdf) and [hemisphere integration](https://advances.realtimerendering.com/s2024/content/Roughton/SIGGRAPH%20Advances%202024%20-%20Hemispheres%20Presentation%20Notes.pdf). The approximation fades over compact support.

An early ellipsoid direct shadow missed angular corners. The current [receiver shader](../../shaders/shoreflora_contact.frag) reconstructs visible ground from reverse-Z, transforms it to block coordinates and clips a sun ray against all 14 supporting planes. Two parallel minimum and maximum reductions replace branching by plane. The interval difference drives a filtered edge with a 0.0093 rad solar diameter and a footprint term. The contact box uses precomputed variant bounds expanded in the projected solar direction. Very long grazing shadows fade beyond 0.82–1.16 diameters on the ground, since the tangent quad is local. Ambient and direct losses are separated. A colour correction estimates the cooler sky fraction left under direct shadow. There is no full surface G-buffer, inter-block sun visibility or reflection draw. Curved slopes may crop shadows, and overlapping contact volumes can over-darken. Fine ground between stones belongs to the terrain material.

## Verification and cost

Measured 26 December 2026 on a Ryzen 7 7840HS and RTX 4060 Laptop GPU. Background load, shared GPU clocks, and other engine changes can affect timings. These are isolated pass costs, without an overall frame rate claim.

* [Mesh test](../../tests/shoreflora_mesh.cpp) found every oriented edge paired and every variant closed, with minimum triangle area 0.000149 in normalized units. Maximum corner radius was 0.724. Across 65,536 rays the clipped-plane visibility had zero disagreements with independent triangle intersections on the quantized mesh. The 41,232-byte library took approximately 0.11–0.15 ms to generate.
* [Page test](../../tests/shoreflora_pages.cpp) used 1,024 random cameras including page and atlas boundaries, 192,586 independent probes, 27,644 in the frustum, zero missing visible groups, 210.6 groups on average and a peak of 542. Pinned selection p50 / p95 / p99 in microseconds was 0.437 / 0.575 / 0.709 at cruise, 1.463 / 1.682 / 2.207 on descent and 2.019 / 2.824 / 3.004 at low nadir.
* [Synthetic Vulkan test](../../tests/shoreflora.cpp) ran with synchronization validation on llvmpipe before RTX. Both emitted 247 stones on the bare bank, 174 with a 5 m track, 247 on an elevated lake margin, zero on dense crowns, snow, submerged or flat valley fixtures, and 221 on talus. The 0.713 m eastward move with a northward component retained 217 identical anchors and shapes. Against a separately evaluated double-precision triangle reference the worst absolute height differences were 0.091 mm on llvmpipe and 0.222 mm on RTX.
* At 1920 × 1080 with temporal resolve, 24 warm-up frames and 96 measured moving frames, 11.207 m initial talus clearance, the last frame contained 489 groups and 1,002 blocks. Before compact work boxes and parallel plane interval reduction, median contact plus draw time was about 217 µs. Afterward the first measurement was 116.7 / 121.9 / 162.6 µs p50 / p95 / p99, with placement at 9.2 / 10.2 / 11.3 µs. The subsequent worn-shore and sky-colour build gave 114.7 / 121.9 / 1238.0 µs and 9.2 / 11.3 / 404.5 µs respectively. This run also had 1.7 ms p99 in terrain shading. CPU preparation including Vulkan recording was 11.5 / 19.2 / 24.2 µs. The slow tails remain uncertain.
* This build requested 4,252,424 buffer bytes with two slots in flight, including 16,384 host-visible bytes for the jobs. The above frame submitted 3,912 job bytes and a 36-byte command reset, with 32,064 bytes of live instance data. These are useful payload sizes. Driver allocations, cache-line amplification and texture traffic are additional.

## Reproduction

Run from the project root after preparing normal game assets. The lab builds a separate renderer translation unit for pass timing and before/after frames. Screenshots are from the Vulkan renderer. The photographic analysis only reads the local files.

```sh
make -j2 BUILD=build-shoreflora -f Makefile -f research/shoreflora/lab.mk \
    build-shoreflora/shoreflora_mesh build-shoreflora/shoreflora_pages \
    build-shoreflora/shoreflora build-shoreflora/shoreflora-probe \
    build-shoreflora/shoreflora-places build-shoreflora/shoreflora-lab
build-shoreflora/shoreflora_mesh
build-shoreflora/shoreflora_pages
build-shoreflora/shoreflora_pages bench
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json LP_NUM_THREADS=2 \
    FLY_GPU=llvmpipe tools/validate build-shoreflora/shoreflora
FLY_GPU='RTX 4060' tools/validate build-shoreflora/shoreflora
build-shoreflora/shoreflora-probe
build-shoreflora/shoreflora-places assets/fjord.efh
mkdir -p .cache/shoreflora
build-shoreflora/shoreflora-lab vatn .cache/shoreflora/ref 0
python3 research/matching/texture.py 15 .cache/shoreflora/ref-before.png
python3 research/matching/texture.py 15 .cache/shoreflora/ref.png
build-shoreflora/shoreflora-lab vatn .cache/shoreflora/coast 0 1280 720 \
    -8084.63 5939.27 4.88 -26.57 -18.4 0 98.43 33 55 168
build-shoreflora/shoreflora-lab olden .cache/shoreflora/bank 0 1280 720 \
    12404.22 11320.51 22.94 151.19 -18.4 0 276.19 33 55 168
SHORE_MOTION=1 SHORE_TAA=1 build-shoreflora/shoreflora-lab vatn \
    .cache/shoreflora/talus 96 1920 1080 \
    8971.32 -4103.99 1192.94 -70.58 -18.4 0 54.42 33 55 168
```
