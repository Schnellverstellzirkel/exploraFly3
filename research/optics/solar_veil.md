# Sunlight at the entrance to the wearable lens

Watch the turn in the [pilot's video](https://youtu.be/SvJ_o_QdmI0?t=146)
near 147 s. From native frame 868 to 872 after the 118 s cut, compare
444 × 260 pixels at (290, 138). A cool streak and milky light pass
over the opaque shell beside the side window. An amber peak follows
the bend in the trim more closely than it follows the solar ray.
The aperture data can explain only part of this event.

## Identify the light path

[Hullin et al.](https://resources.mpi-inf.mpg.de/lensflareRendering/pdf/flare.pdf)
trace internal reflections through the lens. [Polynomial transfer](https://link.springer.com/article/10.1007/s00371-024-03625-7)
can approximate a prescribed lens cheaply. The
[PBFG study](https://openaccess.thecvf.com/content/ICCV2025/papers/Zhu_PBFG_A_New_Physically-Based_Dataset_and_Removal_of_Lens_Flares_ICCV_2025_paper.pdf)
distinguishes reflected images from diffuse glare. This camera's
optical prescription and sensor crop are unknown. Fit an effective
first-order transfer in ray slopes, with separate widths and channel
weights for scatter and for two displaced images.

* Solve the angular coordinates with the [independent light direction](../traveler/sunlight.md)
  from the propeller shadows. Sample 8 × 8 means on eroded interior
  blocks of shell, seal and upholstery. Undo the approximate toe,
  midtone gain and vignetting. Subtract the median pilot-minus-game
  residual at the same sensor locations in eight nearby frames with
  the sun hidden. Cap this correction at 0.025 exposed units per
  channel to exclude changing silhouettes.
* On frames 868 and 869, [fit](solar_veil.py) four normalized lobes to
  the remaining linear RGB difference. Solve nonnegative channel
  amplitudes with robust reweighting within each nonlinear trial.
  The two displaced images centre at 0.635 and 0.796 times the
  projected solar slope. The first is roughly circular with width
  0.051 in tangent space. The second has principal widths 0.023 and
  0.184, rotated 0.103 rad from the sensor axes.
* The broad component reached the search limit of 0.24. Contract it
  to 0.19 and reduce its power to avoid extending the local fit into
  unmeasured areas. Removing the narrow component raises mean
  absolute linear residual by just 0.00008, against 0.0049–0.0058
  for each of the others. Keep the existing tight optical PSF there.
  These parameters are consistent with internal reflections but two
  views do not identify their precise origin.

## Measure through a partly covered window

The [temporal reconstruction](../../shaders/optics.comp) compresses
large highlights. The [tight guide](../../shaders/optics_bloom.comp)
also rolls off the point source to protect adjacent edges. In the
unfiltered HDR buffer at 1080p the strongest raw solar sample reaches
1142, about 12000 after exposure. At the top of the pulse a reading
limited by the previous temporal expansion floor would retain under
one tenth of the direct beam.

The [wide pass](../../shaders/optics_veil.comp) measures the part
above the guide shoulder in the current raw image. Project a solar
disc of angular radius 0.00465 through the lens Jacobian, account for
jitter, clip to the active array and sum with the projected pixel
solid angle. Keep the measured transmission of foreground glazing.
A cabin pixel carries negative axial depth and contributes no direct
beam. For ordinary clear rays the direct measurement suffices.

A [hardware teardown](https://pdf.dfcfw.com/pdf/H3_AP202409181639911783_1.pdf#page=11)
reports a lens diameter near 5.55 mm. Treat this as an estimate for
the collecting front surface. A 0.33 m distant post can shade the
small entrance pupil while the outer element still catches stray
rays. Its projected radius here is about 13 pixels. Estimate the
range on the central and four limb rays. Combine the two apparent
discs with a cubic edge profile whose projected integral is one.
Outside the direct disc, sample the local excess sky radiance over
a second sky ray on the same meridian at 28 mrad. Divide by the
difference in the [unit aureole](../../shaders/solar_halo.glsl) to
estimate transmitted beam strength. Both rays must reach the sky.
A fully covered front surface sees none. Cloud, glass or sky
gradients can bias this estimate near the edge.

The front surface supplies up to 72% of the effective stray-light
signal. Cap this transfer smoothly with the measured strong-source
shoulder. The maximum incident response is 0.35 exposed steradian
units, spread over the three lobes, whose integrated RGB shares
sum to 3.56%, 4.15%, 4.44%. The mixture, cutoff and shoulder are
empirical. They describe the camera and development together.
Add this slowly varying illumination before [development](../../shaders/glasses.comp),
including it in the local edge guides. Keep it out of temporal
reconstruction, the meter and the direct observer's path.

## Hold out the adjacent frames

Decode the original and lossless exports at native resolution.
Use the same [pixel ownership](../traveler/gaps.md) throughout.
Exclude titles with [the usual support](../traveler/compare.py).
For the shell, take pure shell, padding and seal blocks with an
additional 12 px erosion, within 460 px of the solar ray. Count
temporal change over successive visible pairs by the later frame.
Below are RGB and temporal Y′ mean absolute errors in code values.

| Build | Frame 867–872 | Shell 867–872 | Shell 867, 870–872 | Whole frame 861–882 |
|---|---:|---:|---:|---:|
| 56196c0 | 11.02 / 4.65 | 14.89 / 4.81 | 13.06 / 4.91 | 10.19 / 4.32 |
| 118a3ce | 11.02 / 4.66 | 14.89 / 4.82 | 13.06 / 4.92 | 10.19 / 4.34 |
| 5f1eae5 | 8.20 / 3.90 | 16.51 / 4.69 | 14.50 / 4.71 | 7.14 / 3.63 |
| First central-only trial | 6.99 / 4.01 | 7.51 / 5.97 | 7.74 / 5.53 | 6.81 / 3.67 |
| 07ccba7 | 6.78 / 3.78 | 6.28 / 4.04 | 6.07 / 4.57 | 6.75 / 3.62 |

The adjacent four frames with 667,253 shell pixels check the spatial
fit and share one passage through the sun. The central-only trial
also had slightly different channel weights and shoulder. The
response remains too short around complete occultation. Across
the full 22-frame burst, shell RGB improves from 7.83 to 5.27 while
its temporal error rises from 3.23 to 3.37. The clear side window
within 250 px loses 0.13 RGB codes during the six direct frames.
Across 930 H.264 frames RGB changes from 7.108 to 7.098, PSNR from
26.63 to 26.65 dB and temporal Y′ stays at 3.601 to three decimals.

## Reproduce

Run from a built checkout, using the same baseline labels and local
reference for every build. The optional fit used the 31-second
control H.264 export at game second 0. For the lossless burst use
the same CLI starting at game second 28, as below.

~~~sh
make -f Makefile -f research/optics/quality.mk -f research/traveler/gaps.mk \
    build/fly build/solar-check build/delivery-check build/survey-gaps
tools/validate build/solar-check
tools/validate build/delivery-check
build/survey-gaps classes.bin
build/fly --single --airfield --glasses --start 28 --film trial.mkv \
    --size 1920x1080 --fps 30 --seconds 2 --mute
python3 -m research.optics.solar_veil "$SOURCE" classes.bin --start 0 --fit control.mp4
python3 -m research.optics.solar_veil "$SOURCE" classes.bin before.mkv trial.mkv
~~~

## Clipping, other cameras and cost

[The synthetic test](solar_check.cpp) moves an opaque edge, changes
its distance and moves the light to the field boundary. With all
incoming rays blocked, an opaque edge 15 m away covering the sun, or
the entire source outside the array, the maximum difference from the
unilluminated control was zero. This held on both lenses at 637 × 359,
392 × 611, 1920 × 1080 and 2304 × 1296. Moving the same edge from 15 m
to 0.32 m let sunlight fall on the front element. At 1080p this
changed mean RGB by 0.36–0.37 codes. A full embedded source gave
5.10–5.29. The peak change at 9° vertical FOV was 78 codes.

Compare 54-frame lossless cockpit clips at 30 Hz from seconds 4
and 15 on routes 1 and 2 as in [the motion checks](landing_edges.md).
Both Olden clips and the first Geiranger clip were byte-identical
after decoding. The second Geiranger clip had 0.028 RGB mean absolute
difference. Its sun moves behind cloud from (838, 18) to (881, 54).
Peak exposed radiance there remains 24–41 at four sampled times.
The front-surface sky estimator is inactive on those cloud depths.
The direct observer's stills at game second 4 on each route, second
13 in Kerrville and 28.9667 in the sun were byte-identical.

One additional layer in the fixed 120 × 68 guide costs 65,280 bytes
of pixel payload. The existing wide dispatch uses 135 groups, each
integrating at most 24 × 24 incident samples when the source overlaps
the field. The full-resolution lens reads the new layer once. No new
dispatch, CPU readback or feedback to the direct observer is needed.
The 142-shader runtime manifest included the new pass. Vulkan validation
covered the packaged shader set, both [resident resize](../../tests/resident_resize.cpp)
round trips with fallback and rollback, [the neutral sweeps](delivery_check.cpp),
the horizon and the temporal resolve tests.

Alternate control, candidate, candidate, control on a Radeon 780M at
1080p with 96 warmup frames per run. Use the [build and timing tools](edge_motion.md#reproduce)
with `build/traveler-timing 1920 855 60 1` and
`build/flight-cameras 1920 72 2 1`. Mean resolve time was
2.417 → 2.367 ms on the approach and 2.579 → 2.529 ms on route 1.
Both differences are smaller than the variation between repeats.
