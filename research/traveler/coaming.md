# Checking the forward mat with the moving shadow

The [downward glance at 76.3 s](https://youtu.be/SvJ_o_QdmI0?t=76) shows
a tiny bright head on the windshield rubber beyond the tapered slide.
[At 133.27 s](https://youtu.be/SvJ_o_QdmI0?t=133) follow the propeller
shadow from the cowling across that gap onto the mat. Compare a native
880 × 102 crop from (840,873) with the game from 15.27 s. For the bright
strip under the binding try 890 × 127 from (890,922) at 134.73 s and
16.73 s. The [sill revision](foot.md#separating-the-sill-from-the-bright-forward-roll)
put the curl farther forward, leaving up to 88 mm of exposed rubber.
The shadow crosses the old cloth at the wrong phase.

## Separating surface position from lighting

Geometry and gloss trade off in a narrow range of views, a problem in
[relightable reconstruction](https://openaccess.thecvf.com/content/WACV2026/papers/Kouros_Spec-Gloss_Surfels_and_Normal-Diffuse_Priors_for_Relightable_Glossy_Objects_WACV_2026_paper.pdf#page=3).
Here a known moving occluder gives a second cue. Keep the [eye](eye_joint.md),
[seat motion](seat.md), [blade and light](sunlight.md) fixed. The
[station drawing](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=50)
places FS 50 about 1.077 m behind the propeller. A free parallax fit to
the bright fittings can move them 150–200 mm forward through that limit.
Fitting the curl within the available space reduces held mean absolute
crossing error only from .884 to .877 px. Leave the curl in place.

* Freeze 2,376 bearings on the original mat and follow each point with
  rolling readout. Retain the interior of the original felt labels after
  eroding one 4 × 4 pixel cell. Subtract the current Y′ from the mean
  of both neighbours within each second. Hold out the middle second of
  every three. This gives 630 fit and 300 control frames.
* Scan forward offsets from −120 to +150 mm in 5 mm steps along each
  bearing. Score the cosine similarity of the drops clipped to 0–66
  against the projected blade coverage with a nominal 310 μs exposure.
  Require five drops above 15, score above .50 and an interior maximum.
  Compare to interpolated inverse depth over the central mat, from 25%
  to 65% across and one third to 2.8 of the six rows behind the cut.
* Estimate depths separately on each split. Mean absolute disagreement
  drops from 51.2 to 28.1 mm on 375 fit rays and 59.2 to 31.0 mm on 137
  control rays. At 27,936 control samples the rendered pulse correlation
  rises from .710 to .792 and pulse MAE falls from 3.46 to 3.15. On
  745 pilot drops above 20 the model gives 22.6 → 29.8 against 42.8.
  Sun direction, readout and shaft phase all affect this depth estimate.
  The controls informed trial selection and share one recorded flight.

## Physical changes

The front two rows now follow 92% of the local windshield return. Fade
smoothly to the original loft before the brow and under the receiver.
Re-seat the slide about 53 mm forward with both sides bedded in the
cloth. The [seal assembly](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=656)
suggests a fastened return. Model the small crest as a .92 mm raised
clip and seat an 8 mm stud on the exposed rubber. Its exact identity
is uncertain. All clip perimeter vertices sit below the roll and all
16 stud rim samples clear the rubber by .9–3.0 mm.

At 35% across, smooth the 135-code edge over three stations. Measure
its rise above the mean of both neighbours nine stations away. Find the
maximum within ±13 stations, keeping complete profiles with .45–2.8 px
rise. One station is .1% of the span. On 277 control profiles in each
movie the median rise is 1.28 px in both. The model varies too little
in lateral position. Reproject a 1 mm lift to recover pile height
from both edges of the gap, smoothing second differences along the cut.
The largest correction is .5 mm. The radio pad keeps its support.

The [shelf](brow.md) curves through a 3.4 mm radius with .8 mm of rise
at the front. A wider trial lost edge agreement. Estimate local sky
visibility from the hem height h and distance d as
`0.5 + 0.5 d / sqrt(d² + h²)`, the projected open fraction for a straight
edge. See the [hemisphere projection discussion](https://advances.realtimerendering.com/s2024/content/Roughton/SIGGRAPH%20Advances%202024%20-%20Hemispheres%20Presentation%20Notes.pdf#page=55).
Test the reflected lobe against the same horizon. The rubber uses the
curl radius for h and receives moving blade shadows. These local
sections neglect lateral curvature and distant cabin occluders.

## Native comparison

Compare `cb1de76` to `665ee59` at 1920 × 1080, 30 Hz over 118–149 s.
Freeze [material labels](gaps.md) including edge cells on the original
mesh and exclude publisher marks. Read game RGB before video encoding,
using seven batches of up to 144 frames with up to 18 preceding frames
for history. The final column measures MAE of successive changes in
full-range Rec.709 Y′, skipping batch boundaries.

| Region | RGB MAE | RGB RMS | Change MAE |
| --- | ---: | ---: | ---: |
| Windshield joint | 27.28 → 26.64 | 39.40 → 38.70 | 21.84 → 21.90 |
| Joint plus 12 px | 17.65 → 17.42 | 27.63 → 27.31 | 14.05 → 13.92 |
| Felt | 11.34 → 11.27 | 16.46 → 16.35 | 9.85 → 9.83 |
| Rear lip | 22.08 → 21.92 | 33.23 → 31.51 | 19.36 → 17.91 |
| Lip plus 12 px | 18.68 → 18.43 | 28.35 → 27.01 | 16.26 → 15.39 |
| Joint, mat, lip, panel and cowl | 11.14 → 11.07 | 18.72 → 18.42 | 8.55 → 8.47 |

Median / p90 absolute gap width error at 324,989 paired crossings drops
from .96 / 3.20 to .89 / 2.76 px. On controls it falls from 1.00 / 3.47
to .90 / 2.80 px. The last 280 frames regress from .79 / 2.33 to .88 /
2.81 px. Control lip MAE rises from 21.63 to 21.72 while RMS falls from
32.56 to 31.24. Early head motion still shifts the bright bead several
pixels. With the revised glasses shader from `2f69b14` on both builds
the combined RMS for frames 432–563 falls from 18.30 to 18.12.

Cold F4 captures at 13 s give combined MAE 19.03 / 19.04 / 12.03 for
`56196c0`, `118a3ce` and this build. At 24 s the values are 17.68 /
17.68 / 8.83. These include all intervening changes.

The retainer adds 151 vertices and 128 triangles with no new pass.
On a Radeon 780M, 192 interleaved pairs from frame 410 give median
paired cabin cost changes +.003 ms clean and +.004 ms with glasses.
Whole frame changes are +.011 ms in both modes. Median mesh construction
over 96 pairs was 7.96 → 7.93 ms. The deck, loft, header, seat and
[930 neutral takeovers](airframe.md) passed. Inspect pilot, radio and
four displaced-eye views in both modes using the [deck checks](brow.md#repeat).

## Repeat

Use the original [class file](gaps.md#repeat-on-a-new-build) and matching
[exports](sunlight.md#reproduce). Compression changes the scores. Build
both probes with the same sampler.

```sh
d=.cache/coaming
mkdir -p "$d"
git show cb1de76:engine/traveler.cpp > "$d/base.cpp"
c++ -std=c++20 -ffp-contract=off -O3 -Iengine -isystem .deps/usr/include \
    -isystem .deps/usr/include/x86_64-linux-gnu "$d/base.cpp" \
    research/traveler/receivers.cpp -lzstd -o "$d/old"
make -f Makefile -f research/traveler/lab.mk build/survey-receivers
python3 -m research.traveler.deck_depth "$PILOT" "$CLASSES" "$d/old" build/survey-receivers "$OLD" "$GAME"
python3 -m research.traveler.sill "$PILOT" "$OLD" "$GAME" --profile
python3 -m research.traveler.brow "$PILOT" "$OLD" "$GAME"
```
