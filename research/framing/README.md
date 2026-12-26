# Wyvern S.4 hood and windscreen

This study targets the later 813 Squadron appearance of 272, VZ749. The code creates physical mesh geometry once at startup. There is no reference imagery in the renderer.

## Which hood?

* [Air International, January 1997, caption for VZ749](https://aviadejavu.ru/Site/Crafts/Craft20546.htm) places the aircraft with 813 Squadron from November 1956. [The deck photo](https://aviadejavu.ru/Images6/AN/AN97-1/37-2.jpg) and [the Air-Britain printing](https://aviadejavu.ru/Images6/MI/MI98-2/47-2.jpg) appear to be the same exposure. They show a pale rear hoop and a solid-looking aft portion. [A formation photograph with the same code and serial](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) gives a separate view. The camera angles limit exact placement. The photograph's provenance is incomplete.
* [The photograph of adjacent serial VZ748 and its caption](https://www.airhistory.net/photo/505646/VZ748) describe the reinforced hood. [The S.4 development summary](https://www.britisharmedforces.org/ns/ns/raf/nat_wyvern31htm.htm) describes the flat windscreen modification. [Tom Cleaver's historical notes](https://modelingmadness.com/review/korean/gb/cleaverwyvernpreview.htm) distinguish the earlier outer curved screen from the flat plate. [Mike Badrocke's cutaway reproduced with Air International](https://aviadejavu.ru/Site/Arts/Art62350.htm) identifies the armoured light, wiper, rail and hood latch. These are configuration references. None provides manufacturing dimensions for this aircraft.
* [A.P. 4272C-P.N., January 1955, Part I §§33–37 and 48(ii)](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf) places the hand recess and yellow external hood release on the port side, the spray nozzle ahead of the screen and the E2a stand-by compass high on the starboard frame. The same text identifies a wiper for WL885. The parked wiper here represents the later S.4 arrangement. Fit to VZ749 specifically remains uncertain.
* [A.P. 1275B Vol. 1 Section 10 Chapter 8](https://scottbouch.com/mcfs/lightningt5t55/docs/ap1275b-vol1-sect10-chap8-al6-apr57-magnetic-compasses-e2-types.pdf) describes the E2 family. [A surviving instrument](https://mullardantiques.co.uk/products/type-aircraft-e2a-air-ministry-raf-emergency-compass-6b-2754-in-its-transit-case) measures approximately 44 mm across × 50 mm high. The shelf meets the base of the cockpit module's instrument at (0.183, 0.319, 1.543) m. Cockpit wall controls belong to the cockpit module.
* [Wyvern pilot Bob Edward's account in Fleet Air Arm Boys, vol. 2](https://dokumen.pub/fleet-air-arm-boys-volume-two-volume-two-strike-anti-submarine-early-warning-and-support-aircraft-since-1945-true-tales-from-royal-navy-men-and-women-air-and-ground-crew-2-9781911667179-1911667173.html) mentions a mirror. Its exact position and curvature are estimates. The convex face looks past the pilot's left side.

* [The July 1953 photographs, A.P. 4272C-P.N. Part VI, figures 1 and 3](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed1/ap4272c-pn-ed1-p6.pdf) guide the cable, rollers and warning plates inside the guide. The cockpit module owns the controls and legends. The canopy assembly supplies the supporting sheet, paired-screw clips, rollers, hand recess and external release.

## How high is the sliding hood?

The initial model continued the clear plastic all the way down to the opening cut in the elliptical fuselage. Registered photographs showed that the bottom of the window was consistently 7–12 pixels too low. Earlier changes to the lettering could only move the markings below it. The revised assembly separates the straight sliding moulding from the changing fuselage section. A double-sided metal skirt, guide, stops and shoes connect the two. The external release projects 3.4 mm from the actual port section, ahead of the step.

I used three scans with visible front and rear bows. The [fuselage study](../fuselagefit/README.md) supplies fixed perspective cameras in body coordinates. The five small camera files here freeze those fits for reproduction. No images or appearance data are shipped. I read the visible top and lower corner of each bow on the original plates. I projected the corresponding physical points through the same cameras, without recentering on the cockpit. The measured residual is the Euclidean image distance in native pixels, with vertical error also reported separately.

I varied the stations along the roof and the height of the sliding lip. The final side elevation is z = 1.222 − 0.050 y in metres above the propeller shaft. The aft hoop moved from y = −0.76 to −0.70 m. The fixed front bow now follows y = 0.394 + 0.012 sin(πt), with the moving hoop 51 mm behind it. Moving the aft hoop farther forward would crowd the ejection seat. These are geometric estimates. The three scans informed the fit and contain different airframes and camera uncertainties. The two additional views have earlier hoods and test the front only.

| Source and landmarks | Radial RMS before → after, px | Vertical RMS before → after, px |
|---|---:|---:|
| [WN334 port, 22 February 1956](https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg), four | 17.77 → 10.45 | 9.34 → 2.96 |
| [VZ796 over HMS Eagle](https://aviadejavu.ru/Images6/MI/MI98-2/33-1.jpg), four | 12.02 → 6.73 | 6.35 → 2.91 |
| [VZ749 in formation](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg), four on upper aircraft in photograph only | 10.07 → 8.15 | 8.22 → 3.05 |
| Combined late fit, twelve | 13.68 → 8.58 | 8.07 → 2.97 |
| [VZ751 in Jane's 1954](https://aviadejavu.ru/Images6/JS/Janes54/211-1.jpg), two | 13.26 → 8.23 | 6.70 → 6.77 |
| [VZ753 at Ford](https://aviadejavu.ru/Images6/MI/MI98-2/50-1.jpg), two | 11.10 → 6.62 | 6.61 → 5.78 |
| Earlier hoods, four | 12.23 → 7.47 | 6.65 → 6.30 |

The largest remaining error is longitudinal. All four points are 7–11 pixels farther aft on WN334. The VZ749 photograph places all four points 5–10 pixels in the opposite direction. A uniform fore-aft translation would make one of those worse. The two VZ751 heights also deteriorated slightly. The observations support the smaller opening and raised lower edge more strongly than an exact body station.

## What was bending the reflection?

Connecting the arch and curved sill directly made a warped central light. As a diagnostic I sampled the old surface over a 101 × 51 parameter grid and fitted z = m y + b by linear least squares. The fit was z = −0.607328 y + 1.860583 m. Normal distances to that plane had 39.48 mm RMS and maximum 92.70 mm. Mean angle between the surface and fitted normal was 33.19°. Those numbers describe the geometry before shading.

The new armoured light has a 304 mm wide rounded opening on z = 1.95 − 0.665 y. The surrounding metal varies in section. The seal and the glass meet at the same vertices. The pane carries a single physical normal, and the parked wiper rides its plane. Each side of the casing seats fasteners directly in the triangulated support. A clearance test clips the frame to the symmetry plane above the arched instrument shield. An earlier, steeper prototype let that shield protrude through the bezel. The final minimum centre clearance is 9 mm.

The triangular quarter lights had a separate problem. A rectangular grid terminating in a collapsed row made a fan of highlights at the shared tip. The [survey of multi-sided patches](https://salvi.chaosnet.org/texts/survey.pdf), [triangular Coons interpolation](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0231617) and [2025 review of transfinite elements](https://link.springer.com/article/10.1007/s11831-025-10351-3) discuss interpolating complete boundaries and the challenges of degenerate mappings. This window has one curved arch, one upright, a rail and a shared tip. A simple boundary-preserving construction suffices.

Let A(t) be the arch, B(v) the rail and C(v) the upright, with B(1) = C(1) = P. Set D(t) to the departure of A from its chord. The implemented surface is

    S(t,v) = (1−t) B(v) + t C(v) + (1−v)² D(t).

At v = 0 the surface equals A. At the two ends of A the correction vanishes. At the tip, the derivative along t divided by (1−v) tends to B′(1) − C′(1), independently of t. The other derivative tends to (1−t) B′(1) + t C′(1). Their cross product therefore has one limiting direction. Linear attenuation leaves a term proportional to D′(t), producing the fan. Fourteen triangular rows end with one tip vertex. A single computed side supplies both windows by symmetry.

On the revised supports, keeping all three boundaries fixed, the largest interior displacement from the linear construction was 8.23 mm. The smallest dot product between old and new normals was 0.962 on a 101 × 101 parameter grid, excluding the tip. Among 65 directions across each row the greatest pairwise normal difference was as follows.

| v | Linear attenuation | Quadratic attenuation |
|---:|---:|---:|
| 0.90 | 26.948° | 2.891° |
| 0.99 | 25.581° | 0.292° |
| 0.999 | 25.434° | 0.029° |
| 0.9999 | 25.419° | 0.003° |

## Clear hood, mirror and fasteners

The clear hood follows the parent elliptical loft. At each station the lower cutoff is the inverse sine of the lip height relative to the ellipse. Only the remaining arc is tessellated. For half-width a and centre z₀, the vector (a² − x², 0, −x(z − z₀)) is an ellipse tangent up to positive scale on that arc. Its cross product with the longitudinal derivative supplies normals independent of how the edge is trimmed. This avoids repeated evaluations of a full two-parameter patch. Forty intervals across the arc and twenty along it retain 861 vertices. An independent finite-difference test gave 0.147 µm worst edge error and about 0.000006° maximum vertex normal error after float packing.

[Rotation-minimising frames](https://i.cs.hku.hk/~gfxgroup/publications/pdf/Robust%20computation%20of%20rotational%20minimizing%20frame%20for%20sweep%20surface%20modeling.pdf) are useful for curved runners and hoops. The existing builder transports each profile by double reflection. Front seals use closed loops with shared edges. A single pole at each aft tip avoids collapsed triangles. Fasteners use low domes with hidden backs omitted. Inner screws leave a physical slot between two half heads.

The convex mirror is a 310 mm radius spherical segment in a rounded housing. [Specular reflection](https://www.pbr-book.org/3ed-2018/Introduction/pbrt_System_Overview) gives an independent accuracy test. At a sphere vertex the normal is (position − sphere centre) / radius. Interpolating that affine relation and normalizing recovers the radial normal at the triangle hit. There is still a position error relative to hitting the true sphere along the same ray. Across 7,200 samples including five eye positions, reflected directions differed from a true ray–sphere intersection by 0.0266° RMS and 0.1113° maximum. The mirror has a separate polished finish using an aluminium reference from [Filament's material tables](https://google.github.io/filament/main/filament.html). Its position, aim, radius and normal are shared in `framing.hpp`. These tests check geometry only. Reflected scene visibility and radiance are renderer concerns.

## Geometry and memory

[GPU geometry guidance](https://developer.nvidia.com/blog/?p=22555) stresses vertex reuse and avoiding degenerate triangles. [CuRast, Computer Graphics Forum 2026](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70538) addresses much larger geometry loads. For this single airframe a compact indexed mesh in the existing device-local aircraft buffers preserves the normal draw and shadow paths. The geometry itself adds no texture, descriptor, pipeline, draw or per-frame CPU allocation.

| Geometry | Vertices | Indexed triangles | Packed bytes |
|---|---:|---:|---:|
| Initial glazing and two temporary track rods | 2,392 | 4,388 | 167,472 |
| New frame and three windscreen lights | 4,997 | 5,427 | 304,980 |
| Trimmed clear hood | 861 | 1,600 | 60,528 |
| Net change | +3,466 | +2,639 | +198,036 |

The byte counts include 48 bytes per vertex and three 32-bit indices per triangle. They represent logical buffer payload, independent of allocator padding, transient upload staging or cache behaviour. Glazing alone fell from 4,352 to 2,032 indexed triangles. The full assembly passed tests for unit normals, winding, finite extents, zero degenerate triangles, 40 coincident seal edges, 84 quarter-window boundary samples and 63 of 63 clear central rays through the new frame. All three standard camera mount checks also passed. The release and wiper remain static, and the hood is in its closed in-flight position.

## Measured cost

The offscreen Vulkan test ran on a GeForce RTX 4060 Laptop GPU. Each row represents 40 warm-up frames and 200 measured frames. The camera, airframe and light are held fixed while the propellers move. Both variants use the same shaders. The benchmark changes the geometry alone. Columns give the median, p95 and p99 in milliseconds. The last column sums the two timestamps on each frame before taking percentiles. It excludes unrelated renderer stages.

| View and order | Hull shadow | Wyvern draw | Paired total |
|---|---:|---:|---:|
| Inside 1920 × 1080, initial | .0711 / .0885 / .1387 | .4372 / .5417 / .7188 | .5078 / .6241 / .8064 |
| Inside, fitted | .0718 / .0888 / .0923 | .4495 / .5079 / .8018 | .5208 / .5863 / .8726 |
| Inside, fitted | .0622 / .1871 / 1.8301 | .4280 / .4813 / 2.3337 | .4926 / .9511 / 2.3965 |
| Inside, initial | .0620 / .0647 / .1096 | .4280 / .4618 / .4772 | .4909 / .5305 / .5686 |
| Pilot 800 × 512, initial | .0578 / .0591 / .0604 | .1475 / .1495 / .1516 | .2053 / .2088 / .2107 |
| Pilot, fitted | .0586 / .0598 / .0653 | .1485 / .1526 / .2775 | .2072 / .2292 / .3349 |
| Pilot, fitted | .0589 / .0605 / .0642 | .1476 / .1516 / .3420 | .2069 / .2121 / .7107 |
| Pilot, initial | .0580 / .0596 / .0600 | .1475 / .1526 / .3645 | .2054 / .2114 / .4234 |

The change in the average of the two run medians was +7.35 µs inside and +1.70 µs in the pilot close-up. The 1080p median varied more than the estimated overhead between repeated runs. One fitted run reached 2.40 ms at p99. The shared workstation and variable tails limit attribution. This experiment provides no full-frame performance guarantee.

On the Ryzen 7 7840HS, pinned to logical CPU 14, the trimmed hood took 114 / 125 / 146 µs at median / p95 / p99 to construct. The full 48 × 24 rectangular patch took 502 / 664 / 978 µs under the same conditions. The timers cover 128 batches of eight builds with output capacity already reserved. These are construction costs paid at load.

## Follow-up experiments

Two candidates were tested privately after the release freeze.

1. The release geometry can admit a thin bright line just above the mirror. Translating the rubber seal parallel to the aircraft axis leaves it too low on a rising roof. The experiment evaluates the elliptical hood 32 mm farther aft at each station and increases the rubber half-section to 15 × 11 mm. The independent ray test samples 54 gaps between mesh stations, 15 points per chord and five eye positions. The release missed 48 of 4,050 rays. The curved seal missed zero with the same triangle count. The `framing-seal` diagnostic reports the two constructions and the installed geometry separately.
2. The two sides of the metal skirt have the same section and the inner sheet is a constant lateral offset. Sharing the derivative across four faces and using the direct planar channel normal avoids redundant loft queries. A side-by-side build compared indices and all packed attributes. No element differed. Two runs of opaque construction gave medians 253.85 and 253.76 µs with the release implementation and 145.15 and 146.29 µs in the candidate. The corresponding p95s were 302.23 and 269.26 µs versus 154.29 and 157.85 µs. The corresponding p99s were 643.49 and 417.84 µs versus 491.36 and 198.15 µs.

## Reproduction

From the repository root, build the additional test programs with the project toolchain. On a shared machine use the project's reserved CPU and GPU queues.

```sh
lab=research/framing
d=build-framing
make -s -j2 -f Makefile -f "$lab/lab.mk" -f research/fuselagefit/lab.mk BUILD="$d" \
    "$d/framing" "$d/framing-window" "$d/framing-register" "$d/framing-seal" "$d/mounts" "$d/wyvern" \
    "$d/framing-before" "$d/framing-after" "$d/fuselage-shot"
"$d/framing" bench
"$d/framing-window"
"$d/framing-register" "$lab/cameras"
"$d/framing-seal"
"$d/mounts"
"$d/wyvern"
tools/validate "$d/fuselage-shot" "$lab/cameras/WN334-side.txt" "$d/wn334.png"
for view in inside pilot; do
    for stage in before after after before; do
        "$d/framing-$stage" "$d/$view-$stage.png" "$view" 1 200
    done
done
```

The optional lab makefile generates the old window assembly and extra timestamp reporting under the chosen build directory, keeping the production files intact. The survey render uses the ordinary aircraft, lens and terrain. Lighting, markings, aircraft configuration, colour processing and the background are unconstrained in the photographic comparison. Terrain is adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

The registered WN334, VZ749 and VZ796 captures passed Vulkan validation. The maximum difference between the game lens and the frozen camera equations was below 0.00006 pixel across projected mesh vertices. Use a consistent build for comparisons. During concurrent development an isolated preview combined stale object files with a changed terrain layout and crashed on load. Another preview used a shader with a newer binding layout. Rebuilding the dependent objects and freezing each executable with its matching shaders resolved both issues. Failed runs are excluded from the timing table.
