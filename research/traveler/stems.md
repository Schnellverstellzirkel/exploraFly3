# Grounding the trees at Kerrville

A free look at the roadside stand revealed the problem directly. A tall
hardwood at (190.75, 201.31) m, viewed at roughly 21 m, covered about
20 pixels across its base at 1920 × 1080. Its shadow could disappear
entirely between the 1.125 m samples of the broad solar map. The higher
resolution atlas already had 3,577 of 3,600 pages in use for structures.

## The receiver

[Kuth et al.](https://coburggraphicslab.github.io/files/Kuth25RTG.pdf)
generate branches along shared stem trajectories.
[Capsule shadows](https://dev.epicgames.com/documentation/unreal-engine/capsule-shadows-overview-in-unreal-engine)
use a compact geometric approximation to estimate direct and diffuse
visibility separately. Here the procedural tubes already give us the
trajectory, fork, and taper of each main stem and the first four ascending
limbs. Keep the 12 normalized profiles. Share them between the mesh
generator and a static 1024² directory in solar coordinates.

* Project a point to the ground chart along the sun vector L using
  `q = p.xy - p.z * L.xy/L.z`. Index the projected curves including
  their support for filtering. A tree outside the camera frustum can
  still intercept a lighting ray.
* Start with the chord, refine along the tangent of the quadratic
  stem, and clip the buried end at the receiver elevation. Approximate
  the first two intervals of root flare with their piecewise linear
  taper. Two tapered segments through the midpoint of each ascending
  limb connect the trunk to the broad crown shadow. The upper twigs
  remain in the existing solar projection.
* Project the pixel axes onto the local receiver plane. A box pixel
  contributes a variance of 1/12 of its squared width along the edge
  normal. A solar disk contributes one quarter of its squared radius.
  Match their sum with the derivative of a cubic smoothstep of half
  width w, whose variance is w²/5. Filter both edges, including when
  their penumbrae overlap.
* Close to the foot, an upright cylinder occludes an azimuth fraction
  `asin(radius/distance)/π` of the sky. A short approximation fades
  into the surveyed diffuse visibility over two to five stem radii.
  It omits second-order bounce, root relief and individual grass blades.
  The longer terrain pixel axis transfers the small-scale correction
  back to the existing solar map through 8.7–21 cm. The broad shadows
  and their support at the edge of the survey remain unchanged.

On the survey in 5d34368 the directory, references and records take
12,722,208 bytes. They use the third storage-buffer slot of the terrain
compute pass. There is no per-frame CPU rebuild. Sharing the profiles
saved over 6 MiB versus the first version with explicit per-tree limbs.
During load the 64-reference bound per cell and the storage limit of
the device are checked.

## Checks

Build with `make -f Makefile -f research/traveler/lab.mk build/traveler-probe`.
These are independent free cameras. Their last six arguments are metres
across the runway, metres along the runway, metres above the ground,
heading, pitch and vertical field of view, in degrees for the last three.

```sh
build/traveler-probe side.png 13 3 1920 0 1 173 186 7 78 -6 41
build/traveler-probe opposite.png 13 3 1920 0 1 204.75 206.31 4 -110 -3 42
build/traveler-probe low.png 13 3 1920 0 1 193 195.31 1.7 -20 20 73
build/traveler-probe woods.png 13 3 1920 0 1 300 -900 34 125 -37 55
build/traveler-probe high.png 13 3 1920 0 1 425 636 210 68 -28 42
```

Check the continuous shadow beneath the three foreground trees, the
reversed projection from the other side, and the absence of a changing
attachment when the camera moves. The first pose produced identical
PNG files on the multi-draw and fallback paths under Vulkan validation.
The first prototype with just the trunk left a visible gap at the fork.

On the Radeon 780M I alternated the original and new receiver pipelines
in one process, kept the geometry and all other passes fixed, and used
10 timed frames each after warm-up at each of 15 free views. The median
airport cost change was +0.106 ms, with a maximum of +0.304 ms over the
woods. The median whole-frame change was +0.112 ms. Individual clocks
varied, especially in independent film renders.

For the full 930 frames, `research/traveler/compare.py` on the same
source track and native pilot footage at 118–149 s gave RGB MAE 7.055,
PSNR 26.74 dB and temporal Y MAE 3.575 before and after the change,
to reported precision. The gliding approach rarely brings this much
trunk detail into focus. The visible benefit is in closer flight.
