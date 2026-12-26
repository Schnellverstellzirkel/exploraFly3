# Wyvern S.4 service markings

The game uses 813 Naval Air Squadron aircraft VZ749, code 272. The aim here is to keep its small instructions, working areas and access details in the right place and to keep the paint stable as it shrinks on a moving wing. All letters, masks and line geometry are generated from the game's original alphabet and physical dimensions. Photographs and diagrams remain reference material. Terrain in every game capture is adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

## Which details have direct evidence?

* The [Admiralty Pilot's Notes A.P. 4272C-P.N., second edition](https://www.scribd.com/document/649634498/Westland-Wyvern-Pilot-s-Manual) describe two port kick-in steps, the external yellow hood release, two 95 imperial gallon outer wing fuel tanks, a nine-gallon oil tank and port access to the oxygen equipment. See Part I, §§2, 7, 31–33 and 39. The manual covers later airframes. Applying individual service labels to VZ749 requires inference. [Mike Badrocke’s cutaway](https://aviadejavu.ru/Images6/AN/AN97-1/34-1.jpg) provides independent placement cues for the steps and servicing points.
* The [transcription of Air Ministry Order A189/49, paragraph 3](https://rafweb.org/Squadrons/Sqn%20Markings/Sqn_codes5.htm) specifies a downward-pointing red equilateral triangle with nine-inch sides, three red DANGER legends and white EJECTION SEAT inside. This is a period RAF specification. The [starboard view of 272](https://aviadejavu.ru/Images6/AN/AN97-1/37-2.jpg) and [second carrier view](https://aviadejavu.ru/Images6/MI/MI98-2/47-2.jpg) support the shape and station. Their resolution leaves the precise Fleet Air Arm lettering style uncertain. The filled red field measures nine inches on the tangent chart. The outer lettering sits separately over the surrounding paint.
* The [Wyvern photo archive](https://aviadejavu.ru/Site/Crafts/Craft20546.htm) identifies multiple airframes and schemes. The two vertical black step locators appear in [Jane’s 1954 VZ751 photograph](https://aviadejavu.ru/Images6/JS/Janes54/211-1.jpg) and [VZ753 at Ford](https://aviadejavu.ru/Images6/MI/MI98-2/50-1.jpg). [VZ757 in formation](https://aviadejavu.ru/Images6/MY/MY96-11/10-1.jpg), [converted VW870](https://aviadejavu.ru/Images6/MI/MI98-2/41-1.jpg) and the [formation image of VZ749](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) provide opposite-side warning positions. Only the lower photograph in the last image was measured. Its mirror provides no reliable photographer credit.
* A [deck photograph of 270](https://i.postimg.cc/CMW05D7k/2--RARE--Original--Royal--Navy--Photo--Westland--Wyvern.jpg) shows three white digits on the inner leading edge. The game applies the selected airframe number in that position. [Craig Sargent’s build notes](https://www.aircraftresourcecenter.com/Gal5/4301-4400/gal4365-Wyvern-Sargent/00.shtm) also report this marking, square corners on the walkway, six underside trestle labels and a withdrawal notice. His [port close-up](https://www.aircraftresourcecenter.com/Gal5/4301-4400/gal4365-Wyvern-Sargent/10.jpg) and [forward view](https://www.aircraftresourcecenter.com/Gal5/4301-4400/gal4365-Wyvern-Sargent/11.jpg) inform the hood and red fire legends. The author identifies several errors in the commercial decal instructions. Suspect sling and step legends were omitted. [Modellversium](https://a.modellversium.de/galerie/8-flugzeuge-modern/2189-westland-wyvern-s4.html) provides a further check on walkway corners.
* The [review of the lettering sheet](https://jmodels.net/visiones-revisiones/revisiones-aeronaves-plane-kit-reviews/british-wyvern-s-4-trumpeter-1-72/) and [airframe diagram](https://www.rcflight.se/pdf/pdf.aspx?a07=955#page=3) help locate much smaller inscriptions. Walkway wording draws on [other British marking references](https://media.hannants.co.uk/pdfs/AKS09.pdf). Exact wording and positions on VZ749 remain uncertain, particularly the tank and support legends. Wing filler labels are tied to the current cap geometry. The cap station itself has not been independently measured. These are original reconstructions for free flight.

## Physical registration

The [airframe study](../fuselagefit/README.md) estimates cameras from the outer silhouette. The five-camera test in [register.cpp](register.cpp) uses those fits and door and warning positions read separately from the photographs. It inverts the perspective projection onto the curved fuselage via the live halfHull function. The step reference lies halfway up each D-shaped door. The warning reference is halfway between its horizontal edge and its tip. Scanner blur and airframe variation can move such tiny features by several pixels. These are registration residuals for calibration landmarks. Independent evaluation of the silhouette uses held-out cuts in the airframe study.

| Feature | Measured images | Inferred mean y, z in metres | Model y, z | RMS registration |
|---|---:|---|---|---:|
| Upper door | 2 | +.344, .670 | +.345, .678 | .81 px |
| Lower door | 2 | −.093, .244 | −.092, .252 | 1.10 px |
| Warning | 5 | −.380, .995 | −.374, .963 | 4.05 px |

[The leading-edge study](nose.py) separately fits a pinhole camera to the spinner silhouette, rotor separator, intake rim, cooler, lateral inlet, forward wing fold and bow foot of 270. Excluding one landmark at a time placed the best number centre 1.33–1.53 m outboard. The new 1.40 m station clears the 1.25 m panel joint. The predicted white lettering spans 13.2 × 7.3 px against roughly 14 × 7 px in the 640 × 466 scan. The centre error fell from 24.3 to 9.5 px. The remaining discrepancy is mostly vertical. A single oblique view leaves uncertainty in the camera pitch, leading edge and folded wing geometry. The label follows the actual wing nose. The local linear approximation to the leading height deviates by at most 0.113 mm from wingSection across the 240 mm plate.

## Rendering

[Stencil](../../engine/stencil.cpp) uses the centreline distances in [Lettering](../../engine/lettering.cpp) at startup to bake entire words and the triangle. For close glyphs [direct curve rendering](https://jcgt.org/published/0006/02/02/) and [Lengyel’s March 2026 retrospective](https://terathon.com/blog/decade-slug.html) explain the strengths of analytical edges. These inscriptions frequently project many strokes to one pixel. Integrating a whole inscription at successive scales preserves the contribution of neighbouring characters and their gaps. The original signed distance to the triangle is used only while generating coverage.

* One 512 × 512 linear RGBA8 texture contains 14 independent masks. Red and green hold the disjoint red and white ink of the warning. Blue and alpha each hold four rows, several split horizontally into two short legends. Borders remain clear through level five for packed rows and level six for the warning. [NVIDIA’s atlas study](https://download.nvidia.com/developer/NVTextureSuite/Atlas_Tools/Texture_Atlas_Whitepaper.pdf) explains mip contamination at adjacent cells. Every level is integrated in linear area with ties-to-even rounding. [The test](../../tests/stencil.cpp) checks coverage, margins, channel separation, all three outside legends and the area of the central connected triangle. The reconstructed side was 9.00007 inches. Maximum drift per mask was 0.000130 of the full atlas area, and the worst relative change over all masks was 0.602%. The CPU test passed AddressSanitizer and UndefinedBehaviorSanitizer.
* [serviceMarks](../../shaders/stencil.glsl) selects a local material chart on the live mesh using metres and evaluates the position derivatives before branching. The paint receives the same finish, wear, seams and lighting as the rest of the aircraft. A tangent projection accounts for the fuselage shoulder. The D-shaped access doors use the same filtered groove derivative as the metal panel seams. Their recessed outline and rolled lower lip alter the normal and roughness. These are flush surface details with no animation or silhouette displacement.
* The atlas is bound at slot 9 in the hull pass. It adds no draws, dynamic descriptors, mesh vertices, per-frame uploads or host work. Seven levels from 512² through 8² total 1,398,016 bytes, copied into one mapped staging buffer once and transferred in one command with seven regions. The temporary host array, staging allocation and device image briefly coexist. A fragment outside the sparse inscription bounds performs zero atlas fetches. A fragment inside uses four trilinear samples for all channels, at most 32 RGBA texel contributions before cache and sample sharing. No hardware counter was used for actual memory traffic.

### Reducing blur and motion error

The [Vulkan texture sampling chapter](https://docs.vulkan.org/spec/latest/chapters/textures.html) describes explicit gradients and implementation-dependent anisotropy. [AMD’s recent sampling study](https://gpuopen.com/learn/af-ntc-anisotropic-filtering-research/) illustrates how footprint shape affects detail at oblique angles. This engine uses a standard linear texture sampler without hardware anisotropy.

[The filter](../../shaders/stencil_filter.glsl) uses the four quarter-cell centres of a pixel mapped through the local Jacobian J in texels. This retains orientation and shear. Each subcell occupies half a pixel per axis, so its mean residual variance per texture axis is trace(J Jᵀ)/96. A box mip at integer level L followed by linear interpolation adds approximately (4ᴸ − 1)/4 over level zero, averaging over texel phase. The filter interpolates in that variance between levels. A smooth fade limits footprints beyond the last uncontaminated level. This scalar residual is an approximation to anisotropic coverage.

[The Vulkan experiment](sample.comp) compares the shader with ordinary textureGrad using a 32 × 32 integration of the base bilinear texture as reference. The charts cover the two-line emergency release, white seat lettering, slanted red warning and small walkway inscription. The test samples each at 4 orientation pairs, 4 major lengths from 2.83 to 22.63 texels, aspect ratios 1, 2, 4 and 8, and 8 subpixel phases covering .924 pixel. Each phase has 64 × 16 samples per chart, for 2,097,152 total evaluations. Motion error is the RMS first difference of coverage error within a sequence. This test covers minification of the atlas itself. It excludes lighting, occlusion and final temporal reconstruction.

| GPU and chart | Spatial RMS, ordinary → four taps | Motion RMS | Mean signed error |
|---|---:|---:|---:|
| RTX 4060 Laptop, release | .114338 → .026927 | .027733 → .019570 | −.004224 → −.000554 |
| RTX 4060 Laptop, seat | .093478 → .016142 | .021873 → .011444 | −.003709 → −.000316 |
| RTX 4060 Laptop, warning edge | .079842 → .018650 | .019546 → .014611 | −.003033 → −.000150 |
| RTX 4060 Laptop, walkway | .089328 → .021022 | .022387 → .015472 | −.005679 → +.000066 |
| **RTX, all four** | **.09509 → .02107** | **.02308 → .01555** | **−.00416 → −.00024** |
| **Radeon 780M, all four** | **.09561 → .02108** | **.02306 → .01550** | **−.00420 → −.00024** |

Spatial coverage error fell by 77.8% on the RTX and 78.0% on the Radeon. The corresponding motion error fell by 32.6% and 32.8%. A two-sample principal-axis split tested during development reached .05101 spatial and .02338 motion RMS on the RTX release chart. The four subcells improve both on that chart. These numbers compare the specific ordinary sampler and atlas used here. They cannot establish an advantage over other rendering systems.

### Rectangular walkway coverage

The upper walkway has square elbows. Taking the maximum of four separate line masks underestimates coverage where two strokes share a pixel. Guided by [exact polygonal filtering](https://jonathanolson.net/exact-polygonal-filtering), the shader integrates two rectangles that meet at the step and subtracts an inset copy. The equivalent axis widths match the variance of the projected pixel. An independent double-precision polygon clipping test in [walk.cpp](walk.cpp) evaluates 240,100 footprints around three elbows and four straight runs. Pixel widths vary from 4 to 64 mm and aspect ratios up to 8. The aligned-footprint solution is exact up to rounding. Skewed footprints retain an error where the two coordinates are correlated.

| Model | Coverage RMS | Corner RMS | Aligned maximum |
|---|---:|---:|---:|
| Maximum of four bars | .08052 | .09600 | .299 |
| Integrated step using fwidth | .06762 | .06898 | 2.2 × 10⁻¹³ |
| Integrated step with matched variance | .02457 | .03067 | 2.2 × 10⁻¹³ |
| Trapezoidal marginal per axis | .01650 | .02521 | 2.2 × 10⁻¹³ |

We retained the variance model for its lower cost. Against the separate bars in 96 alternating 1080p pairs on the RTX, its median change was −8 µs in the close inner-wing view and −2 µs in the port view. The extra trapezoidal arithmetic measured +2 µs and +3 µs respectively. Individual differences are small relative to clock and scheduling variation.

## Cost in the aircraft pass

[The draw study](study.cpp) uses Vulkan timestamps around Aircraft::draw on Linux at 1920 × 1080. The private control pipeline omits the serviceMarks call. Geometry, cockpit, propellers, glass, all other paint, state and descriptor layout stay the same. Both paths reuse one recorded scene and its HDR target. Depth is cleared outside each interval. There are 32 warm-up pairs then 128 measured pairs per view, with balanced ABBA and BAAB ordering. Timings exclude scene preparation, readback and presentation.

Table entries give p50 / p95 / p99 in microseconds. The final column measures each marked draw minus the adjacent control draw before sorting the differences. The process ran on logical CPU 14 of a Ryzen 7 7840HS with shared host load and unlocked clocks. Both paths showed large timing outliers. These percentiles describe this run. They cannot isolate the cause of the outliers or predict full-frame throughput.

| GPU and camera | Control, µs | With markings, µs | Paired change, µs |
|---|---:|---:|---:|
| RTX 4060 Laptop, chase | 225.3 / 235.5 / 694.3 | 231.4 / 239.6 / 1488.9 | 6.1 / 13.3 / 1260.5 |
| RTX 4060 Laptop, port | 694.3 / 1549.3 / 2211.8 | 725.0 / 1727.5 / 2250.8 | 28.7 / 1030.1 / 1556.5 |
| RTX 4060 Laptop, fin | 461.8 / 1175.6 / 2185.2 | 489.5 / 1197.1 / 1698.8 | 25.6 / 720.9 / 1227.8 |
| RTX 4060 Laptop, steps | 1114.1 / 2149.4 / 2725.9 | 1183.7 / 2459.6 / 2524.2 | 64.5 / 1054.7 / 1346.6 |
| RTX 4060 Laptop, warning | 496.6 / 519.2 / 1562.6 | 541.7 / 738.3 / 1700.9 | 44.0 / 254.0 / 1203.2 |
| RTX 4060 Laptop, inner | 740.4 / 860.2 / 1095.7 | 797.7 / 804.9 / 1178.6 | 56.3 / 60.4 / 288.8 |
| Radeon 780M, chase | 605.9 / 748.6 / 1010.3 | 642.1 / 927.7 / 1056.5 | 32.7 / 54.2 / 411.7 |
| Radeon 780M, port | 898.7 / 1024.7 / 1079.6 | 962.3 / 1108.6 / 1242.1 | 63.6 / 100.3 / 249.9 |
| Radeon 780M, fin | 568.4 / 784.9 / 808.7 | 608.6 / 850.3 / 889.7 | 38.0 / 73.2 / 121.6 |
| Radeon 780M, steps | 1390.8 / 1489.6 / 1563.1 | 1539.8 / 1651.1 / 1744.1 | 148.5 / 202.7 / 332.3 |
| Radeon 780M, warning | 1230.0 / 1322.4 / 1544.5 | 1400.8 / 1531.6 / 1592.5 | 171.7 / 210.3 / 313.1 |
| Radeon 780M, inner | 1093.6 / 1196.0 / 1245.0 | 1219.1 / 1310.1 / 1398.8 | 128.3 / 168.1 / 278.2 |

The startup test used an already constructed typeface, ten warm-up iterations and 101 measured builds of the atlas. Wall times include allocation and staging in the blocking upload. Image destruction was outside the measured interval. Both operations run only during aircraft creation. The same atlas in a previous run on the same laptop with the RTX device gave 1.89 / 2.46 / 3.10 ms for construction and 1.65 / 3.47 / 5.17 ms for upload. The large spread between runs limits comparisons.

| Device | Image allocation, bytes | CPU construction, ms | Upload wall time, ms |
|---|---:|---:|---:|
| RTX 4060 Laptop | 1,399,808 | 6.06 / 15.24 / 20.71 | 7.78 / 21.35 / 26.11 |
| Radeon 780M | 1,441,792 | 1.45 / 1.75 / 2.02 | .43 / 3.47 / 9.33 |

## Reproducing the studies

Run from the project root after preparing normal engine dependencies and terrain. Only the small CPU coverage test is attached to the main check target. The optional labs use a separate build directory. The private timing build generates a fragment variant without the service call and adds a second pipeline to a private copy of aircraft.cpp so both pipelines use the same live binding layout.

```sh
mkdir -p .cache/stencil/shots .cache/stencil/cameras .cache/stencil/rtx .cache/stencil/radeon
make -s -j2 BUILD=build-stencil -f Makefile -f research/stencil/lab.mk \
    -f research/fuselagefit/lab.mk \
    build-stencil/stencil build-stencil/stencil-sample build-stencil/stencil-walk \
    build-stencil/stencil-study build-stencil/stencil-register \
    build-stencil/fuselagefit build-stencil/profile.so build-stencil/fuselage-shot
build-stencil/stencil
build-stencil/stencil-walk
tools/validate build-stencil/stencil-sample
FLY_GPU=Radeon tools/validate build-stencil/stencil-sample
tools/validate build-stencil/stencil-study .cache/stencil/shots 1056 4 \
    steps warning oblique bay quarter starboard cap stepdoor inner joint jointangle \
    wingtip tail outer fire oil pins oxygen port fin chase
build-stencil/stencil-study startup
build-stencil/stencil-study .cache/stencil/rtx 1920 128 chase port fin steps warning inner
FLY_GPU=Radeon build-stencil/stencil-study startup
FLY_GPU=Radeon build-stencil/stencil-study .cache/stencil/radeon 1920 128 chase port fin steps warning inner
```

For the independent camera work, use the optional NumPy/SciPy tools from [the silhouette study](../fuselagefit/README.md). Camera residuals vary with airframe revisions. These commands produce original renderer frames and numerical reports. The scans are unnecessary at runtime.

```sh
dir=.cache/stencil/cameras
build-stencil/fuselagefit > "$dir/mesh.bin"
python3 -B research/fuselagefit/survey.py "$dir/mesh.bin" \
    --library build-stencil/profile.so --camera-dir "$dir" \
    --only VZ751 --only VZ753 --only VZ757 --only VW870 --only VZ749
build-stencil/stencil-register "$dir"
PYTHONPATH=research/fuselagefit python3 -B research/stencil/nose.py \
    "$dir/mesh.bin" build-stencil/profile.so "$dir/270.txt"
for plate in VZ753 VZ749 270
do
    build-stencil/fuselage-shot "$dir/$plate.txt" "$dir/$plate.png"
done
```

The native camera projection agreed with the fitted pinhole equation over the complete vertex set to within 0.000057 px on VZ753, VZ749 and 270. This checks the coordinate conversion. Fitting error against the photographed aircraft is much larger and is reported above. The warning retains a minimum tangent clearance of 32.55 mm to the fuselage aperture in the measured build.

An optional [local inspector](pairs.py) pans and zooms the native frames and unmodified scans together. With local copies of [VZ753](https://aviadejavu.ru/Images6/MI/MI98-2/50-1.jpg), [the formation photograph](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) and [270](https://i.postimg.cc/CMW05D7k/2--RARE--Original--Royal--Navy--Photo--Westland--Wyvern.jpg) in `.cache/stencil` as `50-1.jpg`, `formation.jpg` and `deck270.jpg`, run `python3 -B research/stencil/pairs.py .cache/stencil` and open `.cache/stencil/markings.html`. The photos remain local to the study. The five selectable areas compare specific positions. Differences in airframe, folded wings, lighting, background and camera calibration remain visible.
