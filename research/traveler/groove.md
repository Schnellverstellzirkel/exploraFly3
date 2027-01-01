# A travelling glint on the AA-5 windscreen

At [142 s in the pilot movie](https://youtu.be/SvJ_o_QdmI0?t=142)
a short bright mark moves across the blue opening below the port arch.
On the [curved sheet](rig.md) it shifts by over 20 mm. Nearby small
deposits move much less. A single fixed [ribbon of residue](veil.md)
had given a pale stationary streak in place of this glint.

## Test the cause by motion

[groove.py](groove.py) projects a 0.5 mm lattice on the fitted pane,
rejects the blade, frame, graphics and horizon, and measures the
maximum local contrast in a 46 × 24 mm search area. This search is
independent of the scatter direction. Keep peaks above six 8-bit
luma codes. Compare two explanations on the same 339 detections.

* A fixed point in the cabin, at a free inverse depth including zero,
  fits the 53 training detections best at infinity. It misses the 178
  held peaks by 23.38 pixels at the median. Letting it see all 339
  gives a 1.45 m depth and a 17.68 px median miss overall. The fitted
  acrylic here lies about 0.58 m forward of the nominal eye.
* A smooth groove preserves the light's direction component along
  its axis, as in the [microcylinder model](https://datarepo.eng.ucsd.edu/~henrik/papers/practical_microcylinder_appearance_model_for_cloth_rendering.pdf#page=5).
  At each detected peak project the change from eye ray to sun ray onto
  the two local chart gradients. Estimate the groove axis perpendicular
  to this change, taking the median angle over the fit set. At 33.793°
  the RMS change along this axis is 0.93 mrad on fit detections and
  1.78 mrad on held detections, smaller than the 4.65 mrad solar radius.

This supports anisotropic scatter. The actual damage, local normals
and division between reflection and transmission remain unknown.
The candidate region was identified from the full movie. The six
[appearance windows](compare.py) select parameters. The
[held and extra groups](veil.py) test transfer within the same flight
and share the camera calibration.

## Material

[Werner et al.](https://arxiv.org/abs/1705.06086) show how unresolved
scratches produce directional scattering, and
[Kneiphof and Klein](https://cg.cs.uni-bonn.de/publications/kneiphof-2025-real)
address spatial filtering under extended illumination. Here the source
is the finite sun and the sheet is already parameterized. Evaluate an
ensemble of parallel grooves inside one worn patch. For rays missing
the patch only the broad material remains. As the eye and aircraft
move, a different part of the patch satisfies the angle constraint.

Use two normalized Gaussian lobes in tangential direction cosines,
one for each flank, centred at ±0.246 across and zero along the grooves.
The narrow half-width of 3.4 mrad includes the solar disc's projected
standard deviation of 2.33 mrad and about 1.7 mrad of unresolved slope
spread in quadrature. Widen it again for the projected footprint. The
local rate is roughly 2 mrad per mm, so an effective 1.4 times squared
footprint in metres accounts for pixel and reconstruction filtering.
Convolve the 23 × 5 mm half-widths of the affected area and normalize
both the spatial and angular responses. Remove the same colour-dependent
fraction from direct transmission. The coverage and spectrum are
estimates from this aircraft. The mirrored lobe extrapolates beyond
observed angles. No camera-specific layer or new texture is needed.

## Reproduce

Use the [normal 31-second export](README.md) at 1920 × 1080 and 30 Hz.
Generate [geometry labels](gaps.md) once at `2f69b14` and use those
same labels for both exports. All measurements use unregistered pixels.

```sh
python3 -m research.traveler.groove "$SOURCE" classes.bin before.mp4 after.mp4 --chips chips.png
python3 research/traveler/compare.py "$SOURCE" after.mp4
make -f Makefile -f research/traveler/lab.mk build/traveler-timing
build/traveler-timing 1920 690 72 1
```

Compare `2f69b14` to `2559f52`. Centre native chips on the predicted
event, using the same view coordinates for the pilot and both renders.
Require relative unfiltered power above one quarter and an unobstructed
sky background. RGB is mean absolute error over the inner 24 × 24.
Find the difference-of-Gaussians peak within 36 × 32 around the centre.
Report the median position miss, peak contrast MAE and MAE of the
peak change between consecutive accepted frames in 8-bit luma codes.

| Group | Clear frames | RGB | Position (px) | Peak | Peak change |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fit | 51 | 11.28 → 7.33 | 16.00 → 3.61 | 11.35 → 2.52 | 1.098 → 0.856 |
| Held | 171 | 8.30 → 7.31 | 12.81 → 3.61 | 11.59 → 2.86 | 0.678 → 0.744 |
| Extra | 100 | 14.73 → 9.00 | 15.54 → 3.00 | 17.62 → 1.55 | 0.672 → 0.614 |
| All | 322 | 10.77 → 7.84 | 13.75 → 3.61 | 13.43 → 2.40 | 0.745 → 0.720 |

The held peak-change score got slightly worse. The recorded glint
often brightens more gradually. At native single-shot 24 s the same
central RGB error was 16.5 in both `56196c0` and `118a3ce`, 10.9 in
`2f69b14` and 6.9 with the new grooves. Validation passed in both
unaided and F4 still captures. On the whole 930-frame film the small
mark leaves RGB 6.948 and temporal luma 3.507 unchanged to three
decimals. Two alternating pairs on the Radeon 780M gave airport pass
means of 1.157 and 1.147 ms respectively, within run-to-run variation.
