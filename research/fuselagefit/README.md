# Does the S.4 have the right outline?

This is an offline measurement of the triangles returned by `wyvern::build()` at rest. The game has no dependency on this survey, its Python packages, photographs or drawing coordinates. The survey stores hand-read distances and points. Reference artwork remains outside the source tree.

The strongest finding is that the fin needed a higher crown and the fuselage a lower aft deck. One shared station change cut RMS error from **8.54 to 3.37 pixels on 21 points in three additional photographs**. The cameras were fixed before testing either shape. Applying the same camera model to the printed wing insignia also revealed that both circles were too large and too far outboard.

## Scale and source selection

The principal anchors are the 44 ft span (13.4112 m) and the 42 ft 3 in overall length (12.8778 m) in [FM 30-30, supplement 5, June 1954, Wyvern](https://manuals.plus/m/de74e063a617f2ce932a6a273057a6111785c92b1ac94869749f7220fb553603.pdf#page=423). [British Aircraft](https://www.britishaircraft.co.uk/aircraft/westland/wyvern/566/) and [Dynavector's historical notes](https://www.dynavector.co.jp/airmodel/english/e_s_4.html) agree. There is real uncertainty in the nominal length. The British [A.P.4280L, card 402(S), November 1952, p. 41](https://www.blunham.com/Radar/SignalsMuseum/PDFs/MiscOther/AP4280Lcards.pdf#page=41) gives 42 ft (12.8016 m), a 0.59% difference. The card depicts a different tail configuration. Catalogue heights with the tail down include the landing gear and ground attitude. They cannot be applied as a fin height above the propeller shaft. The preserved TF.1 has a different nose and was excluded.

Photographic measurements use the following unrotated scans. Pixel coordinates identify pixel centres from the upper left, with row number increasing downwards. See the [catalogue of source publications and captions](https://aviadejavu.ru/Site/Crafts/Craft20546.htm). Scanning, reproduction, cropping and focal length are unknown.

| Plate in `plates.py` | Native pixels | Subject and use |
|---|---:|---|
| [WN334 side](https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg) | 1229 × 434 | 831 Squadron, 22 February 1956. Port side, lower finlet only partially distinguishable against stabilizer. |
| [WN334 belly](https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg) | 648 × 564 | Same airframe and date. Oblique underside view constrains planform and tail. These are correlated observations. |
| [VW885](https://aviadejavu.ru/Images6/MY/MY96-11/11-1.jpg) | 989 × 363 | Early TF.4, March 1952. Development comparison only. No auxiliary fin measurements. |
| [VZ796](https://aviadejavu.ru/Images6/MI/MI98-2/33-1.jpg) | 1079 × 743 | Over HMS Eagle. Starboard view, both outboard fins visible. |
| [VZ753](https://aviadejavu.ru/Images6/MI/MI98-2/50-1.jpg) | 898 × 556 | 813 Squadron at Ford. Ground pose, wing and gear occlude the belly. Spinner and near tailplane reach frame boundaries. |
| [VZ757](https://aviadejavu.ru/Images6/MY/MY96-11/10-1.jpg) | 988 × 748 | Foreground aircraft in 813 Squadron formation, August 1953. Opposite viewing angle to the first side view. |
| [VZ749](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) | 952 × 960 | Foreground 272 of 813 Squadron, lower photograph only. The artwork above it is excluded. Used to check the proposed aft silhouette and lower wing markings. |
| [VZ751](https://aviadejavu.ru/Images6/JS/Janes54/211-1.jpg) | 1132 × 466 | Additional silhouette check, port on ground in Jane’s 1954. |
| [VW870](https://aviadejavu.ru/Images6/MI/MI98-2/41-1.jpg) | 903 × 559 | Additional silhouette check, starboard on ground, canopy open and excluded. |
| [Mk4-tanks](https://aviadejavu.ru/Images6/AI/AI56-11/24-1.jpg) | 669 × 513 | Air Pictorial, November 1956. Rare wingtip tanks. Both upper wing markings measurable, tank geometry excluded. |
| [VZ762](https://aviadejavu.ru/Images6/MM/MM-194/0448-01-2-4.jpg) | 831 × 693 | Foreground 192 in 813 Squadron formation, 1953. Upper wing marking. |
| [Deck132](https://aviadejavu.ru/Images6/MY/MY77-7/53-3.jpg) | 817 × 553 | Carrier deck. Both upper wing markings checked. Extended flaps, occluded spinner and uncertain serial. |
| [VZ782](https://aviadejavu.ru/Images6/MI/MI98-2/48-1.jpg) | 576 × 353 | 703 Squadron 082, deck. Additional upper wing check. |
| [VZ749-deck](https://aviadejavu.ru/Images6/AN/AN97-1/37-2.jpg) | 686 × 389 | Same 272 on HMS Eagle in 1956–57. Starboard view, uncertain fin boundaries and white spinner against bright sky. |

For a separate cross-check, `sections.py` uses orthographic plan and side supports from the 1952 card, the [Continalux four-view](https://maquettes-missiles.blogspot.com/2017/03/le-westland-wyvern.html), [Air International, January 1997](https://aviadejavu.ru/Images6/AN/AN97-1/33-2.jpg) and [Air Enthusiast, 1998](https://aviadejavu.ru/Images6/AE/AE98-3/51-2.jpg). The plan width and side height use their own scales, set by the span and length in each plate. The 1952 card was displayed at 1024 px across. Obscured cuts are missing values. Side and plan supports constrain a section's extents. They cannot determine curvature under the wing or prove an exact ellipse. These are recognition and publication drawings with unknown common ancestry and appreciable disagreement.

## How to measure a production mesh against a cropped photograph

The [BOP benchmark](https://bop.felk.cvut.cz/tasks/) separates visible-pose and reprojection errors. The [2024 challenge report](https://arxiv.org/abs/2504.02812) describes learned methods for unknown object poses. Here the exact game geometry, object class and approximate viewing direction are already known. There is no depth image, independently measured pose, or labelled background mask. Reporting a BOP score would be inappropriate. The point of the experiment is to test where the *shape* disagrees after removing camera placement as far as the data allow.

[Sengupta et al., CVPR 2026](https://agnivsen.github.io/pose-from-silhouette/) use area and ellipse descriptors to search orientation from unoccluded orthographic silhouettes. The historical pictures contain overlapping aircraft, stores, motion blur, scanner distortion and appreciable perspective. The tests below include the orthographic limit to measure this sensitivity. Our fit uses component correspondences and local refinement from an approximate pose. It carries no guarantee of a global optimum.

1. Stream indexed vertices and triangles from the actual builder, discard internal materials for each silhouette, and deduplicate edges. A triangle cut by a screen line reaches its extrema on its edges. For a union of triangles take the extreme over every intersected edge, even if a different triangle is in front. This gives the exterior support in a material group at a fractional pixel without a raster grid. Interior details and hidden contours require an explicit identification of the part being measured.
2. Fit image origin, scale in px/m, three angles and inverse range. The rows R, V, D point right, down and toward the camera. A local point P projects to (cx, cy) + scale (R·P, V·P)/(1 − D·P/range). The chosen optical axis passes through the model origin, with a principal point allowed to move in the crop. Aspect is square by default. Camera tilt, range, cropping and printing distortion remain partly confounded. The reported camera is a registration device.
3. Use bounded [trust-region least squares](https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.least_squares.html) with the soft L1 loss, first at four times the residual scale and then at the specified scale. These weights are heuristic pixel tolerances for blur and correspondence, with no probabilistic interpretation. When the entire component misses the cut, use signed distance to its nearest projected edge. Report these cases separately. Occluded stores, antennas, gear and moving blades are excluded.
4. Recompute the winning edge at each step. For a cut v(q) of edge AB with interpolation t and image slope k, its differential is (1−t)(dvA−k duA)+t(dvB−k duB). At a whole-part extremum use just the winning vertex. A tiny complex perturbation differentiates only the smooth camera matrix. This avoids applying complex arithmetic to visibility tests. The derivative is local between switches of the winning edge. [Analytical silhouette derivatives](https://www.sciencedirect.com/science/article/pii/S1047320320301851) and [Wu et al., SIGGRAPH 2025, differential visibility](https://research.nvidia.com/labs/prl/publication/wu2025diffvisibility/) motivate handling the boundary explicitly. Our narrower calculation needs neither a photometric renderer nor a path-integral derivative.
5. Freeze the camera before testing proposed dimensions. The marks in `plates.py` tagged `fit=False` are never used to place the camera. The separate `holdout.py` run also withholds the aft upper fuselage and fin tip. Its candidate is a physical station change shared by all images. Report the signs and magnitudes of residuals at the original resolution, including failures.
6. To measure a painted circle, take 256 points in its material coordinates and intersect them with the indexed triangles. Use barycentric interpolation on each physical face and the outermost intersection for a given side. Skip gaps in the skin around hinges, fail if more than 10% of the samples are missing, then find the projected extrema. The upper wing uses the visible white boundary because the outer blue blends into the deck paint. Its inferred outer diameter assumes the two-thirds white-to-blue radius ratio in `shaders/livery.glsl`. No colour value is fitted.

## Reproduce

From the repository root, with the game's build prerequisites, Python 3, NumPy and SciPy installed, run the following. On the shared development machine use the team resource wrapper for each stage. The optional Make fragment is deliberately separate from the game build.

```sh
lab=research/fuselagefit
build=build-fuselagefit
cache=.cache/fuselagefit/repeat
mkdir -p "$cache"
make -s -j2 -f Makefile -f "$lab/lab.mk" BUILD="$build" "$build/fuselagefit" "$build/profile.so"
"$build/fuselagefit" > "$cache/model.bin"
python3 -B "$lab/check.py" "$cache/model.bin" --timing 8
python3 -B "$lab/survey.py" "$cache/model.bin" --sections --verbose --camera-dir "$cache"
python3 -B "$lab/holdout.py" "$cache/model.bin" --reconstruct --sensitivity
python3 -B "$lab/roundels.py" "$cache/model.bin"
```

The optional native render uses the ordinary Vulkan pipeline. The camera carries the measured off-centre principal point, so temporal jitter is disabled for this single observation. A separate lens test checks every projected mesh vertex against the camera equation before dispatch. Compare the resulting frame with the original scan at equal pixel coordinates. Lighting, markings, rotor phase, aircraft configuration and backdrop are unconstrained. Any game terrain is adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

```sh
make -s -j2 -f Makefile -f "$lab/lab.mk" BUILD="$build" "$build/fuselage-shot"
tools/validate "$build/fuselage-shot" "$cache/VZ749.txt" "$cache/VZ749.png"
```

For direct A/B comparison export the first and second builds to separate files. The command `python3 -B "$lab/holdout.py" first.bin --candidate second.bin --sensitivity` registers on the first and uses the same camera for both. With neither flag, `holdout.py` applies the proposed station displacements to a single older mesh. With `--reconstruct` it approximates the early geometry on the later mesh. This uses monotone cubic interpolation to displace the upper surface while preserving the keel, with linear fin scaling above 1.45 m. It cannot exactly recreate the original loft sampling or hinge topology.

The export format is native-endian, two uint32 counts (vertices, indices), one float32 quartet (x, y, z, material) per vertex, then the uint32 triangle index stream. Camera text contains width, height, principal point, pixels per metre, inverse range and three row vectors. Material numbers in `survey.py` follow `engine/wyvern.hpp`. A renumbering requires revisiting the masks.

## Measurements from the 26 December builds

The direct comparison uses an early 90,809-vertex, 137,376-triangle export and a later 104,337-vertex, 155,994-triangle export. Other detail work progressed between exports. Grouping by material isolates the principal contours. The game model rotates and translates as a rigid body for this test with controls neutral. For the individual station changes the duplicate single-mesh test gives similar results.

### Stations and aft silhouette

The span and length anchors support keeping the overall scale. The apparent horizontal tail span in the WN334 underside scan is roughly 244/534 of the apparent wing span, about 6.13 m in the orthographic approximation. The model spans 6.126 m across its tailplane. Perspective and dihedral limit the precision of that ratio.

The 14 sections from `--sections` compare independent width and height supports with the drawing medians. A selection follows, in metres relative to the model's propeller shaft. Positive y is forward. Each cell gives mesh / drawing median. Missing keel cuts correspond to obscured stations.

| y | Half width | Highest fuselage or canopy point | Keel |
|---:|---:|---:|---:|
| −4.00 | .349 / .383 | .755 / .678 | −.677 / −.589 |
| −3.55 | .389 / .421 | .822 / .795 | −.710 / −.612 |
| −2.65 | .480 / .505 | .984 / 1.021 | −.760 / −.652 |
| −1.58 | .595 / .591 | 1.205 / 1.039 | −.795 / −.719 |
| −.17 | .708 / .660 | 1.748 / 1.647 | — |
| .06 | .715 / .675 | 1.781 / 1.719 | — |
| .76 | .740 / .710 | 1.465 / 1.343 | — |
| 2.52 | .769 / .702 | 1.012 / .938 | −.845 / −.777 |
| 3.68 | .747 / .671 | .800 / .739 | −.826 / −.723 |

The drawings suggest a smaller forward section. The measured photo contours disagree by only a few pixels for most cuts. Cropping, old variants, uncertain shaft locations and non-independent publication drawings make an overall narrowing hard to justify. The canopy aperture cannot be inferred from outer fuselage width. The drawing fin crowns above the shaft are 3.223, 3.309, 3.142 and 3.016 m, respectively for Continalux, AN97, AE98 and AP52.

The aircraft owner implemented these changes to the common loft. The keel and widths remain fixed. At y = −1.58 m the hood rail reaches 1.205 m while the upper fuselage station remains at 1.191 m.

| y station | Early upper z | Revised upper z |
|---:|---:|---:|
| −5.20 | .720 | .700 |
| −4.45 | .770 | .714 |
| −3.55 | .922 | .822 |
| −2.65 | 1.080 | .984 |
| −1.58 | 1.191 | 1.191 |

The fin stations above z = 1.45 m were stretched vertically by about 1.073 around that height. The crown moved from 3.151 to 3.275 m. The fin camera retains its .129 m clearance and the moving surface now uses the revised tip.

For the comparison below, every camera excludes the upper aft deck and fin crown from its objective. The initial five photos informed the choice of dimensions. The last three were annotated after those dimensions were fixed. RMS pools all indicated image-coordinate errors at original resolution. These are correlated measurements with different magnifications.

| Photo | Early RMS px | Revised RMS px |
|---|---:|---:|
| WN334 side | 8.58 | 2.15 |
| VW885 | 5.76 | 1.48 |
| VZ796 | 11.34 | 6.04 |
| VZ753 | 6.44 | 2.01 |
| VZ757 | 9.59 | 4.05 |
| **Initial 33 cuts** | **8.49** | **3.50** |
| VZ749 | 5.43 | 1.38 |
| VZ751 | 8.14 | 1.73 |
| VW870 | 11.10 | 5.40 |
| **Additional 21 cuts** | **8.54** | **3.37** |

The earlier stations reconstructed on the later triangle mesh give 8.58 → 3.50 px initially and 8.69 → 3.34 px on the additional set. The exact original mesh streams are local scratch files. The reconstruction option makes the test repeatable from the revised build alone.

| Camera assumption | Initial 33, early → revised px | Additional 21, early → revised px |
|---|---:|---:|
| Perspective, square pixels | 8.49 → 3.50 | 8.54 → 3.37 |
| Vertical scale .98 | 8.67 → 3.80 | 8.41 → 3.03 |
| Vertical scale 1.02 | 8.71 → 4.04 | 9.01 → 4.29 |
| Fixed 40 m | 8.21 → 3.65 | 8.33 → 3.47 |
| Orthographic limit | 10.13 → 8.01 | 8.02 → 4.91 |

The aft ridge correction is the more robust of the two. For instance, in VZ796 the fin tip alone is .44 px low at fixed 40 m and 7.58 px high after the correction. With the fitted perspective it goes from 16.26 px low to 8.88 px low. At the orthographic limit the total error for VZ753 and VZ751 increases. The nominal conditions improve all eight tested views. Residuals are too camera-dependent to justify further fin scaling.

### Registration quality and the remaining mismatch

The normal `survey.py` registration includes the revised aft body in calibration. Its separate excluded observations cover features such as the forward slope of the fin, cockpit, exhaust rim and auxiliary fins. These numbers measure different regions from the preceding test.

| Scan | Calibration points | RMS px | Excluded points | RMS px |
|---|---:|---:|---:|---:|
| WN334 side | 62 | 2.64 | 22 | 6.95 |
| WN334 belly | 47 | 2.58 | 15 | 5.35 |
| VW885 | 39 | 4.92 | 14 | 2.32 |
| VZ796 | 40 | 3.13 | 24 | 6.04 |
| VZ753 | 41 | 3.22 | 17 | 5.39 |
| VZ757 | 36 | 3.33 | 15 | 4.42 |
| VZ749 | 37 | 2.07 | 17 | 9.59 |
| VZ751 | 41 | 3.19 | 17 | 4.75 |
| VW870 | 40 | 3.81 | 8 | 8.14 |
| Mk4-tanks | 54 | 1.68 | 2 | 1.44 |
| VZ762 | 42 | 2.89 | 4 | 3.52 |
| Deck132 | 39 | 3.28 | 3 | 5.23 |
| VZ782 | 43 | 2.47 | 3 | 5.48 |
| VZ749-deck | 38 | 3.87 | 3 | 6.57 |
| **Pooled** | **599** | **3.12** | **164** | **6.08** |

Two cuts near the VZ762 spinner tip miss and use nearest projected edges. The large VZ749 residual includes two finlet measurements off by about 20–22 px. Pale faces can disappear against the larger vertical tail. The VZ753 finlet is within 6 px in all directions. WN334 shows why these errors need caution. Its first 40-point fit placed the camera 14.7 m away, with 20.86 px RMS on the excluded marks. Adding the aft tailplane extreme and visible wing and tail contours gives 24.7 m and 6.95 px on the same marks. Both fits have less than 3 px calibration RMS. More well-separated fore and aft views or a known focal length would be needed to justify moving the small fins. The single largest excluded residual on this build is about 22 px at the VZ796 exhaust rim and is sensitive to whether the surrounding fairing is included.

### Geometry of the markings

The original wing circle was centred at (|x|, y) = (5.31, .094) m with radius .6096 m on both faces. The fitted upper and lower surfaces differ. The measurements below use the values integrated into `wingPaint`. Different angles over the same aircraft are useful consistency tests but are statistically correlated.

| Feature | Revised centre and radius, m | First measurements, RMS px | Additional measurements, RMS px |
|---|---|---:|---:|
| Underside dark edge | 4.76, .118, .396 | 19.29 → 3.65 | 19.12 → 1.68 |
| Upper white edge | 4.32, −.111, .435 outer | 24.57 → 2.62 | 35.36 → 5.55 |

The lower fit used both WN334 underside rings, the foreshortened port ring on the side scan and the VZ757 starboard ring. VZ749 was reserved for checking that estimate. The initial result was (4.767, .118, .396) m. After the additional wing and tail contours were added to the WN334 camera and the aircraft was revised, a new fit estimates (4.765, .093, .399) m. The WN334 side image has appreciably weaker spanwise constraints than its underside view. The upper estimate uses both wings of the tank-equipped aircraft and one VZ762 wing. The deck photos of 132 and VZ782 were excluded from that fit. Individual estimates of upper radius range from .39 to .45 m. These values describe photographic placement at plausible scale. They cannot establish an official paint specification.

The original lower serial centred at |x| = 3.62 m with height .52 m would overlap the revised roundel. Inverse projection gives |x| = 3.19 m and .598 m height on 15 identifiable stroke joins of VZ749. The first two visible letters on WN334 independently give 3.26 m and .616 m. The fold at |x| = 2.65 m passes through the painted word. The revised 3.20 m and .60 m with 7.60-unit spacing in `naval.glsl` give 1.15 px per-coordinate RMS for VZ749, compared with 10.13 px for the earlier stroke font and placement. These joins informed the change and are a calibration check.

On the body a 36-inch roundel diameter (.4572 m radius) is consistent with the calibrated image measurements. The original z = .322 m plots too low across the twelve scans. A separate trial at z = .425 m, holding y = −1.78 m and radius fixed, reduces the first ten scans from 6.19 to 3.99 px RMS and two VZ749 views from 7.25 to 5.91 px. The two photographs of 272 disagree on the fore-aft centre by about .24 m, so a longitudinal shift is poorly constrained. Dark and pale versions of the adjacent circular port are both visible across the fleet. Both VZ749 views show a pale area there.

### Numerical and native checks

`check.py` tests scan lines through duplicate endpoints and aligned edges, both sides of two overlapping triangle sheets, missing chart samples, local derivatives and recovery of a synthetic camera after perturbation. For the 104,337-vertex build, 1,042 out of 1,043 partial derivatives had an unchanged winning edge on both sides of the test step. The peak absolute derivative error divided by one plus the magnitude of the centred finite difference was 4 × 10⁻⁷. The excluded case crossed a visibility switch. The worst synthetic reprojection errors over all vertices were 4.55 × 10⁻¹² px on the port view and 3.64 × 10⁻¹⁰ px on the underside. These numbers test numerical consistency. They do not measure photographic fidelity.

Eight runs per method, rotating the order of the four WN334 port camera solves, gave the wall times below. The machine was a Ryzen 7 7840HS, pinned to logical CPU 14, one BLAS thread, `g++ -O3 -ffp-contract=off`. All methods used the same residuals, initial conditions, loss and stopping rules. The timing includes selecting the vertices for projection. It excludes mesh loading, edge deduplication and the optional GPU frame. Tail statistics are descriptive on this small sample with other cores busy.

| Camera derivatives | Median ms | p95 ms | Maximum ms |
|---|---:|---:|---:|
| Active edge, eligible vertices | 40.21 | 43.08 | 43.45 |
| Active edge, all vertices | 71.38 | 75.82 | 76.14 |
| Two-point finite difference, eligible vertices | 210.27 | 245.05 | 247.22 |
| Two-point finite difference, all vertices | 451.47 | 494.92 | 501.08 |

The subset contains 16,754 of 104,337 vertices in this view. The camera projection reads 402,096 bytes of packed double coordinates per evaluation instead of 2,504,088. The projected coordinates are scattered into a reusable buffer at their original indices. Once projected, at most 124 endpoints enter the active derivative for 62 cuts. A forward difference evaluates the seven additional camera projections. Selecting only eligible vertices gave byte-identical text results for all 14 photo reports, the sensitivity tests and the marking checks.

The mesh stream occupied 3,541,328 bytes, of which 1,669,392 bytes were vertex quartets and 1,871,928 bytes were triangle indices. A complete `check.py --timing 8` process peaked at 100,340 KiB RSS including Python, SciPy, NumPy and work arrays. There is no game-side survey allocation, readback, runtime solve or asset. Production changes to loft station coordinates and marking placement are shared across cameras. This test makes no frame-rate claim about unrelated renderer changes.

A repeat after the build grew to 113,227 vertices retained 3.12 px RMS on the 599 registration points and 6.08 px on the 164 excluded points. The mask now includes the painted aft fairing and bow as well as the transparent canopy. The reconstructed aft geometry checks remain 8.58 → 3.50 and 8.69 → 3.34 px on this later build.

The registered inspection frames used the RTX 4060 Laptop GPU and the native Vulkan renderer under `tools/validate`. The table records the actual camera inputs to those frames, with standard rendering and off-centre lens. Later edits to the canopy and details can change a refit slightly. No validation messages were emitted. Terrain in the game frames is adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

| Render | Range m | Vertical field of view | Worst CPU lens discrepancy px |
|---|---:|---:|---:|
| VZ749 | 22.47 | 40.773° | .0000564 |
| WN334 belly | 31.05 | 23.284° | .0000259 |
| Mk4-tanks | 127.71 | 6.049° | .0000807 |
| VZ762 | 52.41 | 13.282° | .0000619 |
| WN334 side | 24.56 | 12.950° | .0000743 |

These are lens checks before rasterization. The game uses one clean, in-flight S.4. The archives include different aircraft, tanks, gear, equipment, folded or deflected surfaces and other aircraft in formation. A pixelwise colour loss across entire frames would confound those differences with the local geometry being measured.
