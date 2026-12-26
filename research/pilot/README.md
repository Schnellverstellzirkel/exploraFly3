# The Wyvern pilot

The reference date is late 1955 to 1956. This is an original, anonymous Fleet Air Arm pilot. The photographs and drawings serve as measurements. The delivered geometry, colours and movement are generated locally from dimensions in metres. The choices of equipment are plausible for that date. A precise stores issue for one airframe and sortie would need a primary record.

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
