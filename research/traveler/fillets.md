# Exposed banks and turning traffic

## What differed on the approach

Use the [same crossing, labels and native video](surfacing.md) with
the camera, survey and sun fixed at `bd1b63f`. At frame 240, just before
the threshold, the pilot sees a bright centre and dull margins on the
connector. The old surface was evenly bright. At frame 330 the paved
inside of the turn was still as bright as the straight. In the first
six seconds the steep outlet beside the western bend was too light and
the pale drainage channel east of it was too dark.

To separate area from error, write material and distance along the
original ray before glazing, once every 15 frames. Sample the centres of
4 × 4 pixel cells from y = 240 to 999 and retain the [land
label](gaps.md). The 1.195 million cells put 43% of land RGB squared
error on maintained turf, 26% on trees and 13% on compact surfaces.
At 150–300 m, the compact surfaces alone account for 5.5%. Among cells
where the eight neighbours share their material, depth varies by less
than 30% and the land label persists to the next frame, compact surfaces
had mean absolute frame changes of 1.7 versus 4.1 on film.

## Independent constraints

* The [four-band survey](canopy.md) resolves the shoulders and changes
  of substrate. Inspect the 2024 tile in runway coordinates from
  (−180, −221) to (180, 320) with [sward.py](sward.py). The surface
  under the eastern channel has pale, irregular margins. Use the
  [2018 laser tiles](returns.py) 905150 and 905165 as an independent
  check. For first-tile returns at 60 < x < 88 and −189 < y < −143 m,
  median intensity was 29,009, near the 30,575 in the neighbouring
  field (−50 < x < −22 and −70 < y < −11). The connector at
  2 < y < 14 m over the same x interval had median 11,270.
  Intensity depends on range, material and wavelength. Neither survey
  identifies the exact condition at the time of the recording.
* On the [local terrain](aggregate.py) at (−55, −135), the uphill
  change in 5 m is 1.38 m. Between (−45, 42) and (−45, 47) it is
  0.036 m. Reduce the probability of continuous binder as the
  horizontal length of the unit normal increases from 0.065 to 0.19.
  Blend from darker coarse rock to warm loose fines using survey
  brightness. The albedos are estimates informed by the
  [spread in aggregate reflectance](https://doi.org/10.3390/su132011448)
  and [the influence of aggregate type](https://doi.org/10.1177/14771535261426481).
  Local mineral composition and transport of sediment are uncertain.
* The [surface texture affects specular response](https://doi.org/10.1016/j.eng.2025.06.014).
  Use the existing signed distance to the edge to distinguish the
  roughly 1–4 m abraded margin from the polished interior. The transition
  follows both strips. At a junction the paved width includes a fillet,
  which wheels cross only in part. Trace a circular path back to a
  straight taxiway in either direction with the [existing turning
  radius](aggregate.md). For radius R and offset x from the runway axis,
  sample the survey at x = ±R and longitudinal offsets
  ±(R − √(x(2R − x))) using |x| in the square root. A turn leading to
  grass is unlikely to sustain a polished surface. Fade out at the
  tangent and beyond each end. No passing aircraft is tracked.

The fitted GGX roughness is 0.473. Using
`asphalt.sky_reflectance(np.linspace(0, 1, 65), 128, .473)`,
the largest hemispherical reflection fraction was 0.136125, stable
within 0.000001 at order 192. For each of 513 survey brightness values
from 0 to 0.77, combine the diffuse albedo with this upper estimate
times the RGB specular scale divided by π times the normal beam.
The result is affine in the signed chip signal, so testing both
endpoints −1 and +1 covers all intermediate amounts. On flat compact
ground with a fully polished interior the largest channel reached
0.84. This checks the direct-light term in isolation.

## Native checks

Compare `bd1b63f` and `f225630` at 1920 × 1080 with the [same
export commands](aggregate.md). For the three subsets below, require
mineral coverage above half, rejecting mapped roads, water, runway and
opaque or partially covered foreground. Reproject the measured depth
from the cell centre using the tracked axes. Values are absolute errors
in delivered RGB and successive changes in BT.709 luma. Detail is the
square root of mean within-cell luma variance, in codes.

| Region | RGB | Change | Detail before / after / pilot |
| --- | ---: | ---: | ---: |
| Connector and parallel taxiway, x < −15 and 0 ≤ y ≤ 500 | 12.12 → 9.43 | 5.02 → 5.11 | 3.07 / 4.43 / 4.87 |
| Western crossing, x < −15 and −205 < y < −90 | 16.09 → 11.25 | 6.69 → 6.25 | 2.92 / 3.12 / 4.29 |
| Drainage, 50 < x < 113 and −210 ≤ y < 60 | 15.87 → 10.83 | 5.21 → 5.19 | 2.23 / 2.51 / 2.39 |
| All land, 930 frames | 8.197 → 8.007 | 3.832 → 3.842 | 1.89 / 2.01 / 2.81 |
| Entire image, 930 frames | 6.949 → 6.913 | 3.507 → 3.508 | 5.24 / 5.25 / 5.51 |

Label changes into land improved from 6.38 to 6.34 in temporal error,
while stable land increased from 3.67 to 3.68. The 496 frames at
offsets 5–12 in each 15-frame group, excluded from the material
trials, gave land RGB 8.18 → 7.99. The usual [390-frame
split](veil.md) gave 7.04 → 6.88 and temporal 3.372 → 3.370.
All comparisons use one arrival. Sparse intervals and nearby cells are
correlated.

On the Radeon 780M use the existing [interactive
exercise](surfacing.md#native-comparison). Also check
`build/traveler-probe view.png 13 3 1920 0 1` with
`63 -209 18 0 -21 44`, `-29 -48 17 -18 -19 44` and
`-32 97 210 180 -83 60`. Twelve exterior views and the seven-second
handover with head turns passed Vulkan validation. Close views still
miss individual tracks and some ground markings. In an ABBA comparison
with ten timed draws per version at each of fourteen tracked and eight
off-axis poses, mean airport GPU time went from 1.451 to 1.465 ms.
Resolve turning pressure before vegetation so the strip frame expires.
This restored eight waves per SIMD and 128 vector registers after a
first trial with six waves. Full-film GPU median including readback
went from 12.039 to 12.104 ms. There are no additional resources.
