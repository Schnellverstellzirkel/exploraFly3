# Acrylic detail from the moving seat

Rectify the left return and curved front pane of the [recorded landing](https://youtu.be/SvJ_o_QdmI0?t=118)
into their own coordinates using the [rig](rig.md) and [windscreen](screen.md).
Compare all 930 native 1920 × 1080 frames with the same cabin poses from
the engine. The averaged port chart retains a narrow clearing beside a
curved cluster of glints. The front chart retains a diffuse vertical trail
and a small amber mark under the seal. Unrelated sky and propeller features
move through those measurements. The original procedural marks were finer
and more uniformly distributed. The simulated folded edge also had only
one dominant reflection.

## Material

[Gu et al.](https://diglib.eg.org/items/2211d001-3ee3-4228-aa34-ccf479ef29ad)
describe spatially varying contamination.
[Recent glazing measurements](https://link.springer.com/article/10.1007/s40940-024-00281-0)
quantify the halo of a source seen through a sample.
[BRDF analysis of polymer scratches](https://www.sciencedirect.com/science/article/pii/S0300944023005313)
and [real-time glint rendering](https://arxiv.org/abs/2507.02674) motivate
evaluating the response against a distribution of local slopes.

* Locate the marks in millimetres. For example, the small arch bead is
  near (−260, 217) on the curved sheet. The bright residue near
  (−54, −13) on the port return is about 3 mm long on each side of its
  peak. Model elongated deposits with parabolic centrelines and Gaussian
  sections. Project the light-to-eye direction change onto each tangent.
  Add footprint variance to the squared radii and scale down the peak.
  This is a local convolution approximation for curved profiles.
* The broader layer near the bond attenuates the transmitted image and
  scatters skylight. Extending its cooler colour to the entire windshield
  increased whole-film RGB error to 9.605 codes. Keep it local to the
  residue. Both rendering modes use the same material before camera
  response. The runtime samples no movie data.
* The lip lies as much as 19 mm off the nominal side plane. Fit seven
  cubic Hermite knots to the actual lip in `Mesh::bow`. Reproject the
  nearest section toward the moving eye and resolve the two illuminated
  faces separately. A narrow screened return inside the aperture moves
  by the normal component of 2 t tan(θ) for refracted angle θ, using
  index 1.493 and an assumed 4.5 mm sheet. Thickness, deposit type,
  colour, wear and the mixture of shadow and reflection are estimates.

## Checks

```sh
build/fly --airfield --glasses --film approach.mp4 --fps 30 --seconds 31 --mute --size 1920x1080
python3 research/traveler/glaze.py "$SOURCE" approach.mp4
python3 research/traveler/compare.py "$SOURCE" approach.mp4
make -f Makefile -f research/traveler/lab.mk build/traveler-timing
build/traveler-timing 1920 390 120 1
```

[glaze.py](glaze.py) verifies the shader coefficients and samples physical
patches projected into both images. Maximum projected lip fit error was
0.128 mm over the tracked eyes. Exclude the publisher graphics and frame
boundary and use camera elevation to keep the horizon out of the front
measurements. Detail is the mean absolute luma residual against a Gaussian
with σ = 4 chart samples. Motion uses consecutive registered luma differences.
The wipe is a subset of the side patch. All errors are in 8-bit codes.

| RGB MAE | Side | Wipe | Lip | Front | Bond |
| --- | ---: | ---: | ---: | ---: | ---: |
| 56196c0, seconds 131 and 142 | 5.74 | 6.50 | 33.09 | 7.44 | 14.85 |
| 118a3ce, same seconds | 5.73 | 6.50 | 33.09 | 7.44 | 14.85 |
| eec10e5, same seconds | 6.53 | 10.24 | 17.63 | 5.53 | 6.93 |
| 3b98267, same seconds | 5.22 | 7.12 | 16.30 | 5.07 | 6.50 |
| eec10e5, eight check stills | 8.42 | 10.82 | 19.74 | 6.53 | 9.45 |
| 3b98267, eight check stills | 7.44 | 8.15 | 17.83 | 6.39 | 9.17 |
| eec10e5, 930-frame film | 9.55 | 11.26 | 20.16 | 6.06 | 9.28 |
| 3b98267, 930-frame film | 8.61 | 8.70 | 19.42 | 5.81 | 8.94 |

The stills use the [existing fit and check split](screen.md), with 12
repeats of each pose in the two recent builds. The whole film also
informed feature identification, so these checks share the source take.
Side detail rose from 1.59 to 1.67 against 1.79 recorded. Front detail
rose from 0.58 to 0.63 against 0.70. Lip motion rose from 1.70 to 2.00
against 3.82, but lip detail fell from 8.03 to 7.65 and its temporal
error grew from 4.35 to 4.54. Whole-film RGB MAE rose from 9.385 to
9.396, temporal MAE fell from 4.008 to 3.999 and PSNR held at 24.02 dB.

For a 59° left turn, apply one −468 count horizontal input at 0.0022 rad
per count on frame 2 of 29 starting at t = 13 s. Reproject a clear 52 ×
42 mm patch of the port light, from (−95, −42) to (−43, 0) mm. Its 99th
percentile absolute luma change stayed at 6 codes in glasses and 4
unaided. The inner edge itself is much less stable. Extending the patch
from (−95, −50) to (−20, 2) mm gave 99.9th percentiles of 72 and 78.
Six other looks per mode covered the sill, both sides, the sun, the arch
and 2× zoom. A native probe passed Vulkan synchronization validation.

On a shared Radeon 780M, alternate baseline and change in the order
ABBA BAAB. Each run warmed up for 96 frames and timed 120 frames with
glasses from frame 390. The median of four adjacent paired differences
was +0.040 ms for cabin and airport together, +0.078 ms for the full
frame. Raw frame medians were 4.326 and 4.540 ms. The unchanged terrain,
trees and resolve stages together also varied from 2.934 to 3.054 ms
across the two groups. These runs include substantial timing variation.
