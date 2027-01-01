# Short concrete and steel spans on the Olden island

The road east of the lake broke at Ornes because the Norwegian road
graph marked 7.03 m as [off ground, medium L](https://register.geonorge.no/data/documents/Kartleggingsinstrukser_Fotogrammetrisk%20registreringsinstruks%20for%20FKB-Vegnett_v3_fotogrammetrisk-fkb-vegnett-v46-2018-01-01_.pdf#page=10).
Terrain paint ends at both banks. Those endpoints and the short slab
geometry were missing a connection in both 56196c0 and 118a3ce. Breng
had an analogous gap with a pair of overlapping round ends. Checking
the wider road network against [Oldevatnet aerial footage](https://norwayabove.com/clips/98373def-1ca5-4d65-8275-70173f04222a)
also exposed two separate road ends in the game at Bakyri. Around 7.5 s, the preview shows a narrow road crossing
a tree-lined channel, a bend and a gravel pull-off. NVDB and Vegnett
identify the crossing independently of the camera position.

[Geometric overpass extraction](https://static.googleusercontent.com/media/research.google.com/en//pubs/archive/37364.pdf)
combines road vectors with a digital surface model. A [2026 review](https://link.springer.com/article/10.1007/s11831-026-10580-0)
examines the uses and limitations of lidar in road reconstruction. Here
the registry supplies dimensions. The surface model tests the elevation
and alignment of the rendered approaches.

1. Keep active NVDB concrete slab road bridges 4–12 m long and steel
   beam bridges 4–20 m long, with a principal span of at least 70% of
   their length.
   Require two distinct degree-one paved ends within 5 m of the registry
   endpoints, compatible direction and a gap within 1.5 m of the recorded
   length. Find paved links on both sides at 10 and 20 m beyond each end.
   For two adjacent spans sharing a road link, measure at 5 and 10 m.
   Use the matched ends for position and direction. At Breng this moves
   the axis midpoint by 3.0 m.
2. On each of 17 sections take the median of seven surface samples over
   the central 52% of the width. Fit a straight line to those heights.
   A transient raised return can obscure part of a crossing. If the fit
   fails the RMS check, fit the 20th percentile of 15 samples over the
   middle 74% of each section. Require at least 55% of all 255 heights
   within 11 cm and refit the agreeing set. Briksdal II has 152 inliers.
   Require RMS below 10 cm, slope below 10%, and a central depression of
   at least 0.5 m in the bare-earth model. Use the Olden water datum
   correction of −34.05 m. The two products share sources and points are
   interpolated. The residual only checks fit to those samples.
3. Build a solid plate or twin girders and abutments using registered length,
   longest span and width. A simple span-to-depth estimate and the existing
   rail model approximate the missing sections. A [2019 view of fv. 5724](https://commons.wikimedia.org/wiki/File:Oldedalsvegen_Fylkesveg_5724_by_Oldevatnet,_Stryn,_Vestland,_Norway,_2019_July.jpg)
   shows the narrow broken white edge lines and small unsealed shoulders.
   This was a visual check of the nearby road, with no pixels used as assets.
   Follow surveyed edge classes onto 14 m raised approaches, splitting the
   asphalt at paint boundaries. Continue the 6 m dash cycle using distance
   along each source chain. Simplification causes small phase differences.
   Narrow the pavement below the exposed sides during lane upload. This
   keeps a vegetation exclusion below the mesh without wide rounded ends.
   The packed lane and terrain data stay unchanged.
4. Briksdal I and II share an 11.6 m road link. Use one midpoint section
   on the chord between the deck ends. Check the tangent, road widths
   and surface elevation from both spans. Both approaches interpolate
   toward this common position, orientation and width, including line
   markings. Their outside approaches blend into the bank over 10 m.
   Check the mesh vertices at the join to 0.01 mm before GPU packing.

| Registry ID | Site | Span × total width | Centre above datum | DOM fit RMS | DOM over DTM |
| --- | --- | ---: | ---: | ---: | ---: |
| 272321349 | Ornes | 5.85 × 5.04 m | 10.040 m | 9 mm | 1.71 m |
| 272321360 | Breng | 6.50 × 3.92 m | 21.597 m | 3 mm | 1.78 m |
| 272321364 | Bakyri | 13.62 × 3.95 m | 14.334 m | 6 mm | 3.51 m |
| 272321593 | Briksdal I | 10.26 × 4.40 m | 88.719 m | 3 mm | 1.79 m |
| 272321590 | Briksdal II | 6.59 × 4.21 m | 89.408 m | 37 mm | 2.17 m |

The simplified game terrain retains the roadbed under these bridges. The
narrow channels visible in the DTM are mostly filled. Check the drivable surface
in strips at most 1 m long against the three nested terrain resolutions
using the building foundation solver. Bakyri requires raising the profile
by 0.586 m. The other four need no lift. Close views can still show
the asphalt texture change where the meshes meet. These bridges are
visual geometry outside terrain collision.

## Reproduction

See [credits](BRIDGES.md) and the [lane build](README.md). Run from the
repository root after the v02 marking step with NumPy, SciPy, tifffile and
imagecodecs. The script downloads ten 112 × 112 windows on the 0.5 m
lattice and checks their registration and decoded SHA-256 digests.

```sh
python3 research/lanes/slabs.py > .cache/lanes/slabs.inc
cmp .cache/lanes/slabs.inc engine/lanes_slabs.inc
make -s -j2 build/lanes-bridge build/lanes-guards-check build/lanes-check build/look
build/lanes-bridge
build/lanes-guards-check
tools/validate build/lanes-check
tools/validate build/look .cache/lanes/ornes.png 6425 5640 61 85 -18 0 193.1 51.4 44 1920 168 9.35 1080 assets/olden.efh
tools/validate build/look .cache/lanes/breng.png 12205 13464 57 115 -45 0 193.1 51.4 38 1920 168 9.35 1080 assets/olden.efh
tools/validate build/look .cache/lanes/yri.png 4304 342 37 -87 -19 0 193.1 51.4 38 1920 168 9.35 1080 assets/olden.efh
tools/validate build/look .cache/lanes/briksdal.png 5228 -6270 136 -11 -33 0 193.1 51.4 40 1920 168 9.35 1080 assets/olden.efh
```

Compare the Ornes crop at (1360,645) with size 560 × 230 in the 1920 × 1080
render. The two road caps disappear under a continuous deck. The older
beam meshes retain their exact vertex and triangle counts. The first pair of concrete slabs adds
1,288 triangles and 59,280 packed vertex and index bytes. After clipping
that pair there are 14 more local road segments (112 bytes) in a single Olden load.
The tests also check bank contact, raised deck clearance, orientation,
far-origin stability and the width of the covered road ends.

On a shared Radeon 780M, time the same renderer with and without the slab
changes, retaining the new local relief. In two runs of 15 startup samples
the median for generating all bridges went from 0.14–0.15 to 0.24–0.27 ms.
Filtering and repacking the lane table ranged from 43 to 52 ms across the
four runs. Any startup effect of the local trimming is small compared
with that variation.

At the Ornes camera above moving east at 20 m/s and north at 0.5 m/s, the
median Vulkan villages timestamp went from 0.015 to 0.038 ms over 36 frames
at 24 Hz following six warmup frames. In a low pass starting at
(6494,5598,29) with velocity (18,3,0.4) m/s, yaw 108°, pitch −34° and
vertical field of view 49°, the road occupies much more of the screen.
The same pass took 0.157 ms with the short slabs. Full-frame times varied
appreciably with other work on this host. These figures are local costs.
Across 24 close frames, 9,194 of 9,200 tracked image corners returned
within 0.75 pixels of their starting position using 23 × 23 pyramidal
Lucas–Kanade windows. Their p95 return error was 0.023 pixels. This check
favours stable textured areas and does not measure silhouette aliasing.

Compared with 11d003b, the 1024 × 445 crops at (370,312) for Bakyri and
Briksdal now show the full road connection, low parapets and abutments.
The three additional spans use 2,152 triangles and 95,856 packed GPU
bytes. On synthetic dry ground the five short spans together add 31
segments (248 bytes) during upload. Generating all eight bridges took
0.51–0.75 ms per iteration over three runs of 256 on this host.

At the Bakyri camera above, move at (−19,6,−0.25) m/s for 24 frames
at 24 Hz after six warm-ups. Toggling only the three additional spans
and their road trim on a Radeon 780M raised the median villages timestamp
from 0.051 to 0.126 ms, and the frame median from 12.60 to 12.87 ms.
Using the same corner test on the central 960 × 540 pixels, 9,087 of
9,200 tracks passed with 0.044 px p95 return error. The old open gap
had 9,081 passes with 0.012 px p95. The thin rails remain prone to
high-contrast subpixel aliasing.
