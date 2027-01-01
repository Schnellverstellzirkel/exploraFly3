# Shoreline shelves, broken toes and skerries

## Reading the coast

The following source-resolution crops helped distinguish a sheltered fjord from an exposed skerry.

* [Hamnøy, Andy Mumford](https://www.andymumford.com/norway), 1,010 × 550 from the 1,500 × 2,000 photograph. Oblique fractured leaves overlap at the headland. A dark wet base continues around them and through the inlets.
* [Henningsvær from above](https://www.ecksplorer.com/blog/a-journey-to-the-lofoten-islands-the-island-of-austvagoya), 710 × 420 of 1,280 × 960. The water cuts long channels along a shared strike. The bridge approach has finer angular fill. [A second aerial](https://unsplash.com/photos/an-aerial-view-of-a-small-village-on-an-island-in-the-middle-of-the-ocean-DB37mdpjHtk) shows the irregular spacing at settlement scale.
* [Geiranger by kayak](https://www.visitnorway.no/listings/geiranger-turistinformasjon/234855/), 690 × 390 of 1,920 × 1,080. Steep joints plunge through a dark, locally ochre splash zone. From [Løsta](https://www.norgetravel.com/travel-guides/trip-reports/losta-viewpoint-hike-geiranger/) a 640 × 370 crop of the 2,000 × 1,333 view shows the exposed fringe narrowing under woodland.
* I sampled the [Henningsvær](https://www.pexels.com/video/henningsvaer-en-norvege-dans-les-lofoten-19134238/) and [Lofoten](https://www.pexels.com/video/drone-footage-of-the-lofoten-archipelago-10169688/) drone clips every 2.5 seconds at 720p. Foreground lobes reveal water and smaller blocks as the camera passes.

The formations are synthetic. See the credits in the [deposit notes](README.md) and [world sources](../../assets/SOURCES.md).

## From contour to solid

[Huftier et al. 2026](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70389) use contours as terrain primitives. The [chart](../../engine/shoreflora_chart.cpp) starts with existing survey crossings at zero metres and the same filtered 0.448 mask contour used by elevated lakes. Steepness, vegetation, snow, contour length and correlated exposure leave gaps. Nearby ribs follow the local grade around bends. Sea datum also covers [Oldevatnet](../../assets/SOURCES.md), where the chart suppresses the marine stain inland.

[Implicit rock blocks](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04360946/) and [mechanical weathering](https://diglib.eg.org/server/api/core/bitstreams/d75c788a-9594-46c1-987c-3f815e4ce265/content) motivate joint families and attached fragments. A [2026 coastal failure study](https://link.springer.com/article/10.1007/s10346-026-02800-2) distinguishes undercutting, discontinuities and weathering in a different lithology. Here static geometry approximates those forms. The engine runs no fracture simulation.

Each root intersects the finest 2.5 m ground triangles. Thirty-two thick shoulder shapes and 32 thin sheets supplement the 64 deposit shapes. An upper sheet intersects the lower one along an interval measured through both hulls. Each spall centre lies inside its parent. The resulting gaps and overhangs survive a change of viewpoint. Mapped lanes and settled building footprints veto placement. [Shader bedding](../../shaders/shoreflora.frag) uses the existing strata material along two regional joint directions. The 6 m band wraps exactly across the 384 m camera anchor. Wetness follows local water height and mineral relief. Passing crests hide the foot.

## Native captures

I compared 1,920 × 1,080 frames from the instrumented game renderer. A and B use `56196c0` and `118a3ce` shaders respectively with B's fixed-camera lab executable. The C++ differences concern pilot motion and sound, outside these poses. C adds only this shore work to B. Counts include all submitted stones. Changed pixels exceed six codes in at least one 8-bit RGB channel, a measure of affected area.

| View | Stones A / B / C | Pixels A → B | Pixels B → C |
|---|---:|---:|---:|
| Fjord, 7 m eye | 55 / 55 / 198 | 909,741 | 219,574 |
| Same bank, 20 m eye | 7 / 7 / 333 | 335,165 | 51,521 |
| Oldevatnet beside the road | 32 / 32 / 312 | 158,321 | 22,028 |
| Elevated lake | 371 / 371 / 457 | 266,710 | 6,572 |

A and B both leave a nearly straight bare margin in the close crop. B adds conspicuous white surf. C reveals a projecting ledge, a recess under the cap and smaller broken ends. A separate pairing with the fetch-dependent water shader subdued the surf and exposed the dark toes. The higher route 2 chase capture at five seconds finished flight tick 1,200. Only 11 pixels differed from B, by at most three codes.

A lateral pass at 16 m/s with temporal resolve showed the gap opening beneath the tilted shelf. Across each four-metre step, [symmetric patch matches](tracks.py) moved a median 243.5 pixels over the bank (64 tracks) and 161 pixels over the trunks (119). I used 21 × 21 patches, correlation ≥ 0.86 and forward/backward disagreement ≤ 2 pixels.

## Contact and cost

The renderer, flight and replay share one immutable chart. The [sweep](../../engine/shoreflora_trace.hpp) tests the moving aircraft triangles against finite convex hulls using face normals and crossed edge directions. Eight 60 m/tick translating and rotating casts agreed with static-overlap bisection within 0.08 mm of travel. The camera lift was 3.95008 m against 3.94977 m sampled at 16,384 points. Across 5,239 low approaches at 84 m/s, 63 found a bank earlier and none lost a terrain impact. The 95th percentile including terrain was 173 µs on the fjord map and 144 µs on Olden.

With actual lanes and a test roof exclusion, both surveys had zero detached fragments, clearance failures or quota drops. Maximum root height error was 0.0611 mm. Chart construction took 134 / 101 ms. With settled villages the renderer held 267,464 / 209,331 records and reserved 8.72 / 6.86 MB of CPU storage. Shore GPU requests rose from 3.99 to 6.13 MB. Selection copies at most 16,384 records into existing mapped storage. The measured peak was 1,312 in the nadir tests. Vulkan readback checked signed offsets, axes, salinity and common-pivot fading, including one isolated bank group. Resize round trips reproduced all 331,776 bytes on each map.

The Radeon 780M run used 8 warmup and 24 timed frames per pass at 1080p with temporal resolve. These medians compare the same moving view with the chart disabled and enabled. Both include ordinary stones and shrubs. Frame readbacks ran separately.

| Eye | CPU preparation (µs) | GPU placement (µs) | GPU rocks (µs) | Whole GPU frame (ms) |
|---|---:|---:|---:|---:|
| 7 m | 13.6 → 31.4 | 25.8 → 27.0 | 40 → 591 | 7.69 → 8.40 |
| 20 m | 14.8 → 32.7 | 29.2 → 29.7 | 27 → 159 | 7.49 → 7.53 |

The 14-face shapes can still look angular. Shadows have bounded reach and overlapping contacts can over-darken. Reflections and bathymetry omit the individual forms. Loose gravel from the original GPU pass remains visual only. Chart blocks shrink about their supports over the final 28% of their visible range, bounded by 550 m and terrain detail. Flight contact retains full-size geometry.

## Reproduce

Run from the repository root with the usual assets. For static shots use zero frames with the motion and temporal flags unset. The lab accepts eye XYZ, heading, pitch, roll, sun heading, sun elevation, vertical FOV and density after the dimensions.

```sh
make -f Makefile -f research/shoreflora/lab.mk build/shoreflora-lab build/shoreflora_chart build/shoreflora
build/shoreflora_chart
tools/validate build/shoreflora
mkdir -p .cache
export SHORE_PAIR=1 SHORE_MOTION=1 SHORE_TAA=1 SHORE_WARMUP=8
SHORE_SERIES=1 build/shoreflora-lab vatn .cache/bank 20 1920 1080 -5399.54 9549.21 7.05 -50.40 -18.4 0 79.60 33 55 168
python3 research/shoreflora/tracks.py .cache/bank
build/shoreflora-lab vatn .cache/near 24 1920 1080 -5399.54 9549.21 7.05 -50.40 -18.4 0 79.60 33 55 168
build/shoreflora-lab vatn .cache/wide 24 1920 1080 -5369.49 9524.35 20.05 -50.40 -18.4 0 79.60 33 55 168
```

The other two static poses use `olden` with `4352.69 -399.91 19.84 -101.93 -18.4 0 28.07 33 55 168` and `vatn` with `9343.70 -7738.05 1141.99 -28.84 -18.4 0 101.16 33 55 168`. The tracking script uses NumPy and OpenCV.
