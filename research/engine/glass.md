# Filtering wear on transparent surfaces

A camera sees the ground, propeller, glazing and instrument covers at
different depths. The [landing](https://youtu.be/SvJ_o_QdmI0?t=137)
has sparse flecks near the sun. Several foreground glints have a much
larger angular width than the fine steel cables behind the seal.
Fitting a bright streak without measuring parallax would make a poor
constraint. A line near the runway had a 22 px residual standard
deviation when forced onto a rigid 55 cm plane over 55 confident
detections. A direction in the aircraft frame fit to 4.8 px. The real
source and the metric translation of the head are both uncertain. We
leave this feature out.

## Representation

[Scratch iridescence](https://rgl.s3.eu-central-1.amazonaws.com/media/papers/Werner2017Scratch_3.pdf)
describes the role of groove direction in diffracted radiance.
[Precomputed spatially varying scattering](https://u-toyama.elsevierpure.com/en/publications/rendering-of-scratched-transparent-materials-using-precomputed-sv/)
addresses both reflection and transmission through scratched transparent
materials. [Real-time image-based lighting of glints](https://arxiv.org/abs/2507.02674)
addresses moving light distributions and discrete microgeometry. Here a
single small source dominates visibility, the pilot can move and much
of the viewport can be covered by the sheet. Resolving a random set of
facets at each sample would compete with reconstructing the landscape.

Generate circular arcs in metric coordinates once. Distribute their
tapered areas across the texel lattice, conserving mass at seams. A
reversible groove tangent T and its negative give identical quadratic
moments. Store the trace S and traceless components (xx − yy, 2xy) of
the area-weighted sum of T Tᵀ. The fourth channel is independent dust
area. Filter these linear sums before reconstructing a preferred axis.
Seed each aircraft separately. The resulting 2048 × 1024 RGBA8 pyramid
costs 10.67 MiB and took 35 ms to build on one 7840HS thread. It adds
no external files to the game.

Let q be the tangent projection of the change in propagation direction
and θ the angle between q and a groove. Approximate the peak by
1/(1+k cos² θ). The distribution represented by the vector length gets
the oriented response, and the remaining mass gets its analytic azimuth
average 1/√(1+k). Broaden the peak near zero deflection. The sheet's
normal, direct visibility, frame coverage and viewing angle still act
at run time. This closure merges two equally strong orthogonal families
into a uniform population and omits spectral interference. The image
does not identify a unique groove profile or true dust density.

## Mip precision

A direct 8-bit encoding lost all dust after the fifth reduction. Double
the gain at each of the first five reductions, where even a long groove
loses half its peak coverage per octave. Adjacent texels now encode
g A and 2g B. To recover (1−t)A + t B with one trilinear instruction,
request fraction t/(2−t), then multiply by (1−t/2)/g. After gain 32 the
original sampler fraction suffices. Preserve the neutral code at 128
for signed components.

## Checks

Run `make -f Makefile -f research/engine/lab.mk build/glass`.
`build/glass` measures stored coverage and compares 64 angular samples
per occupied texel against the analytic integral. `tools/validate
build/glass DIRECTORY` captures the forward and side panes, shifted
gaze, zoom and reverse lighting.

In this seed the stored groove fraction stays within 1% of the finest
level across all twelve levels. Dust fraction falls from 0.000129 to
0.000122 at the coarsest level. On the 137 s reference sky, excluding
37 px around occluders, the 99.9th percentile of positive luma detail
relative to a 6 px Gaussian is 10.7 levels. Before adding the sheet it
was 1.2 in the engine. With angular wear the first measurement was 7.1.
This is a distributional comparison. Source scratches are not traced
or projected onto pixels. The eight-view RGB mean absolute error rose
from 12.944 to 12.959 because individual marks are in different places.

The Wyvern's canopy timing includes both the rotor and the sight. In a
six-run alternating comparison with efc606e the median of mean GPU pass
times fell from 0.625 to 0.533 ms at 2560 × 1440 on an RTX 4060 Laptop.
Full-frame medians varied by more than this across the runs. Recheck
with `build/flight-cameras 2560 480 1 1` at stable power.

## Isolating the work

The updated timers attribute about 0.019 ms to rotors at 1440p. A single
canopy-centre sample has always represented distant illumination across
the sheet. Move it to the static glazing vertex pass, flat-interpolated,
and keep the changing aircraft shadow, specular and transmission at
each fragment. On the six poses above plus an F4 cockpit view, before
and after PNGs match byte for byte on RADV. In two interleaved pairs
against aaa2800 the remaining canopy pass was 0.329 and 0.332 ms
versus 0.483 and 0.485 ms. Whole-frame rates were 201.5 and 199.7
versus 194.4 and 193.6 FPS. These were headless route 1 runs on the
laptop with a 480-frame window. Timing marks inside the pass may
include adjacent work. Use end-to-end times to judge the result.
