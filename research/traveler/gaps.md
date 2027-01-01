# Where the Kerrville comparison loses detail

Compare the [glasses recording](https://youtu.be/SvJ_o_QdmI0?t=118) from
118 s with the export from `eec10e5`. Across all 930 native 1920×1080
frames, [compare.py](compare.py) gives RGB MAE **9.385**, PSNR 24.02 dB,
45.82% of pixels within eight codes on all three channels and temporal
Y′ MAE **4.008**. The independent totals below agree on 1,848,679,680
visible pixels. Signed error is game minus glasses. Both films are
8-bit BT.709 matrix H.264 with 4:2:0 sampling. We compare decoded codes.
The transfer tags differ, and these measurements cannot identify physical
radiance from the recordings.

## Priorities

Each row sums the error on its own pixels divided by the **whole film's**
sample count. RGB MAE and MSE here give upper limits on the points that
perfect matching in that region alone could recover. The last two columns
are more limited tests, in percentage points of total squared error.
The fixed offset test uses RGB and the shift test uses Y′. They overlap.

| Region | Area % | RGB MAE | RGB MSE | Temporal MAE share % | Fixed % | Shift % |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Window surround, liner and padding | 30.28 | 2.94 | 70.0 | 27.88 | 1.19 | 2.99 |
| Land and runway | 26.13 | 2.24 | 40.1 | 25.64 | 0.14 | 0.80 |
| Sky, horizon band and port pane | 28.50 | 1.71 | 22.0 | 10.22 | 0.19 | 0.57 |
| Cowling, felt and panel | 7.58 | 1.30 | 73.6 | 20.46 | 1.86 | 4.45 |
| Overhead latch | 1.66 | 0.42 | 21.0 | 2.82 | 0.80 | 0.27 |
| Compass | 2.72 | 0.41 | 16.4 | 6.13 | 0.18 | 0.89 |
| Propeller and sweep | 2.62 | 0.20 | 2.9 | 4.06 | 0.01 | 0.09 |
| Receiver and lead | 0.50 | 0.16 | 11.9 | 2.77 | 0.17 | 0.68 |

* **Start with the panel shelf and seams.** In unscaled crops near 15–16 s
  the recording shows an uneven dark felt edge over a wide bright shelf.
  The game has a thin bright line. The narrow lip alone accounts for 4.29%
  of all RGB squared error on 0.13% of pixels. The felt averages 10.4
  luma codes dark and the panel 17.2 dark. The cowl joint is bright by
  8.2, with more fine contrast in the game. Check profile, overlap, bevel
  and self-shadow through head movement before changing reflectance.
* **Measure the surround and overhead hardware.** On pure tiles of the
  liner the spatial correlation of mean brightness is 0.54. At the latch
  the recording and game have nearly equal contrast across tile means
  (21.30 and 21.03), yet correlation is only 0.33. Through 26–28 s the
  metal seat in the recording is narrower and tilted relative to the
  simulated dark support. Check the seat, hinge and illumination together.
  The compass has correlation 0.99 in its interior, but its perimeter
  alone accounts for 3.51% of the total RGB squared error.
* **Separate terrain contrast from veiling light.** In 451,635 pure land
  tiles outside the strip, RMS contrast from 4 to 24 pixels is 7.03 in
  the glasses and 4.86 in the game. Across tile means it is 20.35 and
  19.15. Trees, structures and roads contribute alongside grass. Adding
  world ray direction to the brightness test accounts for 2.52% of
  **all** Y′ squared error. The partial slopes are −15.15 and −49.42
  codes per unit of lateral and vertical ray component. The game tends
  bright towards the left and lower ground. Look at surface orientation,
  vegetation shadows and light through the pane. Land cover, viewpoint
  and distance covary here. The same test on the strip gains 0.007%.
* **Keep checking the moving blade.** Its pixels are a small part of
  spatial error. Including either endpoint of a frame difference raises
  the covered share of temporal error from 4.06% to 7.48%. Propeller
  shadows on the deck belong to their receiving surfaces. Across all
  labels 18.67% of temporal error occurs where the label changes.

The two older builds provide an additional check. Compare their single
captures to the corresponding decoded reference frames with publisher
graphics excluded. At 13 s the RGB MAEs for `56196c0`, `118a3ce` and
`eec10e5` are 9.311, 9.314 and 8.569. At 24 s they are 10.417, 10.418
and 9.445. These isolated stills lack the export's temporal history
and combine changes across multiple parts of the scene.

## What the tests distinguish

[ColorVideoVDP](https://arxiv.org/abs/2401.11485) separates colour,
time and frequency contributions. [CGVQM+D](https://arxiv.org/abs/2506.11546)
examines perceptual errors in rendered video. Here we retain code values
and localise differences to actual scene geometry. The figures give
engineering priorities without a viewing-distance or visibility model.

For each material, expand the squared RGB residual into nested means.
A constant material mean accounts for 4.94%, changes in that mean across
frames 8.04%, remaining variation of 24×24 means 45.44%, differences
of 4×4 from 24×24 means 30.14% and finer variation 11.44%. Mixed tiles
keep separate means per label. These are box averages with overlapping
frequency responses. Subtracting the neutral RGB component leaves just
6.71% of squared error in colour differences.

* Fit one RGB offset per label on alternate one-second intervals and
  score the other intervals, then swap. The measured gain is 4.54%.
  Compare local texture contrast with the correlation of tile means
  separately, motivated by [DISTS](https://arxiv.org/abs/2004.07728).
* [Small shifts](https://arxiv.org/abs/2207.13686) matter at high
  contrast. Within each 24×24 tile, predict the mean-centred residual
  of 4×4 cells from the two gradients of the pair average. Train on
  alternate cells and score the complement, then swap. Restrict the
  linearisation to four pixels. It explains 10.74% of Y′ squared error.
  Gradients share neighbours and both images contribute. The result
  includes edge shape, shadows, filtering and alignment. No registration
  or adjustment enters the pixel scores.
* [Photometric calibration](https://cvg.cit.tum.de/_media/spezial/bib/bergmann17calibration.pdf)
  separates exposure, response and vignetting. Test the residual in
  2,406,275 single-label tiles. Centre each variable per label and frame,
  then test game brightness, world ray x and z, and squared image radius
  in that order. On alternate seconds, the common radial term gains
  0.030% of total Y′ squared error. Centre each label's mean over the
  sequence and compare the exterior to the surround. Their residual
  mean levels have correlation −0.34. First differences correlate 0.42
  but vary by only 0.28 and 0.33 codes RMS. A shared exposure or radial
  change has little support across the two regions.

## Repeat on a new build

Run from the root with a local source and a 31-second 30 Hz F4 export.
The analysis requires FFmpeg, OpenCV, NumPy and SciPy. It adds no runtime
passes. Mask and statistics take about 179 MiB together. The streaming
measurement took 61 s on a pair of CPU cores and reporting took 3 s.

```sh
d=.cache/comparison
mkdir -p "$d"
make -f Makefile -f research/traveler/gaps.mk build/survey-gaps
build/survey-gaps "$d/classes.bin"
python3 research/traveler/gaps.py "$SOURCE" "$GAME" "$d/classes.bin" "$d/trial.npz"
python3 research/traveler/gap_report.py "$d/trial.npz"
```

For A/B tests keep the same reference, track and label file on both
runs. [gaps.cpp](gaps.cpp) depth-tests the cabin mesh at the centre of
each 4×4 cell. An approximately eight-pixel perimeter straddles the
projected airframe. Exterior labels use the scanned propeller and
shutter, the port joint, a band around the geometric horizon and
iterated survey heights on the strip. This is a geometric assignment.
Thin edges, mixed pixels and displaced features can move error between
neighbouring labels. The family totals are more reliable in such cases.

[gaps.py](gaps.py) uses the same support and decoding as the benchmark.
The local archive contains frame-by-label sums in units of 4×4 cells.
Divide `mae`, `mse` and signed `bias` by `area`, and `temporal` by
`pairs` for local rates. The `labels` array names the columns. Each
24×24 tile stores the dominant label, its cell count, reference and game
luma means, BGR differences and the two variances of the luma cell means.
[gap_report.py](gap_report.py) accepts `--track` for a separate camera
file. Keep the recordings, summaries and diagnostic crops local.

## Matching the aperture to the recorded scan

The track stores radians per frame width and height. Convert to radians
per focal length by multiplying by 1575/1920 and 1575/1080 before the
curved scan. The original offline labels used the raw values for slopes.
This displaced both arms, especially the tips. The measurements above
and earlier [blade tests](rotor.md) used frozen historical labels.

Repeat the commands above on `cdcce04` with just this correction in
`gaps.cpp`. The two masks identify 3,118,282 and 3,118,695 blade or
sweep cells across 930 frames, of which 1,954,073 coincide. Every
label outside their union agrees. At frame 390, the independent
[centreline probe](blade_meter.py) now admits 38 stations on each arm,
up from 24 on the left and 10 on the right. Across the complete
sequence the probe sample count rises from 36,010 to 53,115.

On the same F4 export, the corrected regions contain 2.63% of visible
pixels, 2.02% of squared RGB error and 5.18% of temporal absolute
error. Including a blade at either end of the difference covers
9.65% of temporal error. The whole export retains RGB MAE 6.990 and
temporal Y′ MAE 3.532. Use a single corrected mask across a new pair.

The [two-arm test](rotor.md) freezes those labels from `880c077`.
After changing both taper and sensor projection, regenerating with
`survey-gaps` identifies 3,095,058 cells. The old and new sets share
3,080,817, agree outside their union and admit the same 53,115 strip
centres. Keep the specific label file with each experiment.
