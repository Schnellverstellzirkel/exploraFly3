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

## Joining the limbs and lighting the bark

At the last branch junction, the old parent radius had already fallen to
7% of the starting radius. The daughter began at 57% of that same radius.
In the side view a thick branch began in apparent mid-air. For the two
resolved mesh levels, interpolate cross-sectional area to the junction,
keeping about half the starting radius there. Add one section on the
existing chord used for the last attachment before closing the tip.
Retain the trunk junction on all three levels. The remaining small forks
on the coarsest level meet masked shoots. This is a taper approximation.
[Comparisons of branching models](https://doi.org/10.1371/journal.pone.0093535)
show why exact cross-sectional conservation at every fork would be an
overly strong assumption.

When a 16 m template is scaled to a 7.98 m high tree with crown radius
5.38 m, its horizontal scale is 3.85 times its vertical scale. Transform
the geometric bark normal by the inverse transpose before applying the
cosine law. The leaf data stores an optical visibility gradient in
template coordinates and retains the original transfer.

The [Upper Guadalupe inventory](https://tpwd.texas.gov/publications/pwdpubs/media/pwd_rp_v3400_1163.pdf#page=41)
describes mixed floodplain hardwoods. A
[Texas live oak](https://dendro.cnre.vt.edu/dendrology/carddetail.cfm?ID=995)
develops darker scaly ridges with age. The measured crowns carry only
height and radius. Black alder and English oak serve as colour proxies
for the tall and spreading hardwood growth forms. These are European
measurements and cannot establish the exact local species.

I used the stem spectra in figure 3a of
[Juola et al.](https://doi.org/10.1002/ece3.8718).
From [the open paper](https://pmc-oa-opendata.s3.amazonaws.com/PMC8928865.1/PMC8928865.1.pdf)
extract the 1382 × 678 plot with `pdfimages -f 6 -l 6 -j paper.pdf curve`.
The zero and one reflectance ticks are at y 462.5 and 7.5. At x 261.4
the wavelength is 500 nm, with 0.888 px/nm. Use the legend colours at
y 550 and 584 for oak and alder. In columns 188–485 keep colour
directions within cosine .94 of each legend stroke after subtracting
the per-pixel RGB mean. Weight row centres by chroma projected on that
direction. Limit the alder search to the lower brown curve to separate
it from red linden. With the [D65 integration](../botanics/README.md)
and constant endpoints this gives linear RGB (0.194, 0.152, 0.104)
and (0.166, 0.131, 0.094). Changing the cosine threshold to .89 and .98
moved each channel by under .002. This measures sensitivity to the
plot extraction only. The twig factor 0.63 approximates the published
spruce branch to stem luminance ratio used by the
[generic branch model](../branches/README.md).

```sh
make -f Makefile -f research/branches/lab.mk build/branches
build/branches 3 hill-country
build/branches 3
```

The two three-build determinism and coverage tests passed. Hill Country
had zero degenerate triangles, 213 triangles at the coarsest mesh level
and 1.46 percentage points worst coverage drift across filter levels.
A first trial retaining every distal ring reached 309 coarse triangles
and was discarded. In 62 frames sampled every half second, 888 4 × 4
tiles centred on resolved spreading hardwood stems improved from
13.20 to 12.96 RGB MAE. These labels came from the original shader
geometry with a diagnostic material output. The 930-frame RGB MAE was
7.055 before and 7.056 after, with temporal Y MAE 3.575 in both cases.
The benefit is local. The paired shader test on the revised geometry
cost +0.009 ms median in the tree pass. In separate full films the tree
pass averaged 1.929 ms before and 1.941 ms after, including geometry.
