# Small marks and the port light

At 24 s in the [approach](https://youtu.be/SvJ_o_QdmI0?t=118) a pale
arc stays near a darker curved clearing as the sky changes underneath.
Lower down, three white marks cross roads, fields and the propeller. On
one mark the local contrast drops from 52 to 1 and rebounds to 49 codes
in three frames. The blade crosses the line to the sun at the middle
sample. A second check near 29 s shows unequal halo widths along and
across the port pane at the same solar separation.

## Material

[ACRYLITE aviation grades](https://www.acrylite.co/files/content/acrylite.co/documents/product-information/acrylite-aviation/ACRYLITE-%20Aviation-Product-Brochure.pdf#page=13)
list refractive index 1.49 and typical visible transmission 91% initially,
89% after accelerated weathering. The two initial haze values of 0.5 and
1.5% rise to 1.0 and 2.2% respectively. The engine retains the existing
two-face Fresnel term at 1.493. Those data give no angular profile or
condition for this particular window.

[Measured PMMA scattering](https://www.mdpi.com/2673-9941/5/2/17)
distinguishes collimated and total transmission after surface abrasion.
[Measurements on soiled PV panels](https://www.mdpi.com/2304-6732/13/11/1009)
jointly track transmitted and scattered light at 635 nm. Both motivate
coupling local loss to directional scatter. Neither supplies aircraft
material constants. [Gu et al.](https://diglib.eg.org/items/2211d001-3ee3-4228-aa34-ccf479ef29ad)
also map contamination thickness and scattering on transparent surfaces.

* The port clearing follows a curved path in millimetres. The material
  removed at its centre accumulates in two banks. The Gaussian widths
  balance across the path since 3.9 = 5.2 × (0.45 + 0.30). Taper the
  effect where the rail shades the sheet. Narrow returns resolve a broken
  arc and two smaller flecks. A share of the broader fill comes from the
  existing lip light, normalized to the same luminance. The projected
  secondary image of the black backing widens at the fold.
* To redirect part of the halo, subtract a circular Gaussian and add an
  elongated one with the same area in the plane of tangential directions.
  Half widths are 0.048 and 0.14 in direction cosines. The radial envelope
  and hemisphere bound make the balance approximate. Every fifth pose,
  integrating the affected lobe with cosine weighting on a 256 × 128
  equal solid angle grid changes its integral by −0.013% at the median,
  under 0.018% throughout. This check covers the angular multiplier on
  the broad lobe alone.
* Each lower fleck extinguishes a fraction of the incoming image and
  scatters sunlight with a normalized Gaussian in the curved chart's
  tangent coordinates. Convolve the area with the ray footprint, then
  trace the shadow from the mark toward the solar disc. Centroids,
  coverage and scattering slopes are material estimates. A free point
  fit gives ranges of 1.11, 1.21 and 1.23 m against 0.94, 1.21 and
  1.20 m on the measured sheet. Keep all three on the actual surface.
  The middle-of-frame mark has the weakest depth evidence.
* A terrain pixel and a bright fleck above it move differently as the
  eye turns. Assigning the whole pixel to glass depth duplicated some
  edges. For the recording, re-intersect the fine deposits at the sensor
  row using the difference between cabin and background displacements.
  Keep the original depth and common shutter footprint. The runway pass
  receives the existing two transforms as 128 bytes of push constants.
  The survey uniform and camera stay unchanged. Unaided views skip this
  correction. Both modes use the same material.

## Native comparison

```sh
make -f Makefile -f research/traveler/gaps.mk build/survey-gaps
build/survey-gaps .cache/classes.bin
build/fly --airfield --glasses --film current.mp4 --fps 30 --seconds 31 --mute --size 1920x1080
python3 research/traveler/acrylic.py "$SOURCE" baseline.mp4 current.mp4 --classes .cache/classes.bin
python3 research/traveler/compare.py "$SOURCE" current.mp4
```

Compare `a3b0f6a` with `5b537b9` at 1920 × 1080, 30 Hz. Use the same
geometry labels and publisher exclusions throughout. Fit the material
on six one-second windows starting at 0, 6, 13, 16, 19 and 24 s.
[Held windows](veil.md) cover 390 frames, an additional block covers
360. The same flight informed earlier camera and geometry work. The
first version's full-film residuals motivated the row and halo tests,
so these windows check transfer within the flight.

| RGB mean absolute error | Fit | Held | Additional | All |
| --- | ---: | ---: | ---: | ---: |
| Clear port patch | 6.85 → 5.78 | 8.85 → 7.28 | 7.32 → 6.38 | 8.06 → 6.77 |
| Cleared strip | 7.31 → 6.87 | 8.40 → 7.23 | 7.95 → 6.61 | 8.08 → 6.96 |
| Arc | 6.07 → 5.65 | 7.94 → 7.24 | 5.61 → 5.59 | 6.89 → 6.46 |
| Lip | 18.45 → 18.23 | 19.15 → 18.90 | 19.56 → 19.52 | 19.16 → 18.99 |
| Native 17 × 17 glints | 9.57 → 8.94 | 9.51 → 8.84 | 9.14 → 9.92 | 9.40 → 9.20 |

On the [registered side patches](glaze.md), mean absolute deviation of
Y′ from a four-sample Gaussian blur on the arc rises from 1.78 to 2.18
against 2.26 recorded. Lip detail falls from 7.13 to 6.92 against 10.63.
Clear port frame-difference error falls from 1.33 to 1.29. The arc's
rises from 1.56 to 1.57.

Using the central 2 × 2 pixels of each 4 × 4 port cell between 3° and
11° from the sun, held RGB error falls 8.67 → 6.76. In frames 854–886
it falls 11.52 → 8.57. The held share above 250 Y′ rises 12.49 → 17.14%
against 28.36% recorded. Very bright regions remain too small.

For the 1,916 valid glint patches, take the strongest difference of
Gaussians at σ = 0.7 and 3 pixels, allowing ±8 px around each projected
mark. Mean strength error falls 31.54 → 15.70 Y′ codes. Mean absolute
change in strength rises 1.32 → 5.70 against 7.59 recorded. RGB errors
use native pixels without alignment. The centre mark remains too bright
in the additional block and its all-frame patch error rises 7.32 → 8.13.
The lower right pair improves 11.37 → 10.22. Across all 930 complete
frames RGB error falls 7.791 → 7.765, temporal Y′ error 3.718 → 3.715.

## Controls and cost

Two 30-frame recording probes applied alternating head motions at 19 s,
one also sweeping focal length from 1,196 to 2,551 px. These tested the
deposit implementation at `61ce152`. For 106 events over 24 codes of
local contrast the worst centroid miss from the projected sensor row
was 0.39 px, even at speeds up to 312 px per frame. Each had one
connected core above 55% of its local contrast. A 59° turn toward the
port and seven settled looks per mode covered direct sunlight, both
sides, roof, radios and 2× zoom on the final shader.

A native `traveler::Run` test took over at 2 s and flew another 8 s at
240 Hz, recording at 30 Hz through opposite rolls and three gaze changes.
Sampled banks ranged from −31° to +18°. The lower marks faded as the
aircraft turned away from their scattering directions. None of the
33 visible patch samples per mode reached 24 codes of local contrast.
The normal and F4 native probes both passed Vulkan validation.

On a shared Radeon 780M, swap the original and revised shader pair on
the current executable in [ABBA BAAB order](glaze.md). Each run warmed
96 frames at frame 390 then timed 120 moving frames at 1920 × 1080.
Median paired changes in the airport pass were +0.008 ms unaided,
+0.036 ms in F4. Whole-frame changes were −0.020 and +0.071 ms.
The unchanged F4 resolve alone varied by +0.024 ms. This comparison
includes the same push constant submission on both sides.
