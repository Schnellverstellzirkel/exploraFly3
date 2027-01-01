# The shelf beneath the Traveler glare shield

The [pilot’s downward glance](https://youtu.be/SvJ_o_QdmI0?t=71) shows
a bound mat, a strip of exposed trim, then a dark rolled face above the
radios. [On final](https://youtu.be/SvJ_o_QdmI0?t=131) the bright strip
changes width along the panel and moves against the receiver. Compare
five consecutive 935 × 136 crops at (985,944), beginning at 134.767 s
in the original and 16.767 s in the game. The old 5 mm drop misses
most of this reflection and puts the placard too high. The
[AA-5 series manual](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=309)
distinguishes the glare shield from the instrument panel deck.
The dimensions below are estimates for this airframe.

## Recovering the shape

[Wu et al., CVPR 2026](https://openaccess.thecvf.com/content/CVPR2026/papers/Wu_MVInverse_Feed-forward_Multiview_Inverse_Rendering_in_Seconds_CVPR_2026_paper.pdf)
use multiple views to constrain geometry and appearance together. Here
the same physical surface must explain every pose. The estimator uses
the existing cabin track and two half-contrast crossings along normals
to the projected old rail. Exclude the middle second of each three
from the dimensional fit. Reproject the rail 1 mm lower and 10 mm
forward to turn the median displacements into approximate heights
and widths. Fit the aft crossing with a regularized cubic spline.
Parallax favors a closer rail, but the small eye baseline gives a
weak absolute depth. Use 90% of the former range near the radios
and retain the support beneath the receiver.

The last third of the mat turns toward a 4–8 mm binding. This leaves
9–28 mm of exposed shelf and a 1.8 mm round at the front of the panel.
Reflections depend on the surface normal, the eye and the angular sky.
The incident sun ray must clear the binding in the local fore-aft
section and miss the propeller. Lateral variation across that short
ray is neglected. The [filtered highlight](https://www.jcgt.org/published/0010/02/02/)
uses the existing footprint-aware specular calculation. The vinyl
placard follows a 100 × 18.4 mm tangent plane with individually filtered
strokes. The registration plate below retains the generic AA-5 marking.

## Native moving comparison

Compare `931cdba` with `30a51e8` over the same 930 frames. Values below
are limited-range Y′ errors in projected strips with publisher marks
excluded. The second pair excludes the 13–19 s development burst.
Both checks use the same video and the previously fitted cabin track.

| Measurement | 300 frames withheld from fit | Outside burst |
| --- | ---: | ---: |
| Front crossing, median absolute px | 2.40 → 0.94 | 2.27 → 1.94 |
| Aft crossing, median absolute px | 9.57 → 1.14 | 11.10 → 1.32 |
| 40 px interface MAE | 51.43 → 19.83 | 52.06 → 23.90 |
| Same strip, consecutive change MAE | 4.17 → 4.19 | 4.69 → 4.78 |
| Shelf interior MAE | 85.44 → 12.98 | 86.64 → 16.63 |
| Panel face MAE | 12.45 → 8.35 | 16.43 → 8.08 |
| Placard neighborhood MAE | 23.09 → 12.87 | 23.90 → 10.02 |

Of 10,727 measurable held-out pilot profiles, 10,548 old and 10,536
new profiles yielded both edges. Intensity comparisons include missed
edges. The hem still looks too even and the lettering and violet rim
differ from the recording. The 40 px strip has slightly higher change
error on these subsets. Whole-frame RGB MAE fell from 9.373 to 9.182,
PSNR rose from 24.04 to 24.49 dB and temporal Y′ MAE fell from 4.003
to 3.927. Those metrics describe image agreement on this flight.

## Repeat

Use the [film commands](sunlight.md#reproduce) for each revision with
its matching shaders, then run from the project root.

```sh
python3 -m research.traveler.brow pilot.mp4 earlier.mp4 revised.mp4
make -f Makefile -f research/traveler/deck.mk build/deck build/deck-test build/traveler-timing
build/deck-test
mkdir -p .cache/deck
for mode in 0 1; do
    build/deck .cache/deck 1440 "$mode" 2
    build/traveler-timing 1920 410 96 "$mode"
done
```

[Deck tests](deck.md#repeatable-checks) passed for 930 recorded and
930 stress poses, including the independent lower-cabin and roof rays.
The pilot and radio views retain clearance in both modes. The other
aircraft’s cabin and glazing shaders compiled byte-for-byte identically.

On a shared Radeon 780M, two interleaved runs per build gave mean
cabin times of .285 → .281 ms clean and .276 → .280 ms with glasses.
From frame 410 each run measured 96 moving frames after 96 warmups.
Mean frame medians were 3.489 → 3.403 and 4.453 → 4.617 ms respectively.
The two baseline glasses medians alone span 4.260–4.645 ms.
