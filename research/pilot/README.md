# The Wyvern pilot

The current [pilot and geometry pipeline](portrait.md) use a bare head. The
[shoulder and gaze study](../rhythm/GLANCES.md) covers the moving seat
pose, camera and mirror. The public pilot is generic. Captures can show
a local fitted pilot.

The studies below document the original 1955–56 equipment, including the
now retired helmet, mask, breathing hose and intercom. The crew still
wear the period-inspired suit, life preserver, harness, gloves and boots.
Measurements in each study describe its own revision.

## 1 · Silhouette of the two-piece helmet

[RAF Museum, Headgear p. 43](https://www.rafmuseum.org.uk/documents/LargePrintGuides/Headgear%20-.pdf#page=43) identifies the first resin shell and the cloth helmet worn beneath it. The [AP 1182E 1955 frontal photograph and AP 4288C side view](https://scottbouch.com/aircrew-uk-flying-helmet-mk1a.htm) place the Mk 1A shell, the [F-type liner](https://scottbouch.com/aircrew-uk-flying-helmet-f-type.htm) and the [central-rail Mk 2 glare screen](https://scottbouch.com/aircrew-uk-visor-mk2.htm) in the correct period. The AP 4288C pilot is seated in a Javelin. His kit and posture inform the model. The aircraft interior and seat follow the Wyvern team's references.

The method follows [parametric helmet design from anthropometry](https://www.tandfonline.com/doi/abs/10.1080/09544820601186088) and [inverse surface fitting from photographs](https://link.springer.com/article/10.1016/j.jksuci.2014.12.010). Recent [real-time shell shape work](https://www.rbf-morph.com/storage/2025/08/2024NAFEMSItalyConference.pdf) also separates the anatomical and equipment surfaces. A shape-preserving lower edge in azimuth, an analytical meridian, longitudinal asymmetry and a pair of flares for the padded receivers give a compact model with explicit crown tangent and smooth surface normals. The sealing strip, 14 cap fittings, acrylic shield, rubber edges, slide rail and locking knob use the same local datum. No pilot images or scanned meshes are used at build time or runtime.

The rough scale is 146 pixels between pupils in the 761 × 755 AP 1182E plate, assuming a 64 mm interpupillary distance. Apparent dimensions include the effects of perspective, head orientation and the reproduction. Shape and scale fitted from one frontal plate are uncertain at the centimetre level.

## 2 · Gaze and bank response

[Measured head and eye roll in a banking simulator](https://pubmed.ncbi.nlm.nih.gov/18785358/) found a combined compensatory gain of 0.14 in one set of turns. [Cockpit frame and anticipatory movements](https://pubmed.ncbi.nlm.nih.gov/17571658/) supports a command-dependent component. The pilot has an upper cervical pivot with a bounded 0.12 radian counter-roll scaled by the lateral axis's world height, plus a small anticipation from the filtered stick. The turn of the head also tracks bank and sideslip. Coefficients and the split between head and eye work are approximations. The orientation avoids an Euler branch cut when the aircraft rolls through inverted.

The helmet-only builder produces 3,010 vertices and 4,940 triangles. All non-degenerate triangles agree with the analytical normals in the independent geometry test. The shell's width, length and height are 227.5, 238.1 and 218.8 mm. Frontal width projects to 519 pixels versus approximately 524 in the plate. Crown above eyes is 331 versus 338 pixels, brow 84 versus approximately 78. The historical RAF 1970–71 survey gives 97–130 mm from pupil to vertex, without equipment, across the 3rd–99th percentiles in [Def Stan 00-970 proposal, Fig. 5](https://assets.publishing.service.gov.uk/media/5a7e2252e5274a2e87dafc47/Def_Stan_00-970-NPA_2012-007.pdf#page=12). The 145 mm crown includes shell and gap.

## 3 · Oxygen kit

The [Wyvern S.4 manual, oxygen system](https://www.scribd.com/document/649634498/Westland-Wyvern-Pilot-s-Manual) describes a Mk 3 economiser. I selected the [Type H mask](https://scottbouch.com/aircrew-uk-oxygen-mask-h-type.htm) used on that kind of system. The [Australian War Memorial, REL35166](https://www.awm.gov.au/collection/REL35166) describes a microphone, switch and separate exhalation filter. The model uses a tapered eight-station moulded facepiece, separate side valves and press-stud webbing, front microphone case, switch, small screw heads and lower hose union. Head plus mask has 4,147 vertices and 6,600 triangles, with 278,256 resident vertex and index bytes, passing the same winding and normal checks.

## 4 · Coverall and proportions

A [March 1955 Naval Aviation News report on an actual Wyvern, p. 13](https://www.history.navy.mil/content/dam/nhhc/research/histories/naval-aviation/Naval%20Aviation%20News/1950/pdf/mar55.pdf#page=13)
lists flying overalls, Mae West III, crash shell, inner liner and oxygen mask on a Martin-Baker IIB seat. The [RAF Historical Society's aviation medicine proceedings](https://assets.rafmuseum.org.uk/documents/Research/RAF-Historical-Society-Journals/Journal_43_Seminar_Aviation_Medicine.pdf#page=34)
explain contemporary ventile immersion clothing. [Aircrew dimensions, Figs. 1–3](https://assets.publishing.service.gov.uk/media/5a7e2252e5274a2e87dafc47/Def_Stan_00-970-NPA_2012-007.pdf#page=8)
give a useful modern cross-check. The eye is 790 mm above the cushion, the shoulder joint 575 mm above it, both within the cited ranges. A 13-station torso leans into the actual seat. The collar and zipper are separate geometry.

[Persistent fabric wrinkles](https://arxiv.org/abs/2609.13707) and [coarse-mesh compression fields](https://diglib.eg.org/collections/e779f102-23d1-4cf4-aa90-3387342f7e39)
informed the split between folds and weave. Persistent garment folds have explicit rest shapes, concentrated where belt and armpit compress the clothing. The model uses a seated rest pose, so these folds need no per-frame cloth solver. Motion changes the geometry by deforming that same rest shape. The torso increased the total from 6,600 to 8,504 triangles with zero winding disagreements.

## 5 · Stole and ZF harness

The contemporary Wyvern report identifies a Mae West III, consistent with the [Mk 3 flying life jacket](https://www.scottbouch.com/aircrew-uk-life-jacket-mk3.htm). A folded horseshoe stole, separate nape section, hem and two snap pockets cover the upper torso. Colour remains an estimate in the ochre to orange range of period flying equipment. That stage increased the total to 10,728 triangles.

[AP 4288N, Section 6 Chapter 1 Fig. 2](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c1.pdf#page=3) gives two photographs of equipped aircrew in the 2B seat. [Chapter 6 Fig. 1](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c6.pdf#page=2) and the [Wyvern Pilot's Notes, Part 1 p. 26](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf) show the dark ZF webbing alongside the paler parachute straps, adjusters, lap belt, central clasp and starboard oxygen route. The team used these references to co-locate the pilot, cushion, strap anchors, controls and hose connectors. The helmet in the first photograph differs from the later aircrew equipment documented in 1955.

A close oblique in-engine camera exposed the outer strap dipping through the stole with independent sweep guides. The revised model uses one shoulder curve and frame to generate the stole, dark inner belt, light outer belt and steel adjuster. The terminal tangent is constrained at each seat anchor to keep the rolled strap edges from folding through one another.

## 6 · Bellows and intercom

The two Wyvern views in [AP 4288N §6 Ch. 1 Fig. 2](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c1.pdf#page=3) put the oxygen line on the pilot's right and intercom on the left. The breathing line follows a free loop to accommodate head turn, a fitting over the right thigh and the pressure line on the starboard console. Microphone and intercom wiring follow separate paths around the port cheek and shoulder. The rib pitch of 5.2 mm and hose diameter of 26 mm are approximate proportions from the [Helmets Ltd equipment plate](https://scottbouch.com/aircrew-uk-oxygen-mask-h-type.htm).

The geometry carries arc length through the bend. Its first harmonic generates a filtered normal slope, using [mean/variance bandlimiting](https://www.connellybarnes.com/work/publications/2018_shader_bandlimiting.pdf#page=1) and the [LEAN principle of retaining unresolved slope variance](https://userpages.cs.umbc.edu/olano/papers/lean/lean.pdf). A screen-space footprint attenuates the resolved wave, while its missing energy broadens the rubber highlight. At one full cycle per pixel, the slope response is about 19%. At two cycles it drops below 0.15%. The ribs have no individual triangles or texture fetches. The new shared-frame harness and hose pass the winding and unit normal checks with 8,882 vertices and 14,132 triangles. Checked the resulting silhouette, profile, strap, valve and bellows in the Vulkan renderer under validation. The round valve housings still need a fine perforated grille.

## 7 · Control linkage and sleeves

A [three-joint analytical solve](https://developer.unigine.com/en/docs/latest/content/animations/graph/node_library/skeleton/two_bone_ik) projects the rest elbow onto the feasible circle for the shoulder and wrist. The corresponding knee solve uses the hip and ankle. The same cockpit function that moves the actual controls moves the hands and feet, including lever rotation. The joints follow the moved targets, preserving the two segment lengths. No new uniform fields, keyframes, descriptors or per-frame CPU vertex writes are needed. The existing moving-part float stores limb ID in the integer portion and bone blend weights in exact quarter steps with continuous transitions. Both upper arms measure 330 mm and both forearms 288 mm. The target elbow points were solved from equal segment lengths after finding a 32 mm left–right discrepancy in an earlier pose. The seated pose is rounded at the inner sleeve and gathered at the folds. Mesh interpolation keeps a single surface across the elbow.

[Height and hand range data](https://assets.publishing.service.gov.uk/media/5a7e2252e5274a2e87dafc47/Def_Stan_00-970-NPA_2012-007.pdf#page=10) and the [40 mm grip contact study](https://pmc.ncbi.nlm.nih.gov/articles/PMC4573534/) inform finger breadth and curvature. The gloves use the [October 1951 lightweight cape leather specification](https://www.scottbouch.com/aircrew-uk-flying-gloves-cape-leather-lightweight.htm), with warm cream leather estimated from the pictured equipment. Each finger has an independent reach and profile. Four such fingers, an opposed thumb and a cupped palm fit the actual tapered stick or horizontal power lever.

The first complete hand rig had 12,982 vertices and 21,292 triangles. A Vulkan compute check of the actual vertex motion functions over 25 poses, including the corners of the square stick envelope, yielded 65,250 rigid vertex samples. Maximum position error against a double-precision axis-angle rotation was 0.065 µm. Maximum end-to-end bone length error was 0.131 µm. No triangle inverted under deformation. The camera looking down over the column exposed an important additional problem. Cloth could protrude through the cuff despite the motion solve being correct. The sleeve now ends under the gauntlet and the glove tapers to the wrist. The intercom line also needs a connector fixed to the seat as the head moves. Both flexible lines now carry a deformation weight based on arc length to keep their far fittings fixed.

## 8 · Legs, pedals and boots

At neutral the hip-to-knee and knee-to-ankle spans are about 460 and 484 mm. The thighs clear the centre column as they splay slightly toward the footwells. The internal knee angle is about 115 degrees, close to the [EAA seated cockpit guidance](https://www.eaa.org/eaa/aircraft-building/builderresources/while-youre-building/building-articles/cockpit-and-cabin-interior/homebuilt-aircraft-interiors-part-1). The independent controls model's pedal tilt is 19.5 degrees forward of vertical, within the 15–35 degree experimental zone measured in [100 pilots' pedal tests](https://journals.sagepub.com/doi/10.1177/001872087101300507). Trousers add 1,394 vertices and 2,560 triangles. All 25 GPU test poses remained free of inverted faces.

[AP 4380 §5 Item 38](https://scottbouch.com/rtfm/uk/sequential/ap/4380/ap4380-s5-item38.pdf) illustrates the 1952 flying boot with tall, smooth black leather shaft, five rows of lacing, leather sole and rubber heel. The generated shoes share their sole plane and motion with the pedal geometry. Shaft motion blends to the lower-leg rotation above the ankle.

The shoe soles leave 23.64 mm over the nominal footwell floor at z = 245 mm. The actual heel runners end at z = 267 mm, leaving approximately 1.64 mm. All 25 GPU test poses pass after the leg and boot additions, with 113,400 rigid vertex samples. The forearm took a path through the original free hose. I evaluated the controls' reachable forearm envelope as a tapered capsule against the hose, then re-routed its lower loop across the central clasp to the right thigh union. The minimum measured gap to that approximate envelope is 7.56 mm over all test poses. The 7,900 fixed cable samples had no measurable motion. These tests are geometry checks, with no simulation of fabric contact forces.

## 9 · Woven clothing

[The 2025 ray/wave fabric study](https://research.nvidia.com/labs/rtr/publication/yu2025realistic/) distinguishes the ensemble appearance from the detailed local response of individual plies. [A procedural woven surface model](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.15283) and [real-time fibre-level work](https://kuiwuchn.github.io/rtfr.html) address the costs of rendering many largely subpixel structures. In this game the pilot can cover tens of pixels at wingtip distance and hundreds in the cockpit. All material coordinates remain attached to the rest cloth through the arm and leg deformation. The legs, sleeves, ZF straps and parachute webbing carry a longitudinal distance in metres. The shoulder belts also carry a transverse metric coordinate. Lockstitch coverage, weave and coarser webbing ribs are footprint filtered, including the remaining mean of the unresolved thread. The broad scattering lobe uses the engine's existing BRDF. This approximation excludes individual fibre paths and transmission.

The new coverage and cloth response add no texture or mesh allocation. Before and after this stage, the pilot mesh occupied 1,184,832 bytes. Actual engine views under Vulkan validation checked close straps, the whole ensemble in profile, a cockpit view over the stick and a view directly down across both lap belts. The mesh remains valid at all 25 joint test poses.

## 10 · Leather, folds and the light terminator

[Measured leather appearance](https://library.imaging.org/admin/apis/public/api/ist/website/downloadArticle/ei/33/11/art00016#page=3) and [geometrical synthesis of natural grain](https://diglib.eg.org/server/api/core/bitstreams/e1d8915e-79fa-4d7a-9a83-19d91bd0e4a4/content#page=1) informed two local scales in the cape leather. Contact shifts the colour and roughness on finger pads. [Mikkelsen's surface gradients](https://jcgt.org/published/0009/03/04/) let the real-time material combine this grain with gathered leather at the wrist. The gloves use one surface from the knuckles to the cuff. Burying the thumb's tapered root beneath the palm also removed a small open seam near the left wrist.

At close range hard triangles appeared on the side of the left knee and the glove. Separate capture passes for albedo, normal and visibility showed that the strongest edges occurred in direct sun visibility. The cause was a [shadow terminator discontinuity](https://www.yiningkarlli.com/projects/shadowterminator/shadow_terminator_v1_0.pdf#page=1) at a face whose geometric normal faced away from the sun while its shading normal was illuminated. The aircraft lighting team corrected the receiver-plane calculation for the whole aircraft.

A second cause of excess variation was under-sampling of garment displacement. Some sleeve and trouser stations were more than half of the narrowest fold wavelength apart. The glove had twelve cuff folds around a twenty-point sweep. The revised surface carries the larger folds on the mesh, and narrower compressed folds in the filtered normal response. Procedural derivatives are evaluated on a continuous, unfiltered height before footprint attenuation to avoid [undefined higher derivatives](https://docs.vulkan.org/glsl/latest/chapters/builtinfunctions.html). The count remains 17,439 vertices and 29,164 triangles. The table gives the 95th percentile of angles between each geometric normal and its three corresponding vertex normals from the neutral mesh.

| Clothing | Before | Revised |
|---|---:|---:|
| Torso | 33.3° | 21.0° |
| Sleeve | 48.8° | 25.1° |
| Trousers | 40.9° | 21.1° |
| Cuff and palm | 47.7° | 27.0° |

The worst sleeve corner dropped from 126.0° to 82.9°. The 25-pose motion test still has no flipped triangles and peak rigid vertex error under 0.07 µm over 114,000 comparisons. The inspection camera now exercises the instantaneous cockpit power lever independently of engine lag.

## 11 · Valve identification and filtration

The [June 1953 Admiralty and Air Ministry AP 1182E Volume 1 §4 Chapter 4, figs. 1–3](https://scottbouch.com/rtfm/uk/sequential/ap/1182e/v1/s4/ap1182e-v1-s4-c4.pdf#page=2) resolves an ambiguity in museum descriptions. There is one air inlet on the pilot's left with a wire filter. The two expiratory valves vent into the rubber trunk beneath the microphone. The revised model follows this asymmetry and puts the hose socket behind the trunk. The forward Type 57/66-style microphone assembly uses a flat disk, raised switch, screws and brass pin. The [colour photograph](https://scottbouch.com/aircrew-uk-oxygen-mask-h-type.htm) suggests a dark olive moulding and a little over twenty wire crossings over the filter diameter. The resulting 1.17 mm pitch, 29.4 mm rim diameter and 37.8 mm microphone diameter are inferred from the image.

Each projected wire family has an [analytical antiderivative](https://developer.nvidia.com/gpugems/gpugems/part-iv-image-processing/chapter-24-high-quality-filtering). Evaluating a box footprint over the two crossed families gives a smooth transition to the area-averaged response. The wire occupies 25.7% of each period for approximately 44.8% combined coverage. A physical weave includes curved interlaced wires and glints, for which [multiscale normal distributions](https://research.nvidia.com/publication/2016-02_real-time-rendering-procedural-multiscale-materials) offer a higher-cost solution. This area model keeps the filtered metallic fraction at all camera distances with a single planar fan. The revised kit has 7,784 head and hose triangles and 21,228 common triangles, 152 fewer total triangles despite the additional fittings. The three close viewpoints show the switch and filter at different projected resolutions.

## 12 · Simultaneous control travel and fit

The cockpit alignment pass raised the column 40 mm and both pedals 50 mm. The neutral skeleton now solves for a new right elbow and two new knees with the original upper and lower bone lengths. The right hand closes on (0, .145, 1.097) and the soles on (±.130, .552, .461). The lateral distribution of the trouser section was revised using [seated UK aircrew dimensions](https://ergodoc.com/docs/DEF%20STAN%2000-25%20Human%20Factors%20for%20Designers%20of%20Equipment%20Pt.%202%20Body%20Size%20%281997%29.pdf#page=28) and [US aviator dimensions](https://libraryonline.erau.edu/online-full-text/books-online/RAC1191.pdf#page=52) as cross-checks. The upper leg tapers as it approaches the kneecap, with extra mass to the outside of the thigh. Compression at the seat pan guard eases continuously as the legs clear the lip. The nominal floor is now at z = .292 and the heel runners at .315.

The initial forearm envelope test reported positive clearance after the shift. A second test against the actual deformed glove and arm found a potential 2.32 mm overlap at the thumb. The test samples the oxygen hose centreline at intervals no greater than 1 mm and uses [nearest points on the shaded triangles](https://github.com/davideberly/GeometricTools/blob/master/GTE/Mathematics/DistPointTriangle.h). Subtracting the 13 mm tube radius and a half-step allowance provides a conservative bound for those poses. Pulling the hose loop closer to the vest brought that bound to 10.13 mm. It also kept 4.71 mm clearance to the original tapered forearm approximation.

The 81-pose GPU check now tests 369,360 rigid positions, with peak errors 0.068 µm at the controls and 0.115 µm on bone lengths. No triangle inverted and the hose connections stayed fixed. Three independent checks use the same pilot mesh. The controls team's [intersection test](../controls/intersection.cpp) reported zero contacts over 729 simultaneous pitch, roll and pedal positions and 81 power and pedal positions. The minimum sampled lateral stick gap is 14.76 mm. The shoes leave 3.64 mm over the runners. The [seat fit test](../../tests/seat-fit.cpp) checks hard seat surfaces, allowing the soft packs to compress.
## 13 · Fastenings and clothing pattern

The [Type H equipment drawing, figs. 1–3](https://scottbouch.com/rtfm/uk/sequential/ap/1182e/v1/s4/ap1182e-v1-s4-c4.pdf#page=2) and the [museum photograph](https://scottbouch.com/aircrew-uk-oxygen-mask-h-type.htm) identify two adjustable straps and a folded cheek strap. The upper tape on the pilot follows the same facepiece profile in each section, with a herringbone surface filtered in physical coordinates. The lower one wraps under the chin. A small rectangular buckle has an open centre. The exhaust trunk now lofts out of the moulded mask.

[AP 1182E Volume 1 §1 Chapter 3](https://scottbouch.com/rtfm/uk/sequential/ap/1182e/v1/s1/ap1182e-v1-s1-c3-al69.pdf#page=1) describes the 1951 lightweight blue-grey gaberdine overall used here. That reference and the [surviving 22C/1141 example](https://www.militariazone.com/overalls/original-1950s-raf-overalls-lightweight-1951-pattern-flying-suit/itm47434) supersede the generic zip used at stage 4. Rubber buttons are concealed beneath a covered placket. The stand-and-fall collar now runs from the nape into two short lapels. The documented broad pocket above the left knee and narrower pencil pockets on the other knee and above the left elbow use garment coordinates and a shallow height gradient. The sleeve, glove, shoulder and knee contours remain unchanged.

## 14 · Resource check

The pilot contributes 17,894 vertices and 88,716 indices in one device-local mesh, or 1,213,776 bytes including the head and breathing equipment. There are 21,396 common triangles and 8,176 additional exterior triangles. Retaining those ranges adds no draw calls or textures. A 32-pass warm, preallocated build on a contended Ryzen 7 7840HS measured 5.86 ms median thread CPU for the body and 0.87 ms for the head. These are one-time construction costs.

An alternating benchmark compares the same uploaded aircraft mesh and lighting with just the pilot range excluded, in adjacent pairs using the same pose. For a 1920 × 1080 forward cockpit view, Vulkan validation enabled, 16 pairs on a GeForce RTX 4060 Laptop GPU gave a paired median of +4.7 µs in the shadow pass and +2.0 µs in the material pass. The respective p95 differences were +11.1 and +12.3 µs. This short run is a smoke test. Looking directly at the clothing increases the fragment workload. It does not isolate a new shader variant, startup or colour differences due to occlusion.

Reproduce the checks from the game directory.

```sh
make -s -j2 -f Makefile -f research/pilot/lab.mk BUILD=build-pilot build-pilot/pilot build-pilot/pilot-build build-pilot/pilot-motion build-pilot/pilot-shot build-pilot/pilot-cost
build-pilot/pilot
build-pilot/pilot-build 100
tools/validate build-pilot/pilot-motion
tools/validate build-pilot/pilot-shot /tmp/s4- gear filter profile hands pouch glasses lap
tools/validate build-pilot/pilot-cost 16 forward
```

The views use in-engine rendering over terrain derived from © Kartverket, CC BY 4.0. No imagery from the photographic or technical references enters the mesh, renderer or build.
## Near-field cloth

The optical problem occurs before the mesh reaches its rasterization limit. The earlier neutral blue-grey swatch reflected the exterior environment as a rough dielectric, putting bright spots on a knee in the shadow of the panel. A projection from the left glasses camera at 21° vertical field of view showed a strong seam over a smooth, faintly checked surface. At 4° the two orthogonal periodic functions resolved as a grid.

The first candidate uses the [Estevez and Kulla Charlie distribution](https://blog.selfshadow.com/publications/s2017-shading-course/imageworks/s2017_pbs_imageworks_sheen.pdf#page=1) in the shared cabin formulation. Its analytic cosine-weighted hemispherical integral and fit live in [the cockpit experiment](../cockpit/cloth.py). This separates light from above, light from below, direct visibility and the fitted cabin diffuse transfer. A deliberately conservative 0.75 directional-reflectance bound reserves energy for the fibre lobe. The approximation assumes a locally diffuse sky. The plate of laminated glass, mask and glove leather retain separate materials.

In a fixed 1,280 × 720 calibrated pilot view, azimuth −13°, elevation −63°, no temporal accumulation, the interior of the left pocket at x 555–689, y 205–360 measured 33.35 ± 3.70 display luma codes before the change. The Charlie-only run measured 26.23 ± 2.16. Including cabin transfer gave 27.37 ± 2.20. Removing the stray highlight revealed the need to model yarn direction and actual uneven surfaces in shadow. This comparison checks the model under one shadow condition. It gives no absolute reflectance calibration.

Using matched aircraft pipelines and geometry, 28 pairs on the RTX 4060 at 1,920 × 1,080 gave median paired draw deltas of +12.3, −1.0, −6.1 and −4.1 microseconds for tub, pocket, zoom and sling respectively. The tub run had a p99 outlier above 800 microseconds and needs a longer comparison. The other three views had p99 deltas of +10.2, −2.0 and +4.1 microseconds. The branch replaces a probe and GGX evaluation with a sheen response and local transfer.

### Twill resolution

The [UNIDO manual on textile design, page 132](https://downloads.unido.org/ot/47/91/4791172/00001-10000_07913.pdf#page=132) gives a cotton gabardine example with 120 ends per inch, 66 picks per inch and two-over, two-under interlacing. This provides a representative density. The surviving garment has no calibrated yarn count. [Multi-scale surface cloth](https://sites.cs.ucsb.edu/~lingqi/publications/paper_sig24cloth.pdf#page=2) and the [2025 ray-wave model](https://research.nvidia.com/labs/rtr/publication/yu2025realistic/) identify close-up variation among plies, relief and aggregate scattering as separable issues. The flight renderer approximates those three issues in a bounded working set. Dense opaque cotton under moving cabin illumination does not use a wave solver or a transmissive fabric model.

A 256² periodic cell holds 32 ends by 32 picks. Each end and pick owns its own twist and wander phase. Warp and weft crest in opposite phases. The visible envelope contributes its linear dye multiplier, physical slopes and squared slope. A full chain of box-filtered levels takes 349,524 bytes. This uses the first moments and scalar variance idea from [LEAN](https://userpages.cs.umbc.edu/olano/papers/lean/), with a single [surface gradient](https://jcgt.org/published/0009/03/04/) for yarn relief and gathered cloth. The averaged imprint of short fibres preserves local variation without a changing random seed. The larger, coarser webbing uses the same tile at a different density.

Let V be the slope variance after filtering. A small-slope, azimuthally symmetric residual gives a second moment of the unresolved normal with axial component 1/(1+V) and each transverse component V/(2+2V). Applying that moment to sin² θₕ gives the resolved Charlie factor times 1−1.5r, plus r, where r=V/(1+V). The additional term integrates over a uniform diffuse hemisphere to (1−u+u log u)/(1−u)² at u=N·V. The rational fit in √u has a maximum sampled absolute error below 0.00056 in 100,001 samples. This accounts only for unresolved azimuth-averaged relief. It approximates the visibility term at the resolved normal and omits the anisotropic covariance.

The first table generator took a median 2.87 ms and p95 3.22 ms. Factoring circular twist into longitudinal and transverse terms dropped these to 0.878 and 0.920 ms in a pinned 64-build test. The atlas mean slope was within 0.0007 of zero at all levels. Its mean square changed from 0.12452 to 0.12205 after all quantized mip levels. The pocket crop at 4° field of view changed in average display code from 30.26 to 30.59, while mean absolute adjacent-pixel difference changed from 1.22 to 3.20. The fabric is visible under shade and tapers toward its mean at wide fields of view.

The first tile sampled in 36 matched 1,920 × 1,080 pairs measured median paired draw deltas of −2.0 µs at forward, +29.7 µs at the 21° pocket, +14.3 µs at 4° and +32.8 µs at the oblique shoulder view. At these counts the 99th-percentile differences varied from 2 to 722 µs under shared load. Geometry was unchanged. These microbenchmarks isolate the shader including the updated scattering.

### Panel construction

[AP 1182E Volume 1 §1 Chapter 3](https://scottbouch.com/rtfm/uk/sequential/ap/1182e/v1/s1/ap1182e-v1-s1-c3-al69.pdf#page=1) and the [surviving 22C/1141 overall](https://www.militariazone.com/overalls/original-1950s-raf-overalls-lightweight-1951-pattern-flying-suit/itm47434) show the broad left glove pocket and two narrow pencil sleeves, one diagonal above the right knee. The photographed front pocket spans approximately 275 × 300 pixels. A fold about 50 pixels below the mouth and narrow paired returns run down its sides. On the seated pilot, the corresponding cut panel measures 118 × 132 mm with a 20 mm return.

Each cut panel binds the bearing seam and folded returns to the original triangles using barycentric coordinates, including the blend weights from the garment. This keeps the seam attached through the knee bend. A 3.2 mm lockstitch sits in a puckered pressure channel. The [Coats technical guide](https://www.coats.com/en-us/info-hub/eliminating-seam-puckering) and [AMANN account of thread tension](https://www.amann.com/knowledgehub/learn/deep-dives/sewing-seam-technology/how-to-prevent-seam-puckering/tension-puckering/) describe the mechanisms. Thread spacing and profile are visual estimates. The new faces and edge returns added 854 vertices, 1,192 triangles and 55,296 bytes. The first version with raised pockets passed all 81 GPU motion poses with no inverted faces.

[Persistent wrinkles in cloth animation](https://arxiv.org/abs/2502.13491) studies wrinkles left by the duration of a bend, including prolonged sitting. [Offset geometric contact](https://graphics.cs.utah.edu/research/projects/ogc/Offset_Geometric_Contact-SIGGRAPH2025.pdf#page=14) motivates checking actual surfaces after displacement. The cockpit has a single seated rest pose and a small range of pedal travel. A fan of compressed profiles is built once on the rest shape. Its local scale follows limb curvature and fabric slack. Each ridge integrates to zero cross-sectional area over the unbounded profile. Extra fullness at the boot and hip is independent of the knee fold. Subsequent poses transform this existing crease memory. The approximation has no evolving plastic history. In the private model, signed triangle tests over 25 pedal positions found 0 of 22,100 front-panel triangles intersecting the supporting fabric, including the fixed sleeve. No hard seat intersections occurred. The moving controls and hands remained clear in 729 stick positions and 81 throttle positions. The minimum sampled lateral gap to the moving stick was 13.97 mm. Fitting the knot normals to neighbouring chord directions consumed 287 µs median thread CPU for both trouser legs including applied pockets. Repeated evaluation of the old smooth shape took 507 µs for the simpler geometry.

### Harness

[AP 4288N §6 chapter 1](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c1.pdf#page=3) and [chapter 6 figure 1](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c6.pdf#page=2) locate the ZF safety harness alongside the separate pale parachute webs. The photographed starboard web carries upright lettering. Each strap now has a rounded selvedge, a continuous length chart and distinct folded sections. The two dark webs pass through rounded frames and over cylindrical rollers. Their tails return through keepers. Independent triangle checks found no contacts between the rollers and straps or between the two adjacent straps. The check informed a narrower run near the rear attachments. The jacket and sleeve fabrics still overlap under arm pressure. These are modeled as compressible layers. They do not simulate mutual contact dynamically.

At the narrowest field, the [ENFSI fibre examination guide, page 50](https://enfsi.eu/wp-content/uploads/2022/07/BPM-for-the-Forensic-Examination-of-Fibres.-ENFSI-BPM-THG-04.-final-version.pdf#page=50) gives a cotton width of 10 to 20 µm. Two short, tilted fields on the warp and weft approximate staple variation near that scale. They fade once a pixel exceeds 51 µm on the fabric. The needle turn also has finite width. In the first close pass large rectangular dots interrupted the seam. A smooth profile now averages to its integrated coverage under minification.

The final pilot has 23,112 vertices, 30,828 common triangles and 8,176 additional exterior triangles. The mesh occupies 1,577,424 bytes. The one additional image takes 349,524 bytes of texel payload and one descriptor at slot 17. Hardware allocation rounding is separate. All generation runs at startup. The final generator measured 0.899 ms median thread time over 64 builds on a shared core. Its output converges from an average linear tint of 1.0054 to 1.0000 in the coarsest level. The ordinary pilot test checks tonal drift within a single code step, loss of resolved slope energy and preservation of mean squared slope.

Reproduce the 1280 × 720 stills and the paired 1080p pilot draw test from the project root using these commands.

```sh
make -f Makefile -f research/pilot/lab.mk build/pilot build/pilot-shot build/pilot-cost build/pilot-motion
build/pilot
tools/validate build/pilot-motion
PILOT_WIDTH=1280 PILOT_HEIGHT=720 tools/validate build/pilot-shot /tmp/crew- wide jeans thread weave sling buckle
build/pilot-cost 100 forward tub zoom
```

The shot names correspond to the actual glasses rig. Zoom uses a 4° vertical field, thread targets the outer stitch at the same field, and weave gives the 1° horizontal stop at 16:9. The cost test skips both pilot ranges on control frames and preserves baked illumination. The measured difference includes occlusion of more distant surfaces, so its sign can change with viewing direction.

The clean integrated build rendered eight native 1,280 × 720 stills under Vulkan validation and passed 81 pilot motion poses with 369,360 rigid-position checks and zero face inversions. The minimum console clearance was 2.72 mm. The independent seat test cleared 25 poses. The full control sweep recorded no leg intersections with the panel, rails, stick, throttle or gloves.

In a 16-pair 1080p run on the busy RTX 4060, the median paired caster cost of the entire pilot was 27.5–29.2 µs across forward, tub and 4° views. The paired median additional aircraft draw time was 61.4 µs for the tub and 992.3 µs at 4°, where the pilot occludes the cabin and fills the frame. The forward run was inconclusive. The independently sorted forward medians were 2,358.3 and 2,376.7 µs, while individual paired deltas were bimodal and gave a median of 1,418.2 µs. The 95th-percentile paired differences for forward, tub and 4° were 2,427.9, 1,094.7 and 1,043.5 µs. Sixteen pairs are too few to distinguish a 99th percentile from these tails. The earlier shader isolation values and this whole-pilot experiment use different controls and engine revisions.
