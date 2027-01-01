# Colour separation in windscreen glare

The [moving highlight](groove.md) sits inside a much broader patch.
Across the [pilot approach](https://youtu.be/SvJ_o_QdmI0?t=118) this
same part of the window first covers the ground and later the sky.
The former was too blue and the latter too red. Over 4 mm stations
in the existing worn area the initial RGB biases were −2.72, +0.28,
+6.08 over terrain and +4.85, +0.14, −3.85 over sky. Uniformly
turning down the [forward veil](veil.md) also dimmed the left runway,
already under by 3.98 green codes on this part of the sheet.

## Evidence and optical model

[Toet and Alferdinck](https://publications.tno.nl/publication/105310/3J08H8/toet-2013-effects.pdf#page=8)
measured how windscreen soiling alters scatter as the light source
moves. [Werner et al.](https://arxiv.org/abs/1705.06086) model colour
from microscopic scratches. The [grating equation](https://www.edmundoptics.eu/ViewDocument/MKS%20Diffraction%20Grating%20Handbook%20%288th%20edition%29.pdf#page=23)
predicts a change in transverse direction cosine proportional to
wavelength. Here this motivates an approximate spectral basis for
redistributing some of the broad halo. No measurement establishes
periodic scratches on the real aircraft. Sky colour, dirt, cockpit
reflections, automatic colour processing and varying exposure can
all contribute to recorded colour.

For each incident and outgoing pair, project the difference onto
the curved sheet's two [local gradients](rig.md). Rotate into the
direction of the broad wear. The coloured first orders are a pair
of Gaussians centred at ±0.390, ±0.316 and ±0.257 across this axis
with a fractional half-width of 30%. These values correspond to
effective wavelengths of 663, 537 and 437 nm at a common scale of
1.7 micrometres. A wide spread of 0.62 along the wear describes the
ensemble of orientations. The angle of 13.3° for this broad patch
differs from the direction of the much smaller [coherent highlight](groove.md).
Each distribution integrates to one on the unbounded tangent plane.

Retain the existing residue density, Fresnel transmission and angular
attenuation of the direct scene. Replace up to 30%, 11% and 15.7%
of the smooth halo by the respective redistributed lobes. Keep the
diffuse return and the direct solar core. Taper redistribution near
grazing illumination and at the patch boundary. The widths, strengths
and angle are estimates from six [appearance windows](compare.py).
Trial exports measured the local sensitivity of recorded RGB to changes
in linear radiance. Robust least squares on these sensitivities gave
a useful range. Several candidates were compared across the sequence,
so the held groups measure transfer within this flight. They do not
provide an independent estimate for another aircraft or camera.

The projected integral on the real hemisphere also depends on the
incident angle, surface shape and chart stretch. Use constant factors
0.92, 0.88, 0.86 to approximate the ratio to the original projected
halo integral. With 96 × 48 directions, 36 locations and 11 flight
poses the change to this term is −0.52%, −0.18%, −0.21% at the median.
The greatest absolute change is 4.75% in red. A sweep of 40 additional
sun directions reaches 6.89% at worst. These checks cover the smooth
halo alone, before the second residue layer. Full spectral scattering
and exact conservation are outside this approximation.

## Native checks

Generate [labels](gaps.md) once at `2f69b14`, use the normal
[31 s export](README.md) at 1920 × 1080 and 30 Hz, and keep the
same poses, labels and publisher exclusions for both runs.

```sh
python3 -m research.traveler.sheen "$SOURCE" classes.bin before.mp4 after.mp4 --energy 48
python3 -m research.traveler.groove "$SOURCE" classes.bin before.mp4 after.mp4
python3 research/traveler/compare.py "$SOURCE" after.mp4
```

[The survey](sheen.py) gives equal weight to surface stations.
Require an unmixed 12 × 12 region of geometry and take the nearest
native sample. Track luma changes between consecutive frames with
the same background class. No alignment is applied between images.

| Shoulder region | Samples | RGB MAE, 2f69b14 → 004439a | Delta Y′ MAE |
| --- | ---: | ---: | ---: |
| Fit | 469,543 | 6.041 → 5.721 | 1.566 → 1.566 |
| Held | 1,019,058 | 5.661 → 5.260 | 1.403 → 1.404 |
| Extra | 938,260 | 6.071 → 5.975 | 1.669 → 1.672 |
| Sky | 1,248,400 | 5.068 → 4.706 | 0.758 → 0.767 |
| Skyline band | 587,716 | 5.818 → 5.848 | 1.939 → 1.935 |
| Terrain | 536,787 | 7.856 → 7.457 | 2.779 → 2.771 |
| Runway | 53,958 | 6.263 → 6.248 | 3.086 → 3.074 |
| All | 2,426,861 | 5.893 → 5.626 | 1.538 → 1.539 |

The warmer early terrain is visible in the first 180 frames. RGB
MAE drops 7.705 → 7.573 there, and 8.137 → 7.636 at 8–11 s. Skyline
RGB regresses slightly and the blue sky still has a 3.88-code
shortfall. On 322 clear glint crops the peak error is 2.84 codes,
up from 2.40 with the isolated groove change and down from 13.43
originally. For the entire film RGB MAE drops 6.948 → 6.901, PSNR
rises 26.90 → 26.94 dB and temporal luma MAE drops 3.507 → 3.505.

Four 1280 × 720 free-look checks changed aircraft heading by −48°,
−13°, +16° and +81°, with pitch, roll, zoom and 64–73 mm lateral
eye displacement. Both unaided and recording passes cleared Vulkan
validation. The maximum absolute RGB change in these stills was 18
codes. The 1080p airport pass in alternating A/B/B/A runs with
`build/traveler-timing 1920 690 72 1` on a Radeon 780M took
1.187, 1.201, 1.186 and 1.262 ms. Variation in device speed exceeds
the measured difference. The new response uses the existing pane
intersection with no added samples or render pass.
