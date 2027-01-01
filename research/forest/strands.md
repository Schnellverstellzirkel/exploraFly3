# Resolving a conifer shoot

The [Chlorophyll ascent](https://youtu.be/VC_NUxbeA0E?t=163) gives a useful
camera test. The broadleaf clusters break up into separate leaves as the
camera passes. For conifer structure compare Ryan Hodnett’s Oslo photographs
of [Norway spruce](https://commons.wikimedia.org/wiki/File:Norway_Spruce_(Picea_abies)_-_Oslo,_Norway_2020-09-25.jpg)
and [Scots pine](https://commons.wikimedia.org/wiki/File:Scots_Pine_(Pinus_sylvestris)_-_Oslo,_Norway_2020-08-24.jpg).
Inspect 640 × 480 native crops at (1080, 3100) and (840, 1420) respectively.
The spruce carries long cascades of separate green tufts. The pine exposes
more old wood between dense clusters near the ends.

## What survives reduction

[Kuth et al., HPG 2025, Fig. 6](https://gpuopen.com/download/Real-Time_GPU_Tree_Generation.pdf#page=5)
use strand opacity for needles. [Bhokare et al., SIGGRAPH 2024](https://www.cemyuksel.com/research/hairmesh_rendering/Real-Time_Hair_Rendering_with_Hair_Meshes-SIGGRAPH24.pdf)
show how a larger supporting structure can drive many fine strands.
[Kapoulkine’s September 2026 foliage tests](https://zeux.io/2026/09/30/billions-of-triangles-redux/)
illustrate the loss of coverage under simplification. Here a reusable
240 × 400 mm shoot supplies every representation.

* The outer mask is a four-sample depth projection of the complete shoot.
  At the next scale each woody axis carries two inclined sections of its
  own needles. Each section stores tangent, pigment and coverage. Project
  along the same local Z axis at both levels and retain each strand’s
  depth displacement in the vertex data.
* At close range draw both visible tangents of the tapered strand and
  turn its normal across the width. The socket determines insertion
  points. As the section opens, restore needle length and diameter in
  millimetres independently of crown size. Short spruce needles use a
  chord with the integrated taper of the two measured spans. The paired
  pine needles keep their elbows and common roots.
* Use the [27-shoot geometry fit and spectra](shoots.md) derived from
  [Borysenko et al., data v2](https://doi.org/10.17632/h39f9t7fjg.2)
  ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)). The mean
  side chord of a circular cross section is π/2 radii. Equating escape at
  that chord to the measured open fraction gives radial optical depths
  0.693 and 0.501. The shader estimates direct escape along the remaining
  chord. This local approximation omits explicit needle-to-needle shadows.

| Two variants | Needles | Mean length, mm | Section triangles | Full triangles |
|---|---:|---:|---:|---:|
| Spruce | 7031, 7123 | 11.71, 11.80 | 496 | 14656, 14840 |
| Pine | 878, 866 | 51.89, 50.22 | 176 | 3710, 3662 |

Preserving each section’s projected area separately still lost 4.7–5.0
percentage points in the union of a 128-pixel spruce. Two sheets sharing
a stem overlap more after filtering. Fit the coverage targets against the
union at several sizes. In an orthographic CPU projection, scaling the
target by 1 + (mip + 0.25) × 0.137 for spruce and × 0.060 for pine brought
the four unions within one percentage point of their parent at heights
128, 144, 192 and 224 pixels. Use the surface alpha test at 0.5 and
trilinear mips selected by the longest UV derivative. The fit is
approximate at oblique angles and individual holes still differ.

The first trial at `d1eb3fc` used the [birch selection histogram](crossing.md)
with two increments for a conifer, seven bins apart. Charge the sections
first, including allowance for their overlapping pixels, and charge the
balance at strand resolution.
Both steps fit the same 1024 × 512 triangle upper bound. The ten-slot
working buffer uses 2,917,088 bytes. The immutable section atlas uses
7,569,408 bytes. Generating all four sets of sections and the underlying
sprigs took 42–50 ms at startup on the test host.

## First trial with fixed camera and motion

These are isolated Olden measurements on a Radeon 780M with the original
lighting and automatic exposure. Compare the tree changes independently
of later changes to the light and camera.

| Native image | 56196c0 | 118a3ce | Strands |
|---|---:|---:|---:|
| 12° spruce, whole image | 2.19 | 2.20 | 3.54 |
| 440 × 320 spruce detail at (1270, 770) | 2.23 | 2.24 | 8.22 |
| Crossing, first 0.5 s | 4.38 | 4.46 | 5.43 |
| Crossing, 2 s through 7 s | 3.68 | 3.68 | 3.63 |

Values are mean absolute luma residuals from a 9 × 9 Gaussian, σ 1.25,
in 8-bit codes. Use OpenCV BGR to grey and convert to float before
filtering. The stills are 1920 × 1179 PNG. The 960 × 540 crossing uses
24 Hz H.264 CRF 13. Inspect the first four close frames at 0.125 s
intervals in the 360 × 216 crop at (60, 148). Branches separate in depth
and expose smaller openings as they pass the camera.

For comparison, six native 440 × 320 crops at (860, 680) starting at
3.1 s at 2 Hz in [Sillerkiil’s Kõrvemaa drone footage](https://commons.wikimedia.org/wiki/File:Linav2strik,_motacilla_alba,_2021.webm)
gave a median residual of 8.84 with a 6.89–9.31 range. The game still
has lower broad contrast, with a luma standard deviation of 21.4 against
27.4 in the footage. Framing, optics and compression differ. High residuals
alone could indicate aliasing. Check against motion and the actual scale
of the strands.

| Sixfold zoom, local Y′ change at 960 × 540, 32 Hz | 118a3ce p99 / max | Strands p99 / max |
|---|---:|---:|
| Spruce | 0.34 / 1.09 | 1.17 / 3.66 |
| Pine | 1.07 / 3.46 | 1.15 / 3.72 |
| Birch | 0.99 / 3.70 | 1.00 / 3.71 |

Use the [fixed angular rectangles](crossing.md) on uncompressed frames.
An earlier pine trial had a 16.9-code step. Retaining the gradients of
direct and diffuse response across each parent and overlapping the two
depth transitions reduced the bright flash on its tip. The old spruce
was exceptionally stable because its close fan stayed flat.

At 1920 × 1179 the 12° inspection drew 80 sprigs and 225,232 triangles.
Median total GPU time for six samples was 8.86 / 9.29 / 11.42 ms in the
three builds. The 47° leader gave 10.28 / 10.99 / 11.70 ms. At 90 m
the corresponding times were 12.07 / 13.07 / 12.73 ms. The candidate
used Vulkan validation. Treat these short runs as a cost check.

## From a tuft to a crown

The first trial left bare spikes between close shoots and flat fans in
the rear crown. [Fabrika et al.](https://bioresources.cnr.ncsu.edu/wp-content/uploads/2018/12/BioRes_14_1_908_Fabrika_SKSS_Crown_Architech_Struc_Devel_Modelling_Spruce_14350.pdf)
describe how spruce branch angle varies with order and position on
the parent. [Laser scans of mature spruce and pine](https://pubmed.ncbi.nlm.nih.gov/33359208/)
also show considerable variation in branch divergence. In the model a
cubic centreline now sweeps down and turns toward its terminal bud. The
middle fan grows along that same curved stem. Older spruce side shoots
hang progressively lower and the pine tips incline upwards. Wide shoots
fold along their central twig using the existing four triangles. These
are growth rules inferred from the references, without individual tree fits.

Check light interception against the rasterized union of all branches
in [the beam test](../branches/README.md). Treating every tuft as an
independent occluder underestimated direct light. The 21-bin relative
RMS error was 8.98%, worst 16.28%. Multiplying the foliage optical
depth by 0.87 for spruce and 0.80 for pine accounts for gaps shared
within a clump. Error fell to 2.60%, worst 5.71%. The held-out 7.33 m
trees gave 2.7% RMS at six different elevations. The complete library
uses 138,458 triangles, with 14,202 in the largest spruce. The subpixel
area tests give RMS coefficients of variation of 0.67%, 0.51% and 1.18%
for the three crown resolutions.

Between the whole shoot and the two inclined sections, draw a single
section per tuft on its own three-dimensional axis. Keep the exposed
wood where axes meet. A spruce shoot takes 104 triangles at this scale
and a pine 88. The half-resolution sections target 0.914 and 0.95 of
their unadjusted coverage respectively. Projecting each assembly at
64, 96, 128 and 224 pixels high gave union areas within 1.4 percentage
points of their parent. The two inclined sections now start on this
surface and separate as their angle becomes visible.

Rank the projected tufts by area, inclination and local sky visibility
so more of the outer crown resolves before spending the budget on
buried needles. Charge only the incremental work for each finer level.
Rounding up to blocks of 256 triangles leaves room for more of the small
shoots under the same 524,288 triangle maximum. The 14-command stream
uses 4,391,728 bytes and the section map uses 8,773,632 bytes. Share
each charge between the bin below its rank and the next bin up. Drop
the whole boundary bin when saturated. Any admitted rank lies above
that bin, so its entire charge has already been counted.

## Final isolated check

The 8.5 m spruce at 47° now draws 1,301 shoots and 205,974 triangles.
Extending the paired sections alone had taken 389,360 triangles for
785 shoots at that site. Compare the 640 × 480 crop at (840, 340)
in both spruce and pine. The spruce has gaps between its outer tufts
and a continuous curve through the bud. The more crowded pine still
shows flat sprays in the rear, as does the 27 m spruce.

| Same Radeon and cameras | 56196c0 | 118a3ce | Final |
|---|---:|---:|---:|
| 12° spruce, whole image residual | 2.19 | 2.20 | 5.97 |
| 440 × 320 spruce detail residual | 2.23 | 2.24 | 9.90 |
| Crossing residual, first 0.5 s | 4.38 | 4.46 | 6.80 |
| Crossing residual, 2 s through 7 s | 3.68 | 3.68 | 3.69 |
| 3.65 m leader, GPU ms | 10.28 | 10.99 | 12.21 |
| 8.5 m spruce, GPU ms | 11.32 | 11.52 | 12.18 |
| 12° spruce, GPU ms | 8.86 | 9.29 | 11.20 |
| 6.4 m pine, GPU ms | 13.71 | 14.02 | 14.00 |
| 90 m stand, GPU ms | 12.07 | 13.07 | 12.29 |

The detail crop now has luma standard deviation 26.0. Its residual
exceeds the observed drone range, with some shimmer on the finest
strands. At 32 Hz the final zoom local p99 / maximum were 1.96 / 5.96
for spruce, 1.64 / 5.29 for pine, and 1.00 / 3.70 for birch. Sharing
the charge between bins reduced the two conifer maxima from 6.71 and
5.74. The earlier, less detailed shoot trial had smaller steps.

GPU medians use six samples without validation for the final column.
The validation repeat of those five views ranged from 10.55 ms at 12°
to 12.72 ms on pine.
Run-to-run variation is substantial. In a separate 1920 × 1080 game
capture on route 1 with the cockpit camera, glasses off at 4 s, the
mean absolute luma change from 118a3ce was 0.14 code over the frame.
This checks a more distant stand with the rest of the aircraft visible.

## Reproduce

```sh
make -f Makefile -f research/forest/lab.mk -f research/branches/lab.mk \
    build/forest-sprays build/branches build/branchesview build/inspection build/forest-orbit build/fly
build/forest-sprays
build/branches 3 woodland
tools/validate build/branchesview checks
tools/validate build/branchesview motion
tools/validate build/inspection /tmp/forest 6 1920 shoots
for view in spruce pine zoom
do
    tools/validate build/forest-orbit "/tmp/$view.rgba" 960 32 "$view"
    python3 research/forest/zoom.py 960 "/tmp/$view.rgba"
done
tools/validate build/forest-orbit /tmp/crossing.rgba 960 24 crossing
tools/validate build/fly --route 1 --mount cockpit --no-glasses --start 4 \
    --single --size 1920x1080 --capture /tmp/river.png
```
