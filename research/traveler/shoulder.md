# Solar scatter on the side window

The [left glance](https://youtu.be/SvJ_o_QdmI0?t=133) exposes the
[lower aperture](post.md). The strip beside the post stays bright as
the field moves behind it. The recorded grass is bluer than the engine
grass. A few degrees above it the recorded sky is less blue. In the
same opening the mean Y′ difference between rays 1.2–3.8° above and
below horizontal is 35.4 codes in the recording and 48.9 in the control.
The [new material](../../shaders/traveler_screen.glsl) gives 33.5.

## Physical interpretation

[Great Lakes Aero](https://www.glapinc.com/grumman/AA5/AA5A.htm)
lists 0.125-inch canopy windows in clear, green and gray variants.
The exact replacement history and colour are unknown. Uniform absorption
cannot simultaneously brighten the field and dim the sky.
[Glazing haze measurements](https://link.springer.com/article/10.1007/s40940-024-00281-0)
relate clarity to the angular extent of a source seen through a sheet.
[Abraded PMMA measurements](https://www.mdpi.com/2673-9941/5/2/17)
separate collimated transmission from the total and show an extended
angular distribution. The abrasion in that experiment was deliberate.
Those scattering levels would be inappropriate as aircraft data.

* The existing [acrylic](acrylic.md) resolves a narrow clearing, a
  directional solar halo and small deposits. Sample the scene-linear
  colour before and after the side pane on 15 poses. For the incident
  field, return the incoming radiance from `portLight` in a separate
  instrumented build. Both passes include the small [wear marks](screen.md).
  Read every eighth pixel from the native HDR surface before exposure.
  Use the local derivative of the [delivery curve](../../shaders/optics_response.glsl)
  at the measured gain to estimate the residual in linear units. Local
  compression, readout and filtering limit the accuracy of this estimate.
* For the split between direct light and a broader source, use
  `d = 1 − dot(ray, sun)`. A two-component fit balances the original
  narrow core against wide scatter. The broad share tends to zero at
  the centre of the existing core and reaches half its maximum at
  d = 0.030, about 14°. Taper it with the projected source and the worn
  area of the shoulder. The cooler component gathers diffuse sky and
  the warmer one favours rays closer to the source. Keep a convex
  mixture with the incoming field before applying the existing
  two-interface transmission. The coefficient 0.48 bounds the share
  of that field exchanged under backlighting. This effective
  radiometric fit leaves the laboratory haze percentage unknown.
* A diffuse source alone left a bright streak in the residual near
  the physical return. [Fit](shoulder.py) a straight section to the
  [lower rail](rebate.md) from 65 to 250 mm below the shoulder.
  In the plane coordinates the lateral slope is 0.3055 with 1.80 mm
  standard deviation. Depth is 39.24 ± 7.63 mm. Intersect the actual
  eye ray at that depth and use the lateral distance to the strip.
  A 48 mm half-width models the broader light collected by this region.
  Using only angle gave about 9.8 codes of ground error on 17 other
  poses in the linearized estimate. Including the projected return
  lowered that to 6.5. The fit used robust residuals and a second
  provisional [sky model](../../shaders/airfield_light.glsl) to check
  sensitivity. The source colours and taper were rounded and checked
  again on native renders. No camera, trajectory or lens changes enter
  either the unaided or recorded view.

## Verification

Use the [film export and segment convention](bond.md). Generate the
labels once on the same geometry for both sides. Classify the rays at
4 × 4 cell centres and retain all sixteen native pixels in the error.
For each temporal comparison require a clear port pixel in both frames
and assign its angle from the second. Exclude the publisher graphics.

```sh
make -f Makefile -f research/traveler/gaps.mk build/survey-gaps
build/survey-gaps "$D/classes.bin"
python3 -m research.traveler.shoulder "$SOURCE" "$BEFORE" "$AFTER" --classes "$D/classes.bin"
```

Compare 2f3b003 and fad8589. Inspect rows 500–827 and columns 0–397 at
frames 465, 469 and 872. The 295 further checks exclude the 15 fit
poses and all 17 other probes, taking seconds 1, 4, …, 28 and odd
frames 459–477 in the deep left glance. Earlier camera
and shape work used this flight, as did initial error analysis.

| Clear port samples | RGB MAE | Temporal Y′ MAE |
|---|---:|---:|
| 61,796,080 pixels across 930 frames | 7.893 → 6.446 | 1.754 → 1.691 |
| Below horizontal | 17.255 → 6.774 | 3.737 → 2.802 |
| Above horizontal | 7.395 → 6.428 | 1.655 → 1.636 |
| Within 12° of sun | 6.582 → 6.491 | 1.820 → 1.817 |
| 22° or farther from sun | 16.547 → 8.088 | 3.721 → 2.839 |
| Frames 458–478 | 13.050 → 7.382 | 3.892 → 3.391 |
| Outside 440–489 | 7.251 → 6.328 | 1.465 → 1.452 |
| 295 further checks | 7.862 → 6.306 | 1.596 → 1.587 |

On the further checks, the 1.2–3.8° upper band lost some temporal
accuracy, 0.669 → 0.768. The ground remains about 2 green and 4 blue
codes below the pilot across the sequence. Over all pixels, RGB error
fell 7.505 → 7.450 and temporal Y′ 3.662 → 3.658. RGB improved on
804 frames. The largest gain was 1.676 at 467 and largest loss 0.045
at 529. For source seconds 131 and 142 the same port mask gave
6.678 and 6.675 on single captures from 56196c0 and 118a3ce. The
paired films gave 6.380 and 5.814 over those two frames.

On a shared Radeon 780M, switch the airport compute pipeline in the
same process after twelve warm-up poses, recording four frames at each
of 82 poses in alternating ABBA and BAAB order. The median paired
difference at 1920 × 1080 was under 0.002 ms unaided and recorded
both for frames 430–511 and for every eleventh frame starting at 58.
Holding a leftward view with −319 horizontal and 118 vertical counts
at 0.0022 rad per count gave +0.025 ms in both modes. Five further
settled views per mode covered the lower post, sill and wing. The
shader adds no texture fetches.
