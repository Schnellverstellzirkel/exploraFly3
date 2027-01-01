# Grazing water and reflected sky

The first 560 columns of a low fjord pass looked nearly black under
cloud. At 16–28 pixels below each column's first water sample, the
projected RMS elevation spread was 109 mirror texels. At 28–52 pixels it
was 133. The filter capped the spread at 10 and mostly saw the shaded
forest. The cloud shadow passed under 1% of the beam where sky
visibility exceeded 97%.

## Isolating the return

Linear luminance × 1000 from the [colour probe](../color/capture.py),
every other pixel, before exposure. Compare `4509876` with `43b868f`.
Reflection includes glint. Both surface terms precede aerial perspective.

| Rows below bank | Reflected | Transmitted body | At eye |
|---|---:|---:|---:|
| 16–28 | 3.34 → 8.64 | .27 → .27 | 4.18 → 9.35 |
| 28–52 | 3.49 → 9.59 | .27 → .27 | 4.18 → 10.17 |

[Measurements in western Norwegian fjords](https://doi.org/10.1016/j.pocean.2026.103727)
show how strongly suspended material and blooms can influence colour.
These measurements give no local concentrations for this pass. We kept
the existing optical properties, projected Fresnel and sun glint.

* Projected area favours facets facing the viewer and the surface hides
  rays below the horizon. See [Heitz on masking](https://jcgt.org/published/0003/02/03/)
  and [HydroLight's rough surface model](https://misclab.umeoce.maine.edu/boss/classes/RT_Weizmann/HE5TechDoc.pdf#page=39).
  [Visible slopes](visible.py) integrates a Beckmann slice in the plane
  of incidence, weighted by projected area, Fresnel and Smith masking
  toward the source. Nine strata give a quadratic fit to the conditional
  mean slopes. Over 3,960 directions and spreads the reflected angles
  have .55° weighted RMS error and 5.58° peak error, before projection,
  clipping and parallax. The transverse axis still uses mip filtering.
* Interpolate between one, three, five and nine samples with projected
  spread. Minimum depth over nearby texels reduces jumps at cliffs.
  The available aperture compresses the lobe smoothly near image edges.
  The four mip levels and sparse samples can still leave streaks under
  sharp clouds. This deterministic planar approximation avoids a new
  history buffer or pass. See also the [SIGGRAPH 2025 treatment of rough
  reflections](https://advances.realtimerendering.com/s2025/content/Advances%202025%20-%20Raytracing%20the%20world%20of%20Assassin%27s%20Creed%20Shadows.pdf#page=66).
* A rough surface reflects light outside a telephoto view. Reserve a
  half-angle tangent of .4 at 4.8 m/s in the planar capture, scaling
  with the square root of wind speed. The player lens stays unchanged.
  Calm water under local shelter may lose detail when ambient wind
  keeps the mirror wide.
* In shadow, sunlight previously determined the path of all illumination
  through shoals. For a uniform sky and index 4/3, integrate transmission
  with weights 2c(1−F(c)) over incident cosine c. The transmitted share
  is .933542 and the weighted mean Snell secant is 1.192886. Blend the
  sky and beam secants by their share of transmitted luminance. Main,
  rear and panorama views share the same column calculation.
  [Verification](verify.py) integrates 32 sky directions over 16,384
  columns, half in full shadow. RMS RGB error against the same table
  fell from .00041–.00061 to .000012–.000016 across four media. This
  test isolates path error from the separate 1 nm spectral comparison.

## Exposure and motion

Decode each original as sRGB and divide mean Rec. 709 luminance below
the shore by the mean above. This cancels common linear exposure.
Tone curves, weather, slope and viewing angle differ. Use columns
[x0,x1) and rows [y−end,y−gap) above and [y+gap,y+end) below.

| Original | x0, x1 | y, gap, end | Water / bank |
|---|---|---|---:|
| [Geiranger ship](https://commons.wikimedia.org/wiki/File:View_from_ship_of_Geirangerfjord,_Norway.jpg) | 670, 860 | 660, 12, 65 | .84 |
| Same, darker bank | 875, 1050 | 669, 15, 62 | 1.61 |
| [Calm Geirangerfjord](https://commons.wikimedia.org/wiki/File:Geirangerfjord_10_2018_3354.jpg) | 1780, 2250 | 1490, 24, 125 | .74 |
| [Norddalsfjorden](https://commons.wikimedia.org/wiki/File:Storfjorden,_Norddalsfjorden.jpg) | 0, 600 | 594, 20, 110 | 2.40 |
| [Geiranger ferry](https://commons.wikimedia.org/wiki/File:Geiranger_fjord-norwegian-fjords-tunliweb.jpg) | 1580, 1980 | 1270, 20, 94 | 1.41 |
| [Handheld pan](https://commons.wikimedia.org/wiki/File:Geirangerfjorden.webmhd.webm), 14 frames from 16.89 s | 350, 505 | 368, 26, 58 | .60–.64 |
| Low pass | 0, 560 | 420, 12, 52 | .44 → 1.76 |
| Same, reflected cloud | 760, 940 | 422, 12, 52 | .85 → 3.44 |

The bright cloud exceeds these examples. In the 28-frame route 2
[game export](fjords.md), far row RMS rose from .55 to 3.24 display
codes with the cloud visible. Relative to contrast it fell from .196
to .146, compared with .155 for the ship and .132 for the pan. In 13
control views, glint p99 stayed at 247.56 and the zero-wind mean
absolute change was below .001 codes.

At 60 Hz the 99th percentile absolute change in display Y includes
actual camera and wave motion. The chase and zoom windows follow
[waterline.py](waterline.py). For the low pass, translate by (12,23,1)
m/s and turn 3°/s right from the pose below.

| Window | Frames | Adjacent p99 |
|---|---:|---:|
| Chase, far | 28 | .93 → 4.93 |
| Chase, cloud | 28 | 63.04 → 17.70 |
| Zoom, lower, 9° | 16 | 8.27 → 16.62 |
| Zoom, lower, 1.5°, pitch −4.8° | 16 | 22.13 → 5.57 |
| Low pass, x 0–560, y 432–472 | 18 | 2.93 → 5.93 |
| Low pass, x 10–570, y 485–643 | 18 | 23.28 → 14.00 |

At the stationary route 2 eye at 5 s, heading 122°, pitch −3.15°,
sweep 20 logarithmic steps from 54° to 1.5° with temporal filtering
off. Average display Y in the centre at tangent offsets ±.012 by ±.004.
An early wide filter without the aperture guard lost the cloud, spanning
90.9 codes with a peak step of 27.7. The final spread was 21.3 with a
peak step of 2.7. The original filter varied by 2.6 but missed most
of the cloud throughout.

## Cost and replay

Radeon 780M GPU milliseconds without readback. Average the medians of
two runs in reverse order, each with 12 warm-up frames and 72 moving
frames. The low pass uses 2194 × 758 and the rest 1920 × 1080.

| View | Land including water | Total GPU |
|---|---:|---:|
| Chase | 3.98 → 4.00 | 12.01 → 11.92 |
| Zoom, 9° | 2.87 → 2.88 | 7.70 → 8.67 |
| Low pass | 2.30 → 2.33 | 9.42 → 9.85 |
| Open sea at 12 m | 3.10 → 3.17 | 4.59 → 4.66 |

The wider capture sees more clouds at high zoom. In a separate 9° run
the cloud pass cost 1.55 → 3.11 ms and the mirror pass 1.29 → .65 ms.
Vulkan validation passed the water patch, both game exports, the low
pass and airfield approaches at 13 s and 24 s.

```sh
make -j2 -f Makefile -f research/color/lab.mk build/color-probe build/lens build/wateroptics
build/lens
build/wateroptics .cache/optics.fp16
python3 research/lakewater/verify.py .cache/optics.fp16
python3 research/lakewater/visible.py
build/color-probe vatn .cache/bank --look 290.91720 -18738.34364 25.61336 \
  83.702405 1.540550 -.776558 193.1 51.4 35.301003 2194 168 9.35 758 \
  --stride 2 --shift -12998
```

## Skipping hidden clouds

In `bee8abd`, the mirror's depth prepass also supplies the reflected
cloud dispatch. For background see [Barsky's low-resolution cloud
reconstruction](https://simonbarsky.com/portfolio/clouds/). Four
gathers give the farthest opaque depth over all 4 × 4 mirror pixels
that can read a cloud texel. Any sky pixel preserves the entire march.

The largest offset from the centre is 1.5 pixels per axis. The length
of an unnormalized perspective ray changes by at most 2.13 pixel
pitches. The same bound holds for the normalized direction because
the forward component before normalization is one. Shore inpainting
can advance the sample another two pixels per axis. It accepts a
nearer candidate only when the water crossing is no farther than the
midpoint of the two hit distances. Thus the original depth still
bounds the filled hit. Bound the total direction change by five pixel
pitches. If the reflected eye and that upper bound on the endpoint
altitude both lie below cloud base, every consumer already returns
before reading the cloud. Leave all other rays unchanged.

Two reversed runs as above, against `2652542`. Reflected terrain
rasterization now counts toward depth time. The reflected lighting
pass retains the selected mesh spacing.

| View | Clouds, ms | Total GPU, ms |
|---|---:|---:|
| Chase | 2.81 → .54 | 12.02 → 10.03 |
| Zoom, 9° | 3.11 → .45 | 8.88 → 6.49 |
| Low pass | 5.32 → 3.73 | 10.55 → 8.80 |
| Open sea, clear | skipped | 5.07 → 5.28 |

The two clear runs varied by .32 ms before the change. The second
pair measured 5.23 and 5.24 ms. All 28 decoded game frames matched
byte for byte. Six 18-frame water crops also matched, including a
1.5° view and a banked lake pass. The resident test compares culling
enabled and disabled through five sizes. It also checks the forest
depth grid after view replacement. Vulkan validation passed a
forced tie between water planes before and after an active mirror.

```sh
make -j2 -f Makefile -f research/resident/lab.mk build/resident-resize
tools/validate build/resident-resize
tools/validate build/resident-resize 0 assets/olden.efh
```

## Detail near the frame edge

The wave filter used the central angular pitch even at the edge of a
wide view. For perspective rays, pixel solid angle scales with the
cube of the cosine to the optical axis. The square root gives the
scale of an equal-area footprint. In `d5e162d` waves use the same
scale as the wind and visibility filters before projection onto the
water. At the left edge of the low pass the old footprint was about
1.58 times too wide. For how resolved normals and unresolved slope
statistics share a footprint, see [Bruneton et al.](https://doi.org/10.1111/j.1467-8659.2009.01618.x)
and [LEADR mapping](https://doi.org/10.1145/2508363.2508422).

[Contrast](contrast.py) takes an image path and the top left corner
of a 256 × 96 native crop. Normalize linear Y by its local mean,
subtract one and apply a periodic Hann window. Integrate the 2D
power spectrum above 1/64 cycles/pixel for contrast, 1/8 for fine
detail and absolute horizontal frequency 1/16 for variation along
the shore. Values are RMS percentages. The bands overlap.

| View from the originals above | x, y | Contrast | Fine | Along shore |
|---|---|---:|---:|---:|
| Ship | 0, 656 | 29.85 | 27.30 | 22.25 |
| Calm October water | 1700, 1580 | 21.05 | 16.13 | 12.47 |
| Ferry | 1750, 1300 | 66.08 | 56.70 | 33.27 |
| Norddalsfjorden | 18, 615 | 21.80 | 15.46 | 9.63 |
| Low pass, far | 32, 439 | 18.76 → 20.47 | 16.53 → 18.19 | 3.57 → 5.38 |
| Low pass, nearer | 32, 536 | 23.72 → 28.59 | 20.87 → 25.38 | 9.67 → 13.93 |
| Low pass, foreground | 176, 622 | 44.12 → 48.03 | 38.73 → 42.44 | 20.22 → 25.14 |

At fixed time and pose, the far crop's fine contrast increased from
3.58 to 13.00, 18.19 and 23.16% for 1.2, 2.4, 4.8 and 9.2 m/s.
At zero wind the old and new values both measured 2.47%. Horizontal
detail in distant water remains low. View angle, camera height, wave
direction and photographic sharpening vary across references. Two
and three samples along the elongated footprint each added under
half a percentage point of distant horizontal detail while costing
.42 and .49 ms extra in the 9° land pass. The area correction adds
no fetches.

The increased detail also increased adjacent p99 on the moving low
pass to 7.21 at the distant bank and 16.86 nearer the eye. At 9° the
lower crop changed from 16.62 to 16.64. Peak zoom steps stayed at
2.7 codes. Glint p99 stayed at 247.21 with the sun at 15° over open
sea. The final 28-frame export retained .146 relative row RMS and
18.21 adjacent p99 under the cloud. The 72-frame Radeon 780M runs
measured 10.56 ms total GPU median in chase, 6.69 at 9° and 8.78
on the low pass.
