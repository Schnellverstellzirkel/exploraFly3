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
240 × 400 mm shoot supplies all three representations.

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
the four unions within 0.7 points of their parent at heights 128, 144,
192 and 224 pixels. Use the surface alpha test at 0.5 and trilinear mips
selected by the longest UV derivative. The fit is approximate at oblique
angles and individual holes still differ.

The [birch selection histogram](crossing.md) admits two increments for a
conifer, seven bins apart. Charge the sections first, including allowance
for their overlapping pixels, and charge the balance at strand resolution.
Both steps fit the same 1024 × 512 triangle upper bound. The ten-slot
working buffer uses 2,917,088 bytes. The immutable section atlas uses
7,569,408 bytes. Generating all four sets of sections and the underlying
sprigs took 42–50 ms at startup on the test host.

## Fixed camera and motion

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

## Reproduce

```sh
make -f Makefile -f research/forest/lab.mk -f research/branches/lab.mk \
    build/forest-sprays build/branches build/inspection build/forest-orbit
build/forest-sprays
build/branches 3 woodland
tools/validate build/inspection /tmp/forest 6 1920 shoots
for view in spruce pine zoom
do
    tools/validate build/forest-orbit "/tmp/$view.rgba" 960 32 "$view"
    python3 research/forest/zoom.py 960 "/tmp/$view.rgba"
done
tools/validate build/forest-orbit /tmp/crossing.rgba 960 24 crossing
```
