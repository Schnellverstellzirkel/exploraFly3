# Hardware on the windshield bow

The [pilot's upper liner at 131 s](https://youtu.be/SvJ_o_QdmI0?t=131)
has three faint rings on short hexagonal bodies. At
[142 s](https://youtu.be/SvJ_o_QdmI0?t=142) the port fastener is visible
obliquely. The [earlier turn at 111–116 s](https://youtu.be/SvJ_o_QdmI0?t=111)
shows the same dark centre between two opposed highlights. A fourth
locknut would leave a bright stud there and a longer shadow on the liner.

## Physical assumptions

The [AA-5 series manual, chapter 56](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=655)
shows screws, washers and nuts around the windshield. The film constrains
the visible ends and the orientation of the seats. The type, thread,
finish and precise dimensions on this particular aircraft are uncertain.
The model uses these dimensional references.

* The [AN526 drawing](https://bildindustries.com/wp-content/uploads/2024/07/AN526.pdf#page=1)
  allows a No. 8 head 9.25–9.75 mm across and up to 2.59 mm high.
  The port model uses a 9.52 mm truss head with a 2.50 mm crown and
  recessed cross drive. The rim, four wings and socket share vertices.
* The [MS21083N08 dimensions](https://www.airfasco.aero/products/MS/MS21083.php)
  and [AN364 cross-reference](https://www.flywithspa.com/docs/pbm/toc453317740.html)
  suggest a 4.17 mm thread diameter, 3.99–4.78 mm nut height and 11/32 in
  wrench. All three upper fittings use the same 8.70 mm flats, 4.58 mm
  body, rolled collar and 0.96 mm of exposed stud. Each sits on a model
  of an [AN960-8 washer](https://www.aircraftspruce.com/catalog/pnpages/AN960-8.php)
  9.52 mm across and 0.81 mm thick.

For the port screw I measured the centroid and second moments of the
brightness departure from the surrounding liner in short groups of native
crops. The major axis rises about 26° to the right. Fitting the projected
ellipse of a circular land through the moving eye changed its inclination
from 19° to 49° relative to the survey eye. A smaller tilted locknut
still had the wrong centre and height. On the other three, the bright
centre falls off about 2 mm out from the stud axis. Each seat follows
from the exposed end, the bearing to the centre of its base and the
axial length. In `header.py` the bearing intersects the sphere of that
length on its far side.

The original sheet solution is held fixed up to each pressing. Rotating
the sampling of the most oblique land by 0.4 rad preserves the surrounding
triangle winding. All four 12-sided seats contain the full base of their
hardware. Of 1,437 vertex records in the decoded shell only the 52
seat records differ. The 325 boundary vertices and all 2,547
index triplets stayed byte-identical. The compressed shell lost
4 bytes. The minimum signed distance to the eye on this path is 133 mm.

The material follows two ideas from
[Real-Time Glints and Area Lights](https://diglib.eg.org/server/api/core/bitstreams/0b11a49d-9567-43ae-b4f4-6d308456fdca/content#page=5)
and [Hemispheres](https://advances.realtimerendering.com/s2024/content/Roughton/SIGGRAPH%20Advances%202024%20-%20Hemispheres%20Presentation%20Notes.pdf#page=55).
Roughness broadens the reflection of a finite opening and the amount
of light depends on its projected solid angle. The shader approximates
the port opening by a disk with the factor R²/(R²+d²), adds attenuation
beside the latch and scales deck bounce by the solar incidence on the
airframe. Two cones in the reflected direction distinguish sky openings
from the darker cabin floor. Geometric flats, polished bevels, satin collar
and shaded recess respond separately as the eye moves. This is a bounded
analytic approximation with fitted reflectances. It omits secondary
interreflection between the stud and the socket wall.

## Native moving comparison

I compared the integrated `cbe4b0f` engine and the hardware revision
against [118–149 s](https://youtu.be/SvJ_o_QdmI0?t=118) at 1920 × 1080,
30 Hz. The material trials used 97 poses sampled every 15 frames with
extra views at six-frame intervals after frame 450. Seconds 1, 4, 7,
… 28 were excluded from those trials. The initial inspection and earlier
camera and shell reconstruction had access to the full movie.

`fittings.py` projects an 8 mm radius around each original survey mark
with the same eye path and readout in both comparisons. It includes
partly visible disks, excludes publisher graphics and measures temporal
error on the intersection of consecutive valid supports at fixed pixels.
All quantities below use 8-bit levels. Temporal error is the absolute
difference of the two films' frame-to-frame luma changes.

| Region | Pixels | RGB MAE before → after | RGB RMS | Temporal Y′ MAE |
|---|---:|---:|---:|---:|
| Port | 1,521,092 | 18.08 → 11.78 | 24.03 → 16.05 | 9.55 → 7.69 |
| Upper left | 1,741,813 | 10.42 → 7.88 | 14.51 → 11.16 | 9.10 → 7.63 |
| Upper middle | 1,509,229 | 10.19 → 7.34 | 13.59 → 9.66 | 7.99 → 6.20 |
| Upper right | 1,138,057 | 12.49 → 8.53 | 17.79 → 11.46 | 11.22 → 7.42 |
| All | 5,910,191 | 12.73 → 8.87 | 17.85 → 12.33 | 9.34 → 7.24 |
| Check seconds | 1,853,438 | 12.15 → 8.53 | 17.14 → 12.10 | 9.49 → 7.32 |

Across the full frame RGB MAE went from 7.0447 to 7.0323, temporal
Y′ MAE from 3.5746 to 3.5679 and PSNR from 26.75 to 26.77 dB.
823 of 930 frames improved. In the 300 check frames 257 improved,
RGB MAE 7.0137 to 7.0022 and temporal Y′ MAE 3.6961 to 3.6889.

At approach seconds 13 and 24, disk RGB MAE on the earlier native
captures was 11.31 and 13.24 at `56196c0`, 11.33 and 13.25 at
`118a3ce`. The two moving exports scored 10.75 and 8.90 before,
10.65 and 4.97 after. Many other changes separate those older builds.
The upper folds still look smoother than the reference at second 13,
and the bright rim on the port screw has a slightly different orientation.

## Reproduction and interactive checks

```sh
python3 research/traveler/header.py "$scratch" --sections engine/traveler_sections.inc
cmp "$scratch/kerrville.shell.zst" assets/kerrville.shell.zst
cmp "$scratch/traveler_pad.inc" engine/traveler_pad.inc
python3 research/traveler/fittings.py "$pilot" "$before" "$after"
make -f Makefile -f research/traveler/lab.mk -f research/traveler/loft_normals.mk \
    -f research/traveler/deck.mk -f research/traveler/seat.mk build/survey-header \
    build/traveler-loft-test build/deck-test build/traveler-seat-test build/traveler-timing
build/survey-header
build/traveler-loft-test
build/deck-test
build/traveler-seat-test
build/traveler-timing 1920 802 100 1
```

`survey-header` checks all 1,374 fitting triangles against their normals,
pairs directed edges and tests the four open contact loops against the
actual liner. Roof and floor tests found zero leaks on 957 and 2,193
rays. Clearance was 94.29 mm over 930 recorded and 930 stress poses.
I also inspected both lenses with upper and port free looks at 3.8×
and 4×, turns of −46° and +52°, and displaced eyes. Hardware remained
seated from the side. The entire cabin lost 557 vertices and 42
triangles, saving 26,988 bytes of vertex and index storage.

Separate 780M runs at 1080p varied by about 0.02 ms on the cabin pass.
To reduce clock drift I also interleaved old and new meshes and pipelines
twice each per pose in one validated Vulkan process. On 82 frames spaced
11 apart, alternating ABBA and BAAB, mean cabin time went from
0.529 to 0.525 ms in F4 and 0.469 to 0.469 ms unaided. Median paired
differences were under 0.002 ms in both modes.
