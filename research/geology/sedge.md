# Raised sedges on the Norwegian benches

The old meadow fades out at 960 m. The [heath](heath.md) still shades
leaves on the stone above it, but a blade could never rise into a shot
across the slope. The test bench near (4427, −15073) in Geiranger had
zero shoots even at 3 m range.

## What belongs on the tread?

[NINA's Norwegian vegetation survey, R5e](https://www.nina.no/archive/nina/pppbasepdf/temahefte/012.pdf#page=157)
describes stiff sedge on stable, evenly moist ground in oceanic mountains.
The [E-Flora BC description of *Carex bigelowii*](https://linnet.geog.ubc.ca/Atlas/Atlas.aspx?noTransfer=1&sciname=Carex+bigelowii)
gives 4–6 mm blades, short rhizomes and stems 5–40 cm high. The
[Carex leaf arrangement](https://plant-directory.ifas.ufl.edu/plant-directory/carex-species/)
has three ranks. These constrain a growth form. The local surveys cannot
identify a species.

Use the [paired Kartverket surfaces](heath.md) to isolate shorter cover.
Sample every 2.5 m at 825–1380 m, green fraction above .67, snow below
.09 and upward normal component .81–.94. Exclude samples where anything
within a 3.5 m square stands more than .60 m from the terrain columns.
Distances include rubble and interpolation error. Data adapted from
[© Kartverket](../../assets/SOURCES.md) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

| Site | Samples | Median (m) | 90th percentile (m) |
|---|---:|---:|---:|
| Knee | 1,746 | .103 | .219 |
| Massif | 38 | .136 | .224 |
| Overlook | 1,135 | .041 | .194 |
| Strand | 1,297 | .092 | .194 |

Use Szilas's [public-domain Geiranger photograph](https://commons.wikimedia.org/wiki/File:Geiranger_fjord_rocks_and_vegetation.jpg)
at original size. The 564 × 344 crop starting at (3040, 1576) shows
short cover with irregular dark hollows. Subtract a 10 px Gaussian from
a 1.6 px Gaussian in green areas and divide by local mean luma. Median
dark-component bounds are 10 × 7 px. The 151 strongest local minima
have median nearest spacing 19.1 px. At an assumed 12 mm/px these imply
12 × 8 cm hollows separated by about 23 cm. Projection and plant height
are uncertain. This lower-elevation photograph only suggests the spatial
scale of grouping.

Run [sedge.py](sedge.py) from the repository root with the same cache and
dependencies as [heath_sites.py](heath_sites.py). The optional photograph
measurement also needs OpenCV.

```sh
python3 research/geology/sedge.py --cache /path/to/rasters --photo /path/to/rocks.jpg
```

## Placement and light

The implementation follows [GPUOpen's curved grass patches](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-procedural_grass_rendering/)
and [Scherzinger's shared clump orientation across detail levels](https://media.gdcvault.com/gdc2026/Slides/Scherzinger_Aaron_AllRaysLeadToRome.pdf#page=82).
The existing indirect draw supplies four curved strips plus a contact
triangle per shoot. A jittered centre in each 32 cm neighbourhood drives
vigour, outward bend and density. Only four neighbourhoods can reach a
root. The ground anchors remain fixed in wind. Older leaves arch outward
and lose green pigment. Some stalks carry a short brown spike.

Only vacant meadow samples in Geiranger and Olden enter the extra test.
The population fades in between 710 and 950 m and out from 1220 to
1600 m. Reject steep triangles and any cell with nonzero slip support.
The centre of each 2.5 m tile is strictly inside a 10 m bilinear cell
with nonnegative corner weights, so a zero test clears the whole tile.
Filter by survey, angular rank and clump before the shared four-sample
geology estimate. Its snow, rootable fraction and heath height keep blades
off snow and suppress them under the taller crowns. This estimate omits
fine projections. Some blades can still appear against bright chips.

Blend measured pasture and green-mat pigments to approach .056 diffuse
luminance at peak vigour. The woody belt uses the heath endmember and
height. Slope-aware skylight includes the return from the terrain.
The old cloud, grove, shadow, aircraft and mist terms remain active.
The computed 90th percentile tip height above the supporting plane was
.186 m on the Geiranger shelf at 12 m and .197 m at Knee. The return
statistics above include gaps, whereas these tip estimates condition
on a shoot being present.

## Coverage and motion

Keep the angular sampling budget while an upright 5 × 120 mm blade
projects to 9–18 square pixels. At larger sizes limit overlap per square
metre. At smaller sizes the ground scan takes over. The same continuous
rank tapers each withdrawal. Filter the ribbon perpendicular to its
projected axis with opacity equal to visible width divided by filtered
width. Cap that expansion at 8× to keep faint edges from claiming depth.
Dual-source blending preserves the winning axial distance. The fallback
blends RGB only, preserving the previous distance. Forced fallback at
Knee differed by .12 luma codes mean absolute at 3 m and .0013 at 10 m.

At 1120 × 700, heading 34°, pitch −8°, vertical field 41°, approach the
Geiranger target (4427.02, −15073.14, 975.0). Compare with the same
ordered cameras on `4e4db87`. Changes count pixels with absolute luma
differences above two 8-bit codes. The last column is the signed change
across the entire frame.

| Range | Shoots before | After | Changed | Mean shift |
|---|---:|---:|---:|---:|
| 24 m | 0 | 50 | 0.06% | <.01 |
| 12 m | 0 | 509 | 1.44% | −.04 |
| 6 m | 0 | 1,517 | 13.41% | −.70 |
| 3 m | 0 | 671 | 17.01% | −.72 |

Roughly 91% of projected 12 m roots lay on green pixels in the original
image (G > .99 R and G > 1.17 B). This colour check includes occlusion
and cannot measure exact soil occupancy. The displaced ledge 9 m east
remained visually unchanged. Maximum root height discrepancy against the
CPU terrain across 28 Norwegian views was .19 mm. The ground cover and
lighting in a low Olden pasture and three Skye moors matched the original
PNGs byte for byte.

Move sideways at 1.8 m/s from (7115.158, 13653.558, 977.623) in Olden,
heading 139.373°, pitch −20°, 41° field, same resolution. Render 19 frames
at 60 Hz with temporal accumulation. Estimate axial depth by interpolating
inverse distance over the projected ground candidates and reproject the
preceding luma into the new view. After the first three frames, RMS over
the interior rose from 1.70 to 1.75 codes in direct view and 1.23 to 1.25
through glasses. An initial opaque, unthinned trial gave 3.31 in direct
view. The metric includes interpolation error, parallax and blade motion.
Unsorted translucent crossings remain a limitation. At a fixed 0.58 m
eye height with temporal accumulation disabled, .056% of pixels changed
by more than four codes between frames. The root count stayed fixed.

## Cost

Radeon 780M, Vulkan validation, 1920 × 1080. Average the `roots` and
`blades` GPU timestamps after 14 warmups over 14 Geiranger or 16 Olden
frames. Each camera uses density 168, gain 9.35 and sun 193.1° / 51.4°.
These are short stage samples on shared hardware.

| Camera | Original total ms | Roots ms | Blades ms |
|---|---:|---:|---:|
| Geiranger displaced ledge, 12 m | .026 | .039 | .007 |
| Geiranger shelf, 12 m | .027 | .067 | .122 |
| Geiranger shelf, 6 m | .035 | .078 | .233 |
| Olden low pasture, 12 m | .503 | .100 | .411 |
| Knee, 25 m above ground | .030 | .053 | .026 |
| Knee, 10 m above ground | .033 | .070 | .365 |
| Knee, 3 m above ground | .037 | .125 | .702 |

The last three cameras have horizontal position (7122.4783, 13644.9592)
and ground elevation 973.608 m on the bearing triangles. The 25 and 10 m
views use 144.35°, −31°, 52°. The 3 m view uses 244.35°, −17°, 58°.
At 3, 10 and 25 m respectively, 4,898 / 4,285 / 410 shoots changed
18.35% / 7.52% / .14% of pixels after eight warmups. The worst cost
is a low pass looking along a dense shelf. The active radius, 98,303
record limit and four blades per record are unchanged.

For static comparisons, run the [camera probe](../../tests/look.cpp)
at the same position in each checkout.

```sh
make build/look build/tufts
tools/validate build/tufts
build/look shelf.png 4420.37179 -15082.98904 976.66667 34 -8 0 193.1 51.4 41 1120 168 9.35 700 assets/fjord.efh
build/look knee.png 7122.4783 13644.9592 976.608 244.35 -17 0 193.1 51.4 58 1920 168 9.35 1080 assets/olden.efh
```
