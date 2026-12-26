# Wyvern S.4 instrument panel

The clearest reference I found is the **July 1953 Pilot's Notes, Part VI, Fig. 2**, a photograph with instrument keys on the facing page. It supports a six-instrument blind flying panel, two angled banks and a separate ledge. The three fuel gauges, two types of height warning, combined aileron and rudder trim and triple pneumatic gauge distinguish this installation. This directory contains measurements and offline checks. The original geometry and working displays live in the cockpit implementation. The scans stay out of the game and repository. No runtime linkage, draw calls or texture uploads come from these checks.

## References and observations

* [A.P.4272C, first edition, Part VI](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed1/ap4272c-pn-ed1-p6.pdf) has port, front and starboard photographs. Use the embedded JPEG on PDF page 2. Compare the keys and photographs in [January 1955, second edition, Part VI](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p6.pdf), especially PDF page 4. The front photograph is the same exposure in both editions. [Royal Aeronautical Society library record](https://raes.soutron.net/Portal/Default/en-GB/RecordView/Index/53896).
* [Part I](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf), especially §§2–8, 12–18, 22–30, 38, 48, 51–52, and [Part II §66](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p2.pdf) provide indicator functions and units. [RAF Historical Society Journal 37, p.40](https://www.rafmuseum.org.uk/documents/Research/RAF-Historical-Society-Journals/Journal-37-Seminar-Flight%20Safety.pdf) corroborates the six-instrument arrangement.

| Area | Identifying details |
|---|---|
| Centre | Airspeed in knots, artificial horizon, climb/descent in ft/min across the top. Below are a smaller pressure altimeter in feet, Mk.4B compass indicator and turn/slip. The small item between airspeed and altitude is a compass inverter flag. |
| Port | Mach over radio height (#32 in 1955), contacting altimeter to its left (#31). Combined trim (#25), inner flaps (#26), hook lamp (#27) and undercarriage indicator (#28) outboard. |
| Starboard | Turbine rpm and jet pipe temperature in °C above torque pressure (#36) and fuel distributor pressure (#37). The former reads lb/in². The Notes give 7,800 rpm and 530°C as continuous references. An oil temperature fan scale is visible. The dark lower instrument's identification as oil pressure is tentative. |
| Lower starboard | Fuselage, inner and outer wing fuel indications (#42) in Imperial gallons. The original capacities were 278, 58 and 190. Later twin-generator aircraft lose 10 from the fuselage figure. A white magnetic flag (#45) signals low fuselage fuel. Triple air pressure (#44) shows supply and both brakes in lb/in². Oxygen is #43. |
| Coaming and frame | Three radio height lamps (#33) on the left. Green contact-height warning (#34) and red generator warning (#35) on the right. E2a standby compass on the starboard frame. |

### Dimensions and angles

[Smiths D.M.4 appendix 1 sheet C](https://scottbouch.com/rtfm/manufacturer/smiths-kh/manuals/dm/dm4.pdf) gives a period 4,000 ft/min unit with 82.55 mm square flange, 80.16 mm cutout, 69.85 mm window and four fasteners on an 88.90 mm pitch circle. [D.M.1 sheet A](https://scottbouch.com/rtfm/manufacturer/smiths-kh/manuals/dm/dm1.pdf) gives 82.80 mm for a related airspeed case. These are size references only. The corresponding 42 mm radius model has an 82.66 mm flange, 68.88 mm window and 31.71 mm bolt offsets against 31.43 mm estimated.

`scales.csv` records 56 approximate anchors. Angles increase clockwise from up, unwrapped across revolutions. Its evidence column separates direct observations from reference faces. These are visual estimates for a game. No factory calibration or exact part identification is implied.

* The Wyvern airspeed spiral runs from 60 through 350 on the outside and 400 through 600 inside. The [6A/4399](https://www.spitfirespares.com/Website%20Products%20426/ASI%2043a%20Large.jpg) and [6A/3147](https://www.spitfirespares.com/Website%20Products%20426/ASI%2048a%20Large.jpg) illustrate the family. Their spacing differs. I read the Wyvern face directly. `readscale.py` checks angular brightness peaks in narrow annuli with compression and shear estimated by eye. Numerals, pointers and glare also produce peaks.
* A.P.129 Vol.1 Part 2 covers the [Mk.1A* Mach dial, Fig.2](https://scottbouch.com/rtfm/uk/sequential/ap/129/v1/ap129-v1-p2-s2-c4.pdf), [linear climb indicators](https://scottbouch.com/rtfm/uk/sequential/ap/129/v1/ap129-v1-p2-s2-c3.pdf), [altimeters](https://scottbouch.com/rtfm/uk/sequential/ap/129/v1/ap129-v1-p2-s2-c2.pdf) and [turn/slip instrument](https://scottbouch.com/rtfm/uk/sequential/ap/129/v1/ap129-v1-p2-s1-c2.pdf). Climb zero points left. The upper pendulum reads slip and lower pointer reads rate of turn, with rate one equivalent to 3°/s. Compare [surviving instruments](https://www.raf-surplus.co.uk/blind-flying-panels-and-instruments.php) and a [turn/slip face](https://www.spitfirespares.com/Website%20Products/Website%20products%20873/slip00.jpg).
* [A.Y.F. radio altimeter](https://scottbouch.com/rtfm/uk/sequential/ap/129/v1/ap129-v1-p2-s5-c4.pdf) has 400 and 4,000 foot ranges. Opposing knob positions resemble [ID-14](https://aeroantique.com/cdn/shop/products/DSCN7746_1024x1024.JPG?v=1489965882) and [APN-1 Figs.1, 25](https://www.blunham.com/Radar/SignalsMuseum/PDFs/MiscOther/RadioAltimeterAPN-1.pdf). Prefer the British diagram for amber, green, red from above. Other comparisons include [24 V oil temperature](https://www.spitfirespares.com/Website%20Products/Website%20products%20658/oil1.jpg), [tailwheel undercarriage display](https://www.spitfirespares.com/Website%20Products/Website%20products%20741/under1.jpg) and [electrical indicators](https://scottbouch.com/rtfm/uk/sequential/ap/129/v1/ap129-v1-p2-s6-c1.pdf).

## Measurements

`landmarks.csv` records 45 manual centres and approximate outer half-extents in the 2130 × 1076 JPEG, origin top left, x right and y down. Key numbers vary between editions. Blank entries mean no numbered key. The 1953 oxygen key, 49, comes from Fig. 3. Use the 1955 Fig. 2 key, 43, to locate it on the forward view. `layout.csv` expresses these as fractions of the photograph bounded by (70,105) and (1052,941). Only the centre panel gets approximate metric offsets from the horizon, using the Smiths references. The local scale is 0.984 mm/px across and 1.103 down. I independently read 43 points in the second print (`reprint.csv`). An affine alignment refitted with each test point omitted gave 2.76 px median, 5.39 px 90th percentile and 10.06 px maximum error on that print. This measures reading and printing consistency.

`project.py` projects each circular bezel to the exact bounding rectangle of its perspective ellipse. The centre of that ellipse can differ from the projection of the 3D centre. See [Jiang et al.](https://arxiv.org/abs/2511.06611) and [Song et al., CVPR 2024](https://openaccess.thecvf.com/content/CVPR2024/papers/Song_Unbiased_Estimator_for_Distorted_Conics_in_Camera_Calibration_CVPR_2024_paper.pdf) on calibration bias. Here a pinhole approximation suffices. For each image axis with camera coordinate a, depth d, rim radius R and normal components n, the extreme slopes t satisfy

    (a − t d)² = R² [1 + t² − (nₐ − t n_d)²].

The analytic result agreed with 4,096 samples per rim within 0.000009 px. This tests the math only. A robust fit using centres and radii of the six central gauges fixes the eye at (0, −0.170, 1.520) m and principal point at the photograph midpoint. It estimated heading −0.832°, pitch −36.367°, roll −0.036° and focal length 824 px. The median centre error was 4.66 px, or 7.48 px with each central gauge omitted in turn. Twelve side gauges were excluded from the camera fit and used for geometry assessment. The separate ledge, double trim aperture, tentative oil pressure and clipped outer fuel gauge are reported separately.

| Quantity | Photo | Initial model | Revised model |
|---|---:|---:|---:|
| Side centre error, median px | — | 78.60 | 46.38 |
| Side centre error, max px | — | 182.35 | 75.46 |
| Radio height to flap slope, Δy/Δx | −0.223 | −1.050 | −0.295 |
| Torque to oil temperature slope | 0.167 | 1.111 | 0.331 |
| Fuselage to outer fuel slope | 0.169 | 1.045 | 0.287 |

The chief discrepancy was the downward sweep of the side banks toward the pilot. The revised 3D mount raises the sheet and fixtures together by `0.50 × max(0, x − 0.040)` metres, x measured outboard from each hinge, with upright dials. The 58° yaw, 11° inclination and centre pivot remain fixed. Thinner backing and 6 mm less half-width on the centre sheet resolve contacts. A 0.55 slope intersected the shell. Lowering and moving the assembly aft by 70 and 55 mm with 54° yaw reached 43.18 px side median but opened a 42 mm coaming gap. Shallower yaw also risked frame or glass overlap.

The archive lens, cropping, page curvature and camera position are unknown. Three camera positions crossed with five principal-point offsets produced up to 55 px variation in a side coordinate. The remaining horizontal compression is significant. Approximate outer bow half-widths of 0.38, 0.44 and 0.40 m from [Air International](https://aviadejavu.ru/Images6/AN/AN97-1/33-2.jpg), [Air Enthusiast](https://aviadejavu.ru/Images6/AE/AE98-3/51-2.jpg) and a [third plan](https://maquettes-missiles.blogspot.com/2017/03/le-westland-wyvern.html) give little reason to widen the cabin based on a single photograph. The estimates use 24/420, 42/647 and 54/900 of the 44 ft span respectively, with several pixels of edge uncertainty.

## Lower panels and remaining discrepancies

Projecting the upper edge onto the lower port plate put its shadow across the ignition label. From the left-temple camera 61 of 120 sample points on those eight character quads were hidden. Moving the switch row and both legend rows down 16 mm exposed them, leaving 15.45 mm minimum fixture clearance to the upper bank. Shifting the hook label 3 mm inboard cleared a separate bezel overlap.

On the opposite shelf the original pneumatic and oxygen centres lay 107.56 and 126.91 px from the reference. Reconstructing the sightlines on the model shelf suggested an impractical 100 mm outward and 60 mm upward move through the upper bank. Testing the lower components together preserved the ordering of fuel warning, pneumatics, vent and oxygen. An outboard vent could hide part of the oxygen dial. Moving it between the gauges as in Fig. 2 permitted centre shifts of (+60,0) and (+68,−7) mm with 4.38 mm minimum upper clearance. Residuals are 72.93 and 85.92 px. The oxygen gauge remains the largest measured dial discrepancy. The inner wing fuel gauge is the largest of the twelve higher-confidence side gauges at 75.46 px. The best new evidence would be an independent oblique S.4 photograph with a known camera or a dimensioned cockpit section. The [control study](../controls/README.md) separately reports the substantial difference in photographed grip and pedal height.

## Reproducing the checks

Run from the repository root with a C++20 compiler, the engine headers and Vulkan SDK headers, Python, NumPy and SciPy. Omit the queue wrapper outside the shared workstation.

```sh
env FLY_JOB=cpu .cache/reserved research/cockpitmatch/check
```

The check regenerates and compares `layout.csv`, checks 36 angular anchors against `shaders/cockpit_scales.inc`, and writes `observed.csv`, `glasses.csv`, `panned.csv`, `errors.csv` and `clearance.csv` under `.cache/cockpitmatch/`. The optional read-only peak check needs Pillow and the linked source files locally. With the first edition saved as `early.pdf` and the ID-14 photo as `ID14.jpg` under that directory, use

```sh
out=.cache/cockpitmatch
pdfimages -j "$out/early.pdf" "$out/early"
python3 -B research/cockpitmatch/readscale.py "$out/early-001.jpg" --radio "$out/ID14.jpg"
```

`measure.cpp` uses production meshes for the instrument panel, framing, seat, controls, sights and seated body. Transparent glass and the pilot's head are omitted. Two-sided rays test the fixed central eye and the glasses camera at (−0.069, −0.149, 1.539) m. A third pass iteratively aims the live `eyewear::view` at each dial or character, accounting for displacement of the lens when the head turns. Each of the 23 dials gets a centre test plus 32 points at each of 50% and 79% glass radius. The E2a uses rectangular contours at the same fractions. Each forward-panel label character gets a 3 × 5 grid, including its transparent margins. These tests establish geometric sightlines with neutral controls. Simultaneous visibility within the field of view, optical resolution, contrast and reflection require separate rendering checks.

`clearance.cpp` checks the three banks including ledges against adjacent assemblies, excluding the nose cooling unit. `triangles.hpp` prunes candidate triangle pairs with a longest-axis bounding volume hierarchy and tests edge piercings, edge distances and projected vertex distances. Lining and coaming contacts on the backing sheets are expected. Contact counts refer to triangle pairs. Moving parts use a CPU reconstruction of the rig in `shaders/aviator_motion.glsl` and `shaders/cockpit_motion.glsl`. Recheck its constants if the bind pose changes. Tests sample 25 combinations of stick pitch and roll, five rudder settings and five throttle settings. They do not prove continuous clearance or measure collisions between other assemblies.

### Measurements after integration

Both static eyes and the panned test cleared all 1,472 dial contour points and 65 E2a samples per pass. Twenty-two of 23 round display centres are unobstructed. The undercarriage indicator has its selector knob at centre. None of the 1,935 forward legend probes per pass were blocked. No external fixtures intersected the tested panel banks. Lining and coaming joined the backing sheets at 104 and 41 triangle pairs respectively.

| Nearest panel gap | mm |
|---|---:|
| Fuselage shell | 11.192 |
| Glazing | 16.030 |
| Hood framing | 5.955 |
| Centre sheet to side bank | 0.649 |
| Pilot legs | 101.444 |
| Stick arm | 192.434 |
| Throttle arm | 111.726 |
| Stick | 200.017 |
| Throttle | 131.825 |

These distances describe the mesh at measurement time. The precision shown helps reproduce changes between builds. Historical evidence does not establish submillimetre tolerances.

One complete offline run on the shared Ryzen 7 7840HS took 15.58 s wall time including compilation, 14.40 s user CPU, 1.17 s system CPU and 174,860 KiB peak resident memory, measured by `/usr/bin/time -v` inside the CPU queue. Build caching and machine load affect that time. The audit incurs zero frame work and uses no GPU resources.
