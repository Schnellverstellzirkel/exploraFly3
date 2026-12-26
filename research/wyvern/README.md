# Westland Wyvern S.4

This is an original free-flight game aircraft. Physical dimensions and selected operating points come from published references. The detailed contours, paint wear, coefficients and stability aids are game approximations. No aircraft mesh, artwork or behaviour from another game is used. Do not use the game as flight instruction or performance data.

## 1. Which airframe?

[British Aircraft’s S.4 data](https://www.britishaircraft.co.uk/aircraft/westland/wyvern/566/) and [Dynavector’s historical notes](https://www.dynavector.co.jp/airmodel/english/e_s_4.html) agree on the span, overall length, loaded weight and sea-level maximum speed. The surviving museum TF.1 has a different nose and powerplant. The model uses the production turboprop. The [photographs, section drawing and three-view collected on Maquettes-Missiles](https://maquettes-missiles.blogspot.com/2017/03/le-westland-wyvern.html) inform the silhouette. Model coordinates are in metres from a datum near the wing, positive right, forward and up.

| Quantity | Value used | Interpretation |
|---|---:|---|
| Wingspan | 13.4112 m | 44 ft |
| Length | 12.8778 m | 42 ft 3 in |
| Planform | 32.98058 m² | 355 ft² |
| Mass | 9,616.16 kg | 21,200 lb using the SI conversion |
| Propeller diameter | 3.9624 m | 13 ft for each of two coaxial four-blade rotors |
| Sea-level speed | 171.216 m/s | Calibration target of 383 mph |
| Clean stall | 59.16 m/s | Approx. 115 knots, flaps up, loaded |

The [Pilot's Notes, A.P. 4272C-P.N., Part III](https://www.scribd.com/document/649634498/Westland-Wyvern-Pilot-s-Manual) provide a useful clean stall constraint. The scanned table has imperfect OCR. The game treats the value as approximate and neglects instrument error and position correction.

## 2. Can the surface and flight model agree on a wing?

The initial loft interpolates cross-sections with shape-preserving Hermite slopes, following the [PCHIP method](https://docs.scipy.org/doc/scipy/reference/generated/scipy.interpolate.PchipInterpolator.html). Each wing station uses a modified [NACA four-digit thickness distribution](https://www.pdas.com/naca456thick4.html) with the final coefficient changed for closure, parabolic camber, incidence and twist. This is a geometric fit. The exact S.4 airfoil and distributed washout remain unverified.

Thin-airfoil theory integrates the mean-line slope under the substitution x/c = (1 − cos θ)/2. With the loft’s 4m x(1−x) camber law, the local zero-lift offset is −2m radians relative to the chord. See [Georgia Tech’s derivation](https://sankar.gatech.edu/sites/default/files/Thin_Airfoil_Theory.pdf). Integrating the incidence and camber offsets with local chord weights gives −3.58689° relative to the fuselage. This measurement is independent of the simulation constant, and `tests/foil.cpp` will fail if the two drift apart. The same quadrature gives 32.97628 m², within 0.014% of the target.

The attached curve uses finite-wing lift slope 4.34965/rad, fitted efficiency 0.825 and [induced drag proportional to lift squared](https://www1.grc.nasa.gov/beginners-guide-to-aeronautics/drag-coefficient/). The zero-lift drag 0.02938501 closes the full-power balance at 383 mph. Static peak lift 1.3337 sets the 115 knot stall. Both points are fits. In reverse flow the separated force depends on actual wind direction so both sides of ±π join continuously. The lag of 4.24 mean-chord transit times follows [Ayancik and Mulleners on dynamic stall](https://www.cambridge.org/core/journals/journal-of-fluid-mechanics/article/all-you-need-is-time-to-generalise-the-gomankhrabrov-dynamic-stall-model/5DAFFF508F0811B159C53499531D1BDB). Here it drives one aggregate separation fraction. A linear-in-time target cuts hysteresis integral error from 0.001506 to 0.0000225 in the 65 m/s sinusoidal test. The energy-preserving lift rotation, moving-frame rates and separated-flow solver build on [the initial engine studies](../engine/README.md). Their earlier fictional glider numbers do not describe the S.4.

## 3. How does thrust build?

[The NACA altitude tests of an early Python, RM E51I14](https://ntrs.nasa.gov/citations/19930086856), describe the annular inlet, axial compressor, annular arrangement of eleven combustion chambers, planetary reduction, coaxial rotors and governor. The production [S.4 Pilot's Notes, Part I §§8–9](https://www.scribd.com/document/646343033/Wyvern-s4-Small) describe a different operating schedule. The game holds 7,800 engine rpm in flight and transitions to 8,000 at maximum power. The propeller shaft reduction of 6.5 is an estimate. Flight idle in glide mode gives zero net thrust while maintaining governed rotation. There is no shutdown or feather command.

Dynavector gives 3,670 shaft hp and 1,180 lbf residual jet thrust. A single [actuator disk](https://www.nasa.gov/aeronautics/aeronautics-stem/bga/propeller-analysis/) represents the pair since both sweep the same area. Delivered power includes an assumed factor of 0.84 and a density lapse. At airspeed v, induced velocity u satisfies P = 2ρA u(v+u)². Disk thrust is 2ρA u(v+u). Adding residual thrust as a separate term avoids counting the jet twice. This model stays finite at rest. The inverse solves directly for u from the sum of jet and disk thrust, then recovers fractional power for the trim controller. The first-order power response uses 1.1 s increasing and 0.55 s decreasing time constants. The useful check on the transient is the order of magnitude of the NACA acceleration tests. These constants, pitch schedule and throttle mapping are estimates.

The computed static thrust is 59.50 kN. Over 474,390 density, speed and power combinations the worst fractional work residual is 3.6 × 10⁻¹⁵, thrust balance residual 2 × 10⁻¹¹ N, and inverse error 2.4 × 10⁻¹⁵. A full-power run from 125 m/s reaches 99% power in 4.46 s and 171.203 m/s after 300 s at sea level. Wrapped prop phase integrates trapezoidal RPM. Accumulated error against unwrapped turns is below 10⁻⁷ turn across that run.

## 4. What does neutral stick mean?

Powered trim holds 125 m/s when energy permits, with a throttle override and airbrakes. The assisted controller transports the last commanded flight path through bank and power changes. It releases that correction under direct pitch command, near vertical, during glide and when slow. This removes a measured 0.78 m/s persistent sink after a 600 ms bank input while preserving climb and dive control. A separate level command recovers toward wings level. Full stick can enter separated flow and neutral unloads the wing when dynamic pressure falls. Pitch, yaw and roll are assisted rate commands. There is no measured inertia tensor or certification of the moment derivatives, and no modelling of engine failure, structural damage or exact compressibility limits.

For glide the optimum speed drops as density rises. Including dV/dt ≈ V² sin(γ)/(2H), with an approximate 10 km density scale height, reduced the final speed error after 160 s descending from 3,500 m from over 1 m/s to 0.03 m/s. A separate energy test checks every tick in that descent.

| Probe | Result on the development machine |
|---|---|
| 240 Hz steady circles at +30°, −45°, +60°, −120° | Under 1 mm path error for each run |
| Full roll input | 52.4°/s at 83 ms, 60.34° bank from a 600 ms tap, 0.94 m total settled height loss |
| Glide | 95.42 m/s vs local optimum 95.39, sink 8.27 m/s, L/D 10.966 |
| Stall and recovery | 56.9% separation at 18.68° incidence, below 0.01% after 16 s under level assist |
| Loop from 171 m/s | Full inversion, 816 m gain at the top, 0.009 m/s residual climb after recovery |
| 60 s gust replay | Identical position, velocity, orientation, engine power and phase at 37 and 239 presentation Hz |
| Simulation CPU | About 0.7–1.7 µs/tick including scripted inputs on logical CPU 15, with competing jobs |

The 240 Hz solver follows a prescribed wind vector. A full spatial flow solution, independently moving control linkages and pilot workload are outside these tests.

## 5. Reproduce the checks

```sh
make BUILD=build-plane build-plane/{wing,separation,controls,rates,trim,turn,forces,propulsion,handling,foil,loft,wyvern}.ok
```

All figures describe deterministic in-game tests or local timings. Absolute flight measurements require real data at matched weight, temperature and configuration.

## 6. Do the two aircraft draws fetch over PCIe?

The initial model had 31,368 vertices and 54,986 non-degenerate triangles. Both self-shadow and colour read from mapped, host-cached buffers. For immutable data the [Vulkan allocation guide](https://github.com/KhronosGroup/Vulkan-Guide/blob/main/chapters/memory_allocation.adoc) recommends staging on discrete devices. The aircraft now shares one device-local allocation between a storage range and a trailing index range. One startup transfer and a [transfer-to-index/vertex-shader read dependency](https://docs.vulkan.org/guide/latest/synchronization_examples.html) cover both passes. Per-frame animation stays in push constants and vertex transforms. A byte comparison found identical PNGs before and after the change. The original metal shader follows the [Filament material model](https://google.github.io/filament/main/filament.html) for GGX with height-correlated Smith visibility and Schlick Fresnel, with simplified sky and ground radiance.

| Original geometry, 1920 × 1080 chase, RTX 4060 Laptop | Median shadow | Median colour | Sum of medians |
|---|---:|---:|---:|
| Host-cached | 0.1925 ms | 0.2273 ms | 0.4198 ms |
| Device-local | 0.0272 ms | 0.0543 ms | 0.0815 ms |

130 frames after 40 warmups, GPU timestamps via `build-plane/wyvern-shot /tmp/chase.png chase 1 130`. The stage figures include transitions. These are measurements of the first hull, before detailing. The new path also passed Vulkan validation on the Radeon 780M. Terrain in every game capture is adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

## 7. Which visible features distinguish the S.4?

The [formation photograph](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) has no reliable photographer credit in the mirror. The livery study uses the 813 NAS aircraft coded 272, serial VZ749. [The Air-Britain and Aeroplane photographs indexed here](https://aviadejavu.ru/Site/Crafts/Craft20546.htm) identify the airframe. It wore several schemes. The chosen treatment follows the photographed formation with its simple tail, white spinner nose, dark rear rotor and large aft Royal Navy legend. Dimensions of details are estimates from several oblique photographs and the 1997 Mike Badrocke cutaway reproduced in the [Air International scan](https://aviadejavu.ru/Site/Arts/Art62350.htm). Livery and geometry are drawn in code, with no external artwork or photographs in the renderer.

The [BS 381C digital chart](https://www.clubhyper.com/images/Digital%20BS381C%20Colour%20Chart.pdf) supplies the initial reflectance colour estimates. Its sRGB values for 640 Extra Dark Sea Grey and 210 Sky are converted to linear RGB. They are approximations to chart swatches. The [Type D roundel reference](https://www.ipmsottawa.com/files/RAF_Roundels_1939-1945.pdf) gives the post-war concentric 1, 2 and 3 diameter proportions. The airframe’s dorsal paint boundary follows an elliptical-height chart on the loft so it narrows continuously with the rear fuselage. The two Python outlets use conformal fairings, full rolled metal lips and recessed darkened ducts. The underlying body remains closed behind them, approximating the depth of the pipe. An initially visible singularity at the centre of each cap exposed a scale-dependent fallback in the mesh derivative normal. Dividing by the derivative step before testing singularity fixed the general case. A 3 m to 3 mm ellipsoid test now checks the analytic surface normals at all three scales with a minimum dot product of 0.99999997.

## 8. Can one lettering representation work on a distant wing and inside the cockpit?

The reference [carrier-deck photograph of 270](https://i.postimg.cc/CMW05D7k/2--RARE--Original--Royal--Navy--Photo--Westland--Wyvern.jpg) shows angular black aircraft figures, while the [folded-wing photographs](https://i.postimg.cc/Vs3qH0kP/2-RARE-Original-Royal-Navy-Photo-Westland-Wyvern.jpg) locate serials relative to the roundel. A single procedural alphabet supports these markings and small instrument labels. [Green’s distance field method](https://advances.realtimerendering.com/s2007/Green-Improved_Alpha-Tested_Magnification_for_Vector_Textures_and_Special_Effects%28Siggraph07%20Course%20Notes%29.pdf), [Chlumský et al. on multi-channel corners](https://onlinelibrary.wiley.com/doi/10.1111/cgf.13265) and [Lengyel's recent Slug retrospective](https://terathon.com/blog/decade-slug.html) motivate separate treatment of outline quality and footprint. Here all glyphs share a simple centreline representation. One byte encodes unsigned distance to that centreline. Three further bytes store coverages for three pen widths. The close view thresholds distance with pixel-scale filtering, and the distant view interpolates preintegrated area. Both come from one trilinear texture operation. This choice trades exact sharp mitres and arbitrary curves for predictable fetch and shader cost on small engraved or stencilled characters.

The four 512² through 64² RGBA8 levels total 1,392,640 bytes. Generation measured 3.41 ms once on the CPU. Per-tile mean normal-weight coverage deviated by at most 0.00086 across the chain, and the three weights remain monotonically ordered at every texel. `tests/lettering.cpp` also rejects missing digits, capitals or contaminated blank space.

## 9. Where could a camera physically sit?

The following are proposed camera placements relative to the actual model, in body metres. No historical S.4 camera installation is implied. The aircraft axes are right, forward and up. [The photographed folded aircraft](https://commons.wikimedia.org/wiki/File:Westland_Wyvern_S.4_VZ765_%27181%27_Stretton_25.06.55_edited-2.jpg) and cutaway show why a fin, an outboard wing skin and the cockpit have very different near-field occluders. `tests/mounts.cpp` evaluates the closest point of every mesh triangle, tests that even the far corner of a 92° × 60.44° near plane fits, and traces the centre ray against opaque surfaces excluding spinning blades. The camera moves rigidly with the airframe. These are geometric sightlines. No claim is made for structural feasibility or airworthiness.

| View | Local position, m | Yaw / pitch | Near | Closest surface, 110,937-vertex build |
|---|---|---|---:|---:|
| Fin | 0, −5.75, 3.404 | 0° / −12° | 45 mm | 138 mm |
| Port | −5.88, 0.18, 0.035 | 90° / 8° | 35 mm | 243 mm |
| Cockpit | 0, −0.17, 1.52 | 0° / −6.5° | 35 mm | 67 mm |

Run `build-plane/wyvern-shot /tmp/fin.png fin`, or substitute `port`, `eye`, `portrait`, `profile`, `formation`, `mark`, `pipe`, `fold`, `pilot`, `plan`, `belly`, `tail`, `inside` or `gauges`. The 719 × 1280 portrait aims to reproduce the viewing angle of the supplied glider photograph with an actual Wyvern nose and canopy. The optional scale, timed frame count, world position, orientation and sun heading/elevation are positional arguments in that order. The views exercise the regular renderer. No screenshot is sampled as game content.


## 10. Building rigid, closed flying controls

The [production Pilot’s Notes, A.P. 4272C-P.N. §§19, 22 and 26–28](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf#page=8) describe torsion-bar spring tabs, two outer flap panels and a later additional pair of brake panels on the inner wing. [Badrocke’s cutaway](https://aviadejavu.ru/Site/Arts/Art62350.htm) items 43–49, 99–110 and 140–149 show the relationship between the split brake and the landing flap. This early VZ749 model deploys the lower half of each outer brake with the upper plate. The later additional inner installation is omitted. The game has no separate landing configuration.

[OpenVSP’s 2026 detached conformals](https://groups.google.com/g/openvsp/c/u8fO3PhP_LQ) and [Bogatyrev’s control surface study](https://www.icas.org/icas_archive/ICAS2020/data/papers/ICAS2020_0784_paper.pdf) suggest keeping the neutral aerofoil source and hinge transform separate. Each interval of the analytic wing, fin or stabilizer has a common profile at the shared boundary. Ahead of a pin the stationary skin ends in a concave shroud. Behind it the moving skin has a round nose and two closing ribs. A cap fan uses the exact diameter of each rib to avoid T junctions. The moving surface is a closed mesh even at zero incidence. Sky visibility rotates with the control. For the split brake the [aircraft lighting study](../aircraftlight/) also bakes the open state because its internal surfaces are occluded when stowed.

Estimated stops, in degrees, are aileron 23 up and 16 down, elevator 24 up and 19 down, rudder ±28, brake upper 97 and lower 63. Stops, span cuts and shroud clearances are visual estimates. These angles have no status as rigging data. The game’s load and rate model determines the aerodynamic response. No hinge torques are solved.

`engine/hinges.inc` supplies the exact same stations to the C++ shell and the GLSL rigid transforms in both the depth and colour passes. Bind-pose material coordinates stay attached. At 10 µm vertex welding tolerance, `tests/hinges.cpp` found 0 unmatched or multiply traversed edges on the 5,004 triangles in the nine shells. Edge length residual in the double precision motion test was 1.33 × 10⁻¹⁵ m. The largest displacement was 0.688 m on the upper brake. Exercise these native camera views with `brakes`, `airfoil`, and `controls`. Four optional numbers after the sun angles override pitch, roll, yaw and brake command.

## 11. What happens when the pilot takes over?

The [handling study](../handling/) isolated a sign reversal when applying full pitch while rolling past knife-edge. A bank-dependent neutral load is still useful at centre stick. Full deflection now interpolates toward the same +5.5 or −3 g command in all attitudes. This is a controller limit. Actual load still depends on speed and separated flow. The level command requests movement through the same damped stick as the pilot, exposing actual control motion to the cockpit and external views. The gain 4ω/27 comes from the repeated root of s(s + ω)² + kω² after compensating the rate lag. With ω = 48 rad/s the 60° bank recovery at 125 m/s reduced the measured peak roll acceleration from 2,955 to 874°/s². Recovery consequently takes longer from low-speed inverted flight.

The power lever indicates the commanded fraction before engine lag. It follows pilot input and cruise trim. At a 200 ms control step the measured lever fraction was 0.846 with shaft output still 0.079. An explicit glide and zero boost seats the closing spring at its indicated 1% detent. Without this, a positive residual as small as a subnormal double kept best-glide trim disabled. The pressure-based dial reading uses the [subsonic pitot-static relations in NACA TN 1605](https://ntrs.nasa.gov/api/citations/19930082253/downloads/19930082253.pdf#page=9) and the existing atmosphere. An unavailable radio-height reading has a separate flag and cannot be mistaken for sea level.

## 12. What changed after fitting real silhouettes?

The [independent survey](../fuselagefit/) projected the mesh into several historical photographs. The 21 held-out fin and deck cuts on VZ749, VZ751 and VW870 improved from 8.54 to 3.19 pixels RMS with a lower aft crown and a taller fin. The crown correction ends ahead of the sliding hood. Fin height is now 3.275 m above the local datum. The [empennage study](../empennage/) separately matched the [WN334 underside photograph](https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg). Measured roundels differ above and below the wing. Fitted upper centre is |x| = 4.32 m, y = −0.111 m and radius 0.435 m. Lower centre is |x| = 4.76 m, y = 0.118 m and radius 0.396 m. Serial paint crosses the fold according to visible seams. These are multi-aircraft estimates, with differences between paint schemes and optical distortions.

## 13. Surface gradients at different scales

[Wang et al.](https://www.microsoft.com/en-us/research/wp-content/uploads/2016/12/Computation-of-rotation-minimizing-frames.pdf) give the double-reflection transport used by the elliptical tubing and canopy sweeps. This avoids arbitrary roll at near-straight samples. The [framing study](../framing/) subsequently replaced the bulging central optical pane with planar armour and a separate casing. Reprojection in a 63-ray centre field found no obstruction. The frame test also measured 0.101 µm maximum plane error after float conversion.

The fuselage chart is longitudinal distance and a scaled local ellipse angle. Wing chart coordinates measure distance to each chord edge. Every seam carries a signed gap distance, position along the run, width and fastener spacing in metres. The code integrates the fractional width of narrow joints and transitions a distant fastener row to the area of its heads per metre. A Gaussian groove is differentiated after broadening with the pixel footprint. [Mikkelsen’s surface-gradient method](https://jcgt.org/published/0009/03/04/) converts the screen derivatives to tangent-plane slopes without storing an extra tangent field. Nearest-seam coordinates can jump at a Voronoi boundary, so each derivative is bounded against the original continuous chart. That removed diagonal highlights crossing otherwise blank panels. [Normal-map filtering research](https://www.jcgt.org/published/0010/02/02/paper-lowres.pdf) motivates separate treatment of resolved normal and unresolved roughness. The present bevel model remains an approximation. [Directional staining](../grime/), [service inscriptions](../stencil/), [lighting transfer](../aircraftlight/), [wing fold](../fold/), [intakes](../cooling/) and [airframe lights](../rigging/) have separate measurements.

A combined 103,647-vertex, 154,213-triangle build before the new canopy and shutter pass measured the following GPU stages on the RTX 4060 Laptop at 1920 × 1080. The sample includes full cockpit geometry, directional visibility and moving surfaces. Figures use 40 warmups and 92 recorded frames at a fixed camera with advancing propeller phase.

| Camera | Shadow median / p95 | Colour median / p95 | Sum of medians |
|---|---:|---:|---:|
| Chase | 0.0491 / 0.0518 ms | 0.1147 / 0.1167 ms | 0.1638 ms |
| Inside | 0.0451 / 0.0483 ms | 0.3717 / 0.3768 ms | 0.4168 ms |

The aircraft cost varies significantly with projected cockpit coverage. These numbers exclude the world, temporal reconstruction, post-processing and presentation.

## 14. Recovering naval marking shapes

The earlier generic line font had a diagonal 2 and round stroke ends. Both conflict with the [carrier-deck 270 close-up](https://i.postimg.cc/CMW05D7k/2--RARE--Original--Royal--Navy--Photo--Westland--Wyvern.jpg) and VZ749 formation view. Twelve original polygonal outlines now occupy unused punctuation cells in the same RGBA atlas. Their red channel stores signed distance to the outline. For each of the other channels, integrate the oriented area of every segment clipped to the texel’s y extent. The primitive of clamp(x, 0, 1) gives the exact remaining x contribution. This is a one-time straight-edge analogue of the coverage ideas used in [Vello](https://github.com/linebender/vello/blob/main/vello_shaders/shader/fine.wgsl). The new sheet still occupies 1,392,640 bytes and generated in 3.97 ms on one run.

The [Vulkan sampling model](https://docs.vulkan.org/spec/latest/chapters/textures.html) linearly reconstructs each mip. With a uniform pixel, the projected covariance is JJᵀ/12. The convolution of a box-filtered mip texel with a linear tent has variance s²/4, averaged over texel phase. The filter chooses a mip scale from the smaller eigenvalue, interpolates in variance and places one, two or four symmetric samples along the larger eigenvector. The aspect ratio is capped at four. A sample near a cell edge may read the next glyph to preserve filtered area. Distant unresolved words converge toward their integrated ink occupancy. Fitting moments does not reproduce an exact parallelogram filter. This limited filter targets distant sloping fuselage labels with the same atlas as the close view.

`make BUILD=build-plane build-plane/naval && tools/validate build-plane/naval` measures 110,592 sample locations at 3, 5, 8, 12, 22 and 44 pixels per character height, with three stretch ratios, five orientations and all three texts. The reference averages a 16 × 16 grid of finest-level outline samples per pixel. It measures filter error on the encoded shape, excluding inaccuracies in the drawing and distance field. The first anisotropic two-probe version improved RMS coverage error from 0.14263 to 0.05279 on the RTX 4060. Allowing four probes on elongated pixels reduced this to 0.03895. Recovering adjacent letters lowered the 3-pixel case’s mean bias from −0.01315 to −0.00113. With neighbouring ink included in both methods, final RMS fell from 0.14092 for maximum-coordinate-width filtering to 0.03734 for the covariance method. These are local comparisons against the project’s earlier filter.


The corresponding final Radeon 780M run reduced 0.14100 to 0.03727. Refitting the fuselage roundel on additional scans put its vertical centre at 0.425 m. The [registration notebook](../fuselagefit/) reports 6.19 to 3.99 px RMS across ten comparison frames. VZ749 shows a pale cover next to that roundel. A dark open photographic port visible on other aircraft would be the wrong variant here.

## 15. What caused the black triangles beside the wing number?

The [service marking study](../stencil/) exposed the fault in a nose-on view of the root. The old fairing and the main panel each had complete upper and lower skins. Different tessellations crossed at nearly coincident points. Some visible samples therefore received shadow and occlusion from the wrong sheet. A normal or depth bias could not fix both the open seams and the overlaps.

[NASA’s OpenVSP guidance on wing profiles](https://www.nasa.gov/reference/openvsp-curve-editor/) describes the use of custom cross sections for a fuselage blend. [NACA work on wing fillets](https://ntrs.nasa.gov/api/citations/19930094653/downloads/19930094653.pdf) illustrates the physical role of the root extension. The four-view drawing linked in §1 determines the approximate plan shape. The new loft adds an extension directly to each surface past 30% chord. Its chordwise growth is quadratic. Outboard it approaches zero with a continuous first derivative at 1.175 m. Inboard it turns towards the keel and merges into the body. Seven additional span rows per side preserve curvature where the extension changes fastest. The 0.19 upward rise per metre of extension is an estimate. The aerodynamic reference planform is unchanged.

[The independent geometry test](../../tests/fillet.cpp) shoots 41,811 vertical probes through the root over the base section. A proper wing returns one upper and one lower crossing. Duplicate crossings fell from 25,206 to zero. Missing crossings stayed at zero. Four rough plan measurements give 26.8 mm RMS discrepancy compared with 28.3 mm before. At roughly 67 pixels per metre the difference between those two fit errors is too small to infer an improvement in outline accuracy. Both wings together dropped from 10,912 vertices and 18,572 triangles to 10,536 and 17,948. Verify the grazing view with `build-plane/wyvern-shot joint.png joint`.

The [framing checks](../framing/) isolated daylight through the top bow. Its seal now follows the curved hood at the actual seal station. All 4,050 sampled lines through that joint across five origins were blocked. The [rigging study](../rigging/) supplied a separate 36-index analytic-coverage draw for the thin dorsal aerial. The [shutter model](../rotorview/) inserts both spinning propellers on the correct side of the glass, in camera order, while keeping the physical stationary blades.

## 16. How does a real convex mirror see the aircraft?

A convex reflector lacks a unique viewpoint. [The spherical reflection problem](https://link.springer.com/article/10.1007/s40315-018-0257-z) and [recent spherical-mirror calibration work](https://arxiv.org/abs/2409.16386) describe the geometric constraint. [Szabó’s curved-reflection study](https://old.cescg.org/CESCG-2014/papers/Szabo-Adaptive_Tessellation_in_Screen_Space_Curved_Reflections.pdf) covers the risk of projecting only the original vertices. We use a noncentral projection for this lens. The scene and aircraft share the same eye, lighting, airframe transforms and current pilot pose. The small forward camera renders the local aircraft separately from the distant landscape.

1. For each of 49 points on the mirror, reflect the ray from the current observer. Fit a centre C by minimizing squared distance to all rays. A unit ray direction d contributes the projector I − ddᵀ. The fitted view supplies a stable raster chart, the interpolation depth and the initial specular point.
2. For each potential visible vertex X, intersect CX with the mirror sphere. Project that initial normal into the plane of the observer, X and the sphere centre. In this plane let n be the current normal, t its tangent, v and d the unit directions from the point to the observer and X. The angular derivative of optical length vanishes at (v + d)·t = 0. Its local curvature divided by radius is (v + d)·n + R((1 − (v·t)²)/distanceToEye + (1 − (d·t)²)/distanceToX). Two Newton updates suffice in the tested region.
3. Render the corrected angular image with an oblique near plane that clips the physical mirror. Opaque samples carry unit alpha. The ordinary cockpit pass reads it using the actual per-pixel reflected direction. Uncovered area transmits the landscape panorama. The reflection never recursively samples its own target.

These checks compare rays, not artistic judgement. The 762,156 samples in [the GPU test](../../tests/rear-probe.cpp) include 27 displacements of the eye and distances of 0.30, 0.65, 2.4 and 6.6 m. All errors are in pixels of a nominal 288 × 112 directional chart. A single fitted centre produced 0.95542 RMS and 7.10617 maximum. One Newton correction gave 0.00196 and 0.06525 on the RTX 4060 Laptop. Two gave 0.00002 and 0.00014 on both that GPU and the Radeon 780M. The independent [CPU test](../../tests/rearview.cpp) covers a narrower set of offsets and the complete mirror border. These numbers exclude triangle interpolation error, the finite pixel grid, residual error in the actual glass shape, pilot animation and the terrain panorama. The in-game reflection omits the opaque instrument cluster behind the pilot, glass interreflections and the thin, separately drawn wire. The hardware dimensions are estimates from the [framing study](../framing/).

## 17. Bounded cost of the mirror

The aperture is first rejected against the active camera frustum. For the remaining views we derive an additional conservative hull test. A 0.120 m sphere about the head pivot contains the eyewear camera. At each point of the mirror, the reflected eye sphere describes a cone. We cover the lens rectangle with a 32 × 12 grid. If the nearest sample is at most Δ metres from the surface point, expand the eye radius by Δ and widen the directional cone by 4 asin(Δ/(2R)). The first term covers incidence and the second covers the rotation of the sphere normal and its doubled effect on the reflected ray. Eight half-spaces bound the union. One of those planes must reject all three vertices before we remove a triangle. Any point outside the observer sphere uses the entire opaque hull.

The test covers 176,955 additional rays from a golden-angle distribution on the sphere and a separate superellipse boundary grid. None escaped the bounds. Their greatest normalized image coordinate was 0.977516. On the measured build the additional 16-bit list retains 28,683 of 74,401 triangles ahead of the blade and pilot ranges, costing 172,100 bytes with padding. The pilot keeps its original index range. Articulated parts are never rejected by the rigid test. If the hull exceeds the 16-bit address range, drawing falls back to the original indices. The measured CPU fit used 0.94–0.98 µs per visible frame under low contention.

[Dynamic-resolution rendering](https://www.intel.com/content/dam/develop/external/us/en/documents/dynamicresolutionrendering-183334.pdf) informs the use of a subrectangle in a fixed 640 × 256 HDR target. Focal length and nominal aperture determine its active extent in 40 × 16 steps. Attaching both targets for the whole session takes 1,966,080 bytes before alignment. Only the active render area is cleared. Texture coordinates are bounded to valid texel centres. The viewport stays stable through small movements of the observer.

Run these from the project directory with the usual Vulkan prerequisites.

```sh
make -s BUILD=build-plane build-plane/fillet build-plane/rearview build-plane/rear-probe build-plane/wyvern-shot
build-plane/fillet
build-plane/rearview
tools/validate build-plane/rear-probe
FLY_GPU=780M tools/validate build-plane/rear-probe
WYVERN_AUTO=1 build-plane/wyvern-shot portrait.png portrait
build-plane/wyvern-shot detail.png specs-mirror
make -s -f Makefile -f research/wyvern/measure.mk BUILD=build-plane build-plane/rear-pair
build-plane/rear-pair 78
build-plane/rear-pair 78 inside
```

The timing harness builds a private variant and interleaves all six orderings of three treatments with identical attitudes, controls and blade angles. One 1920 × 1080 eyewear run of 78 triplets before the cockpit vertex-stage change measured +34.82 µs median for the full mirror and +29.70 µs median with the compact index list. The corresponding 95th percentiles of paired differences were +86.02 and +57.34 µs. Those numbers include draw scheduling noise. The GPU and CPU were shared with parallel development work. Camera mode, projected coverage and weather change the total. Full and compact comparison frames matched byte for byte at the forward eye and close mirror in the tested poses.

`WYVERN_AUTO=1` advances the live camera by 180 frames at 60 Hz before taking a still. This lets sensor metering and tone response settle. The default still is a fixed-exposure, single-frame diagnostic useful for seeing individual seams and discontinuities. The portrait uses an actual S.4 aperture at the 719 × 1280 reference framing and bank, so the glider’s unobstructed view, instruments and cockpit layout differ.


## 18. Why did the mirror still lose detail at high magnification?

The ray solver in §16 survived magnification. Its image grid did not. The 640 × 256 target in §17 covered the **entire** aperture after zooming into a tiny part of the glass. It could assign fewer than 100 samples across a 1280-pixel view. Magnifying the framebuffer amplified both this limit and the faceted approximation of the reflecting surface.

[Ray differentials](https://www.pbr-book.org/4ed/Geometry_and_Transformations/Rays#RayDifferentials) motivate tracing the footprint as well as the ray. [The crop calculation](../../engine/rearcrop.hpp) bounds the lens by its tangent plane and the parallel plane through its deepest corner. Project the four screen-corner rays onto both planes. Their union bounds the visible patch. Intersect with the lens rectangle, tighten both depths from the spherical sag and repeat twice. The construction includes a 1.5-pixel border for sampling and the subpixel jitter of the camera.

Aim the rear camera at the central **reflected** ray of that patch. For a convex sphere seen at incidence angle i from distance d, neighbouring rays are spread by at least 1 + 2 d cos(i) / R in local angular coordinates. The two principal amplification factors come from changing the normal perpendicular to the incidence plane and in it. The latter is 1 + 2 d / (R cos(i)). A perspective camera expands off-axis screen coordinates by at most sec² of the local field angle. Estimate the resulting rear projection extents and sampling rates on a 5 × 5 grid with guard margins. Round to multiples of 16, preserving square pixels, up to 1920 × 1088. This cap limits memory to 25,067,520 bytes for the RGBA16F and D32 attachments before alignment. At the calibrated 1280 × 720 eyewear camera the active rectangle was 432 × 160. In the 2° tip study it was 1648 × 704 and subtended 7.133° vertically in the reflected scene. Outside the mirror frustum there is no secondary draw.

An exact sphere intersection along the pixel ray now gives the reflected direction, including the magnified edges. The interior still uses the fitted centre and two Newton iterations from §16. The landscape renderer can provide a projection from [`rearProjection`](../../engine/aircraft.hpp) sharing the active rectangle and angular chart. When that background is supplied the aircraft draw loads its colour first. Otherwise clear and composite over the ordinary surroundings. This distinction matters for detail at distance. A low-resolution panorama cannot recover terrain frequencies lost before sampling.

[The aperture test](../../tests/rearcrop.cpp) sampled 1,085,474 visible rays across 1,800 different observers, view directions, rolls, focal lengths and aspect ratios. No ray escaped and the largest absolute normalized projection was 0.964163. The absolute aspect ratio discrepancy stayed below 4.5 × 10⁻¹⁶. These are sampled checks. The bounds on the final 5 × 5 grid are empirical. The images can still be undersampled at larger outputs and oblique angles. The nominal projection test in §16 remained below 0.00015 px on the NVIDIA and AMD devices.

The 1920 × 1080 eyewear benchmark from §17, with 60 interleaved triplets on the RTX 4060 Laptop, measured +64.51 µs paired median and +71.68 µs paired p95 for rendering the complete hull. The compact cone list took +59.39 and +64.51 µs. This includes the higher density, the displaced eyewear camera and the cockpit shader changes. It excludes any extra landscape renderer. The absolute medians of this aircraft draw were 821.25, 885.76 and 880.64 µs for disabled, complete and compact treatments.

```sh
make -s BUILD=build-plane build-plane/rearcrop build-plane/rear-probe build-plane/wyvern-shot
build-plane/rearcrop
tools/validate build-plane/wyvern-shot mirror-tail.png mirror-tail
tools/validate build-plane/wyvern-shot mirror-close.png mirror-close
FLY_GPU=780M tools/validate build-plane/wyvern-shot mirror-tail-amd.png mirror-tail
```


## 19. Sweeping the outer wing during boost

The S.4 did not have variable sweep. This is a fictional transformation for the game. [NASA’s variable-sweep work](https://ntrs.nasa.gov/citations/20080013521), [a 2025 physical single-axis demonstrator](https://www.mdpi.com/2504-446X/9/6/435) and a [shear-wing study with composite skin](https://www.sciencedirect.com/science/article/pii/S0263823125014922) informed the two mechanical regions. The outboard panel pivots about the vertical axis through x = ±2.65 and y = 0.56 m. The existing wing fold is fixed. A concentric cap on the [fold bearing](../fold/) moves with the outer panel. The interval from 2.76 to 3.80 m uses a cubic smoothstep transition. Its large in-plane strains would need a different structure from the original metal airframe. This model does not predict the aerodynamic or thermal feasibility of supersonic flight.

[The CPU transform](../../engine/sweep.hpp) and [vertex shader](../../shaders/sweep.glsl) share constants. Apply control motion first. Both ailerons and the two bearing caps rotate rigidly by up to 15°. The blend displaces points p about pivot c with local arm q = p − c. [GPU Gems on deformers](https://developer.nvidia.com/gpugems/gpugems/part-vi-beyond-triangles/chapter-42-deformers) motivates transforming normals with the inverse transpose of the local Jacobian. Here the exact Jacobian is R(I + w eₓᵀ), with w = θ′(x) (−qᵧ,qₓ,0). Before rotating, replace nₓ with (nₓ − wᵧ nᵧ) / (1 + wₓ), then normalize. This avoids a general matrix inversion. The shadow, mirror and colour passes all use it. The material coordinates remain attached to the skin. The rear cone admits a swept point if any point within one arc length could be visible. The wing cameras rotate at the attachment and the cockpit and fin stay fixed. The existing 128-byte push block carries the fraction in the component otherwise used for true airspeed in the instrument pass.

[Mesh checks](../../tests/sweep.cpp) covered 25 poses on the 115,044-vertex integration mesh before additional cockpit work. The outer tip moved 1.038 m aft. The minimum projected triangle area ratio among tested changing panels was 0.29217. Maximum rigid edge discrepancy was 1.61 × 10⁻¹⁵ m and the largest camera witness discrepancy was 3.63 × 10⁻¹² m. [The GPU probe](../../tests/sweep-probe.cpp) tested 413,634 post-control positions in 39 configurations against a double-precision reference. The largest error was 1.292 µm on RTX 4060 Laptop and 1.053 µm on Radeon 780M. For 66,456 normals in the deforming strip, simple rotation gave RMS chord error 0.08593. The Jacobian reduced this to 9.32 × 10⁻⁸ and 5.47 × 10⁻⁸ against independently differenced tangents.

The 1080p interleaved trial with 60 triplets at 0, 50 and 100% measured cast medians of 63.23, 65.92 and 63.65 µs and draw medians of 336.90, 337.92 and 334.85 µs on NVIDIA. The aircraft occupied slightly different areas. The 95th percentiles reached 1.46 ms for shadows and 1.79 ms for colour in a busy session. The data support no precise performance claim. The blade socket also gained a cap using 14 triangles per blade, eliminating an open end and improving [independent shutter comparisons](../rotorview/).

```sh
make -s -f Makefile -f research/wyvern/measure.mk BUILD=build-plane build-plane/wyvern-shot build-plane/sweep build-plane/sweep-probe build-plane/rear-pair
build-plane/sweep
tools/validate build-plane/sweep-probe
FLY_GPU=780M tools/validate build-plane/sweep-probe
WYVERN_BOOST=1 build-plane/wyvern-shot sweep.png plan
build-plane/rear-pair 60 boost
```

## 20. Service hardware and filtered wing finish

Study the upper port and starboard wing separately. In the [1956 Air Pictorial upper view](https://aviadejavu.ru/Images6/AI/AI56-11/24-1.jpg), take 35 × 3 pixel stripes centred on (313,133) and (375,386). The [registered baseline](../fuselagefit/) puts both white rings in the correct small regions. Their peak encoded luma was 233 and 253 in the photograph, versus 198 and 206 in the game. The 13 × 13 pixel squares at (297,95), (389,360) and (393,411) had encoded means of 49, 34 and 49 in the monochrome scan and 139, 123 and 132 in the game. Their standard deviations were 5.81, 5.09 and 8.69 versus 11.53, 5.33 and 7.09. These local comparisons reveal a much larger mismatch in lighting and film response than in the location of markings. They do not measure correct 1950s paint reflectance. The [surviving TF.1 photograph](https://commons.wikimedia.org/wiki/File:Westland_Wyvern_TF1_137_(6883364947).jpg) also shows markedly different specular responses on skin, access edges, propellers and spinner. It is an earlier museum airframe.

The removable covers now cut through any rivet row that would otherwise cross the interior. Each cover owns a closed, integer-count arrangement of captive studs including the corners. The [size 4 Dzus table](https://d23ezng0vx028q.cloudfront.net/userfiles/documents/products/d4./d4.en.pdf#page=5) supplied a plausible 11.1 mm head and 1.3 mm slot. This does not establish exact fittings on VZ749. The local differential along a constant station corrects the elliptical fuselage chart for physical stud height. The straight slot and the bearing ring have separate relief. The structural rows use smaller heads. [FAA corrosion notes](https://www.faa.gov/documentlibrary/media/advisory_circular/ac_43-4a_.pdf#page=39) motivate chipped enamel near high-contact areas. We give removable covers distinct paint age and scattered wear exposing undercoat and then alloy. [Recent multi-view material enhancement](https://generative-detail.github.io/) illustrates the importance of consistent geometry, colour and roughness across viewpoints. Here all variation is procedural in the airframe chart and uses no extra material images.

### Fastener footprint

A grazing view compresses one dimension of a stud. Using the larger pixel width for both directions artificially erases it. [Procedural filtering](https://developer.nvidia.com/gpugems/gpugems/part-iv-image-processing/chapter-24-high-quality-filtering) suggests integrating coverage. For a unit circle and a rectangle from the origin to (x,y) in the first quadrant, clamp x and y to 1. Inside the disc its area is xy. Outside, subtract half of the two circular caps from π/4. The full cap is acos(t) − t√(1 − t²). The [shader](../../shaders/fastener.glsl) factors out (1 − t)³ᐟ² and uses a fourth-degree least-squares fit to the remaining smooth factor, holding the constant at π/2. Reflect this primitive into all quadrants, then take the signed sum at the four corners. This handles both anisotropy and subpixel area with four cap evaluations. The rectangular approximation still omits skew between the axes.

[The verification program](../../tests/fastener-probe.cpp) integrates a separate double-precision primitive. It covers 331,776 offsets at all 81 combinations of axis widths from 1/16 to 16 times a 4 mm radius. The probe tests the single disc before lighting and the transition to distant row averages. Use `make -s BUILD=build-plane build-plane/fastener-probe` and `tools/validate build-plane/fastener-probe`. The prototype reduced RMS coverage error from 0.09334 to 0.00000385 and RMS error in subpixel steps from 0.01703 to 0.00000431. Integrated area errors for the 81 footprint combinations dropped from 40.0% to below 0.00004% RMS. These are mathematical checks of the filter. They do not quantify visual parity.


Final native Vulkan validation at 1440 × 960 using `build-plane/wyvern-shot wing.png fold 2 32` measured 0.0926 ms cast and 0.7158 ms colour medians over 32 frames. The 95th percentiles were 0.0955 and 0.7363 ms. This close study covers most of the view with the aircraft. It measures the complete stages including the new materials. A final intersection rejection at the nearest footprint corner improved the isolated coverage RMS to 0.00000381, step RMS to 0.00000426 and area ratio RMS to 0.000000226. NVIDIA validation was clean in both the panel and port views. The cache rebuilt for 140,998 vertices, with 960 articulated samples and 128 rays per probe, measured 567,864 bytes and passed the independent mesh-key check.


### Reflected terrain

The convex mirror receives a separate visibility buffer. The crop follows
the ray bundle of the visible glass. A pinhole fit supplies the virtual
origin for distant terrain and the per-surface Fermat solve still handles
the nearby aircraft. [Sample-based cameras for reflections](https://www.cs.purdue.edu/xrlab/assets/pdf/popescuSBCReflections.pdf)
discuss the error from a single viewpoint for a curved surface.
The three terrain draws use disjoint instance ranges per frame slot. A
16-pixel aligned crop keeps the render area and compute dispatch consistent.

At Geiranger, compare `build/wyvern-shot side.png mirror 1 0 -3330 9190 240 24 -4 20`
and `build/wyvern-shot near.png mirror-close 1 0 -3330 9190 140 217 -1 4`.
These request 880 × 336 and 1664 × 1024 samples of the rear field. The
environment probe still supplies secondary water reflections. The terrain
pass uses the aggregate woodland and settlement materials. Individual
tree and building draws are omitted in this view.
