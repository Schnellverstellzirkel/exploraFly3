# Wyvern S.4 cockpit

The opaque cabin is one indexed draw from the aircraft's immutable device-local mesh. A separate crystal plate on the Mk.4E housing is part of the existing glazing draw. The control stick, throttle and pedals animate in the vertex shader. Gauge readings use the same 128-byte aircraft push data as the rest of the model. There is no per-frame CPU rasterization, instrument camera or additional framebuffer for the instruments.

The cockpit represents an interpretation of a service aircraft for a flight game. It does not implement aircraft operating procedures. The historical sources are photographs, instrument manuals and limitations. The dimensions derived from photographs and many finishes are estimates. All meshes and chart programs were authored for this project. The references and user photographs stay outside the distribution. Test views containing the terrain include derived data © Kartverket, [CC BY 4.0](../../assets/SOURCES.md).

## Which panel belongs here?

[Air Ministry A.P.4272C Part VI, first edition Fig. 2](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed1/ap4272c-pn-ed1-p6.pdf) shows the central six on a shock-mounted plate, two swept side banks and separate lower shelves. The [1955 edition](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p6.pdf) reuses the front photograph with different callouts. The [RAF Historical Society Journal 37, p.40](https://www.rafmuseum.org.uk/documents/Research/RAF-Historical-Society-Journals/Journal-37-Seminar-Flight%20Safety.pdf#page=40) confirms the clockwise sequence of the six. [Part I](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf) identifies the port radio altimeter, the contacting altimeter, the Mk.4B compass indicator and the E2a standby unit on the starboard arch. [Part II](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p2.pdf) supplies the engine limits.

The [independent registration and clearance study](../cockpitmatch/README.md) records the source coordinates, original and revised fit, projected error by group, two editions, three camera models, moving controls and limits of a single frontal photograph. I used the [Smiths D.M.4](https://scottbouch.com/rtfm/manufacturer/smiths-kh/manuals/dm/dm4.pdf) case envelope to constrain scale. The 42 mm instrument has an 82.66 mm square flange, 68.88 mm aperture and 31.71 mm bolt offsets. The period analogues are 82.55, 69.85 and 31.43 mm. The small [E2a](https://scottbouch.com/mcfs/lightningt5t55/docs/ap1275b-vol1-sect10-chap8-al6-apr57-magnetic-compasses-e2-types.pdf) is a separate rotating card behind a 32 × 17 mm window on its own shelf.

The blind flying panel origin is (0, .553, 1.052) m in aircraft axes. A negative 18° pitch inclines its top forward. The side banks sweep ±58° and rise by half the additional outward travel beyond 40 mm. Compared with lowering the centre assembly, the raised outer edges preserved the upper coaming connection, windshield clearance and sight lines over the stick. The revised 12 wing centres had 46.38 px median residual in the 982 × 836 inspection crop, down from 78.60 px. The six central gauges had 4.66 px median residual. The largest geometric uncertainty remains the fore/aft position of the lower shelves and the unknown camera in the archive photograph.

The assembled model covers the [console and tub](../cockpitframe/README.md), [controls](../controls/README.md), [seat](../seat/README.md), [sight hardware](../sights/README.md), [pilot](../pilot/README.md) and [airframe](../wyvern/README.md). The sight is a physical housing and optical element only. The shared motion equations in [cockpit_motion.glsl](../../shaders/cockpit_motion.glsl) preserve lever lengths by applying the shortest rotation carrying the vertical axis onto the measured displacement. The 600 mm stick pivots at (0, .145, .497), the 140 mm throttle at (−.292, .056, .862) and the pedals travel 53 mm fore and aft. The pilot uses those same offsets. The throttle follows the command. Torque and rpm follow the engine after its lag.

## Which indications are live?

| Displays | Source and assumptions |
| --- | --- |
| Airspeed, Mach, vertical velocity | Ideal compressible pitot speed in knots, model TAS divided by standard-atmosphere sound speed and vertical m/s converted to thousands of ft/min. The clockwise speed spiral changes rows after 350 knots. |
| Horizon, heading, turn and slip | Bank and pitch from the aircraft axes, true heading, beta and heading rate. No magnetic variation, individual gyro drift or acceleration error. |
| Altitude and radio height | Geometric altitude drives three hands. Radio height uses the terrain clearance input. Missing clearance parks the hand. It switches scales automatically above 400 ft, where the original used a selector. A nominal 75 ± 5 ft band controls the amber, green and red lamps. |
| Engine and services | Propeller rpm times 6.5 estimates shaft rpm. Torque is an estimate based on a 3,670 hp scale, power command after lag, density lapse and the 11 to 11.25 hp per psi factors at 7,800 to 8,000 rpm in Part I §12. Oil, fuel pressure, jet pipe temperature and charging status are simplified quasi-steady readings. |
| Other systems | Fuel quantities use nominal capacities of 278, 58 and 190 Imperial gallons. The model has no independent tank depletion, pressure regulators, trim tab or gear extension system. Pneumatics, oxygen, trim, flap and undercarriage indications depict nominal conditions. Thermal history, failures and pilot-selectable test modes are omitted. |

The primary [A.P.129 radio altimeter description](https://scottbouch.com/rtfm/uk/sequential/ap/129/v1/ap129-v1-p2-s5-c4.pdf) determines British lamp order. [AN-08-10-265](https://www.blunham.com/Radar/SignalsMuseum/PDFs/MiscOther/RadioAltimeterAPN-1.pdf) Figs. 1 and 25 support the opposing knob positions and the two scales. Its lamp order differs. The [measured scales](../cockpitmatch/scales.csv) include 56 anchors on the Wyvern and period analogues. Printed ticks and moving pointers use [the same breakpoints](../../shaders/cockpit_scales.inc).

[The Vulkan sweep](indicators.cpp) compares 262,144 readings per function with double interpolation of the independent table. It includes both sides of the radio range transition and the parked position. Maximum angular discrepancies across seven functions were 0.0000519° on the RTX 4060 Laptop and 0.0000538° on the Radeon 780M. This measures numerical implementation. Reading uncertain surviving photographs can cost several degrees.

## A camera that clears its own mount

The left-temple camera sits (−69, 21, 19) mm from eye centre, 8.3 mm inside the visor in the neutral pilot study. [eyewear.hpp](../../engine/eyewear.hpp) rotates that offset about a point behind the eyes. Near downward limits the optical axis can continue while lens travel smoothly approaches its limit. The near-plane corners fit within a 29 mm sphere through the calibrated field. [The mesh query](clearance.cpp) checked 61,009 one-degree yaw/tilt samples on a neutral pilot and the glazing, excluding the hidden head. The sampled minimum was 37.039 mm at the seat at yaw −141° and tilt +13°. The neutral clearance was 98.856 mm. The angular derivative of lens travel is bounded by one, so two half-degree steps times the lever arm bound loss between samples by 1.429 mm. This leaves 6.610 mm of margin with the revised seat. The study excludes stabilization and limb motion.

## Motion at a fraction of a pixel

A conventional [cockpit texture region](https://developer.x-plane.com/article/obj8-file-format-specification/) is a useful baseline for dynamic gauges. This aircraft has fixed charts and moving hands. Separating them lets the lettering and tick marks use static area mips while the moving edges receive an analytic filter. [Distance fields](https://steamcdn-a.akamaihd.net/apps/valve/2007/SIGGRAPH2007_AlphaTestedMagnification.pdf), [multichannel distance fields](https://github.com/Chlumsky/msdfgen), [vector glyph dilation](https://terathon.com/blog/glyph-dilation.html) and [prefiltered lines](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-22-fast-prefiltered-lines) informed the comparison. A single filter for the whole dial blurs small print and quantizes a moving hand.

The projected box pixel along the shaft's normal is the sum of two uniform intervals of widths A and B, with A ≥ B. Its density has a plateau and two ramps. For nonnegative distance t from the centre, the remaining tail probability is

    u = clamp((A+B)/2 − t, 0, B)
    P = (max(0, (A−B)/2 − t) + u²/(2B)) / A

The B → 0 limit follows from the first term. Evaluate the signed tails at the two stroke boundaries and subtract. This avoids cancellation when a thin shaft almost disappears into the background. In [524,288 polygon-clip checks](coverage.cpp), the oblique subset had RMS area error 0.06172 for the longer screen derivative, 0.04449 for fwidth, 0.01287 for the Euclidean derivative norm and 0.000000017 for the integral. The measured maximum was 0.000000219 on CPU, below 0.000000216 on both GPUs. Only straight strips have this guarantee. Needle tips, counterweights and cast shadows remain approximations.

## Lighting and materials

The neutral [directional visibility bake](../aircraftlight/README.md) supplies a local sky moment. [Precomputed radiance transfer](https://cseweb.ucsd.edu/~ravir/291/2015/papers/p527-sloan.pdf) explains its low-frequency scope. Occluded points still receive reflected light from nearby surfaces. I compared omitting this contribution with an estimate from actual neutral-cabin albedos and geometry, inspired by [real-time multi-bounce visibility](https://www.activision.com/cdn/research/PracticalRealtimeStrategiesTRfinal.pdf). The upper and lower diffuse terms for visible fraction V are

    upper = (1−V) (0.0013 + 0.0433 V)
    lower = (1−V) 0.0098 V

The [independent CPU tracer](bounce.cpp) sampled 640 eye-visible positions × 384 cosine rays for fitting. A second 1,280 × 768 sweep on revised geometry gave held-out RMS 0.00309 versus 0.00826 for the omitted upper term, 0.000711 versus 0.00161 for the lower. The sun's contribution to bounce is hemispherically averaged. Narrow reflections and transmitted light through the canopy remain approximations.

Part I p.27 specifies four red and two ultraviolet lights. The three pairs are dimensioned fixtures at the brow, side shelves and windshield arch. Their placements and dimmer are estimates. [July 1954 Flying Safety](https://www.safety.af.mil/Portals/71/documents/Magazines/FSM/1950s/195407%20-%20FlyingSafetyMagazine.pdf#page=23) supplied a 0.02 foot-lambert reference, about 0.0685 cd/m². [ARC CP 36](https://aerade.cranfield.ac.uk/bitstream/handle/1826.2/49/arc-cp-0036.pdf?isAllowed=y&sequence=1#page=23) discusses red floods and ultraviolet-excited markings. [The photometric fit](photometry.py) uses inverse square attenuation, incidence, a cosine-squared beam and a nominal red/UV split. [A ray check](lamps.cpp) of 22 visible instrument centres predicted 0.0368 to 0.0844 cd/m², mean 0.0616. Shader lights use the unoccluded fit and automatic dimming between 10 and 240 lux. They are off in daylight. Warning lamps have separate luminance control. This is an illustration of a night panel, without a measured spectrum or a complete cabin transport solution.

The main painted surfaces share the [aircraft finish](../../shaders/enamel.glsl) and use GGX with normal variance filtering. [Filtered distributions of normals](https://research.nvidia.com/publication/2016-06_filtering-distributions-normals-shading-antialiasing) and the [Filament material treatment](https://google.github.io/filament/main/filament.html) describe the aliasing and roughness issue. For woven material I used the [Imageworks Charlie model](https://blog.selfshadow.com/publications/s2017-shading-course/imageworks/s2017_pbs_imageworks_sheen.pdf) at exponent two with Neubelt visibility. Its directional hemispherical reflectance under uniform incident light reduces to

    R(v) = integral over 0 ≤ u ≤ 1 of u (1−(u+v)/2) / (u+v−uv) du

It runs from 3/4 at grazing to 1/12 on-axis. [cloth.py](cloth.py) verifies the analytic expression against 512 × 2,048 angular quadrature at nine views. A rational approximation in √v has maximum error 0.000445 and RMS 0.000030 over 65,537 samples. Pilot and seat surfaces can reuse the same lobe without extra tables.

## What is actually visible at two degrees?

The [Mk.9 family airspeed example](https://www.spitfirespares.com/Website%20Products%20426/ASI%2043a%20Large.jpg) has curved paint strokes, a slotted pair of face pins, a round counterweight, fine flutes on the bezel and pebbled black paint. The [RAF instrument examples](https://www.raf-surplus.co.uk/blind-flying-panels-and-instruments.php) show different wear on the climb indicator and turn/slip case. The latter examples are aged survivors. There is no claim that a wartime or museum finish reproduces the condition of a particular service aircraft. I used the Wyvern photograph for the scale calibration and these related instruments for materials and mechanisms.

The baseline close-up exposed a flat dark stripe where a screwdriver slot should be, 10-sided head silhouettes, an unbroken rim, underresolved numerals and a cast mounting plate interpolating visibility across an invisible centre vertex buried under the glass. The rebuilt casing uses a ring with a real central cutout, rounded corners and a small shoulder. Both sides of a domed fastener and the floor and walls of the cut are now geometry. The limiting [BS 57:1951 4BA commercial dimensions](https://www.accu.co.uk/slotted-round-head-screws/370101-SFB-4BA-1-4-ST) are a 0.247-inch diameter, 0.037-inch slot, 0.056-inch cut depth and 0.098-inch raised crown. For a 42 mm instrument the head diameter is 6.274 mm. The cut removes the theoretical peak of the paraboloid. Low-profile console and seat heads keep their earlier height envelope.

[hardware.py](hardware.py) samples original pixels on elliptical annuli and estimates dominant angular frequency by a Hann-windowed spectrum. It also measures median |A−B|/(1+A+B) at horizontal offsets of 0.4%, 1%, 2.3% and 4% of the card radius. With illumination, focus, JPEG noise, crop and projection different, these are structure checks. There was no fitted photo transfer function.

| ASI rim, quadrants clockwise from top | Original | First render | Revised close-up |
| --- | --- | --- | --- |
| Local cycles per turn | 126, 145, 158, 138 | No coherent profile | 138, 142, 152, 143 |
| Peak modulation at those frequencies | 9.0%, 10.1%, 6.4%, 12.6% | 0.6%, 1.4%, 3.1%, 1.3% | 4.2%, 6.7%, 10.5%, 16.5% |
| Card contrast inside the scale, 23–46% radii | .0249, .0372, .0484, .0575 | .0043, .0044, .0045, .0063 | .0047, .0087, .0117, .0141 |

The revised card still has less microcontrast than the flash-lit reference. Projected spacing varies by quadrant under perspective. The physical estimate is 144 grooves around the ASI, approximately 1.6 mm pitch. On a turned surface with fundamental frequency f, the projected box-pixel variance in cycles is (fx²+fy²)/12. Approximating its modulation transfer by the Gaussian with the same second moment gives amplitude A = 2^(-2.3731 (fx²+fy²)). The groove's second harmonic retains A⁴. Lost slope variance goes into GGX width rather than vanishing. The knobs use the same filter with coarser pitch. A second chart on the card moves beneath the outer crystal under oblique viewing. Refraction, air gap and hand height are distinct. A broad canopy term and the locally visible sun determine the position and softness of the needle's shadow.

I compared the design constraints of [discrete glint distributions](https://arxiv.org/abs/2306.05051), [geometric glint filtering](https://igg.unistra.fr/People/chermain/glint_anti_aliasing/), [filtering after shading](https://research.nvidia.com/publication/2024-05_filtering-after-shading-stochastic-texture-filtering) and [geometric scratch models](https://www.cs.jhu.edu/~misha/ReadingSeminar/Papers/Bosch04.pdf). Here a machined repeat is known and the rest of the finish is irregular. The deterministic groove filter uses this known repeat. The irregular case and fastener surfaces sample the [local prepared physical finish maps](../../assets/SOURCES.md). This comparison establishes no cross-engine ranking.

## Base charts, minification and the vector close-up

Each aircraft uploads one 1,024 × 512 RGBA8 chart with six levels, 2,795,520 bytes including mips. Red and green hold two ink planes on eight 256² faces. Blue and alpha use four separate 128² faces in each of the same regions. There are 28 printed charts, including unused options. The installed collection has 23 round front-panel units and two side instruments. The E2a window renders separately. A [marker program](../../engine/cockpit_faces.cpp) generates ticks, lettering and arcs once at creation.

Two taps across the longer projected footprint reduce overfiltering of slanted fine lettering. [The independent filter experiment](filter.cpp) integrates level-zero masks at 24 × 24 subpoints for each of 24,576 footprints in each orientation group. The table shows RMS mask error. The principal axis trial computes the full 2 × 2 singular direction. The implemented approximation avoids that eigensystem and switches off the split near equal derivative lengths.

| Mask filter | Orthogonal | Oblique | Rotated oblique |
| --- | --- | --- | --- |
| Ordinary long-axis mip | .04299 | .05435 | .05138 |
| Implemented two-tap footprint | .02556 | .01698 | .02046 |
| Principal-axis alternative | .02556 | .01698 | .01789 |

The same bitmap could not meet the two-degree inspection requirement. [A gain and offset experiment](magnify.cpp) improved average stroke sharpness on a held-out set, but lost faint single-line detail. Increasing every side fourfold would multiply the affected chart area by sixteen. Instead, the existing texture stores a 16 × 16 spatial index per face in unused BA texels starting at row 416. Row 424 starts a stream of 2 × 2 blocks. Each block gives a fragment one 64-bit command in two texture gathers. Four 12-bit fields specify centre, direction and length. The remaining 16 bits specify ink, glyph or stroke kind, and pen width. The final chart holds 11,472 binned entries across 7,424 bins. The most crowded bin has 26 entries. Ten rounded numerals have their own 64² quadratic stroke distance fields in five additional spare BA tiles. The guard bands between active charts and these data are at least 32 texels. No extra descriptor, memory allocation on the GPU or additional draw is needed.

[The fragment reconstruction](../../shaders/cockpit_print.glsl) becomes active below 0.84 chart texels per pixel. The smooth transition finishes at 0.35. Only the local bin is traversed. [The GPU test](print.cpp) compares the unblended reconstruction with a fresh 1024² CPU replay from unquantized strokes, including matching pixel integration and rounded ends. The reference shares the font geometry and the chart program. The test isolates rasterization error, not historical accuracy. Both GPUs passed Vulkan validation. The values below are RMS coverage errors over 71,344,640 ink samples per GPU.

| Chart and enlargement | Bilinear | RTX 4060 strokes | Radeon 780M strokes |
| --- | ---: | ---: | ---: |
| Large ×2 | .03808 | .00894 | .00895 |
| Large ×4 | .04550 | .00590 | .00590 |
| Small ×2 | .05333 | .01193 | .01196 |
| Small ×4 | .06301 | .00749 | .00750 |
| Small ×8 | .06821 | .00501 | .00502 |

Maximum relative total-ink bias of the tested reconstruction was under 0.18%. Rounded ticks, a separate counterweight, face pins, retaining collar and a corrected altimeter setting label were included in the test build. The mounted knob deliberately covers the centre point of the gear display. The other 22 front-panel centres, all 1,472 contour probes and all 1,935 legend probes were clear under each of three camera models. Of the lighting fixtures, the closest support to glass was 6.84 mm away. The nearest tested throttle-glove pose was 46.46 mm away. The support feet intentionally meet the lining and backing structures. All 210 telltale centre and ring probes passed.

## Where can illumination move out of the fragment shader?

The widest calibrated view shades a large part of the screen with a cabin inside a two-metre radius. Broad cloud light is smooth at these scales. The terrain horizon can change across a single instrument. Simply interpolating endpoint sunlight failed badly in steep penumbrae. [edge.hpp](edge.hpp) reads 512² windows of the real sheared horizon atlas. It chooses wide, narrow, steep and sharply changing profiles, then places the panel at the light transition with the camera moving rigidly with it.

[The vertex shader](../../shaders/cockpit_flood.glsl) interpolates only broad ambient and direct cloud flux. It also tests a bounding sphere of radius 2.25 m. In [the motion-envelope test](../../tests/cockpit.cpp), even replacing the two lever sweeps by complete spheres about their pivots gave a maximum reach of 1.979 m. After shear s the sphere projects to half extents r and r√(1+s²) on the lattice. A rounding guard of .02 cells is added. A border crossing or half extent above .499 cells returns an unknown result. Otherwise one, two or four touched quadrilaterals suffice. Gather every corner. The [shared decoder](../../shaders/shadow.glsl) returns midpoint m and penumbra radius h. Bilinear weights are nonnegative, so complete shadow is certain below the minimum of m−h and complete illumination above the maximum of m+h. All other cases perform the original fragment test. The sharp aircraft self-shadow remains a fragment evaluation, including its screen-space derivatives.

The stress runs used both principal sweep axes, solar azimuth/elevation 310°/44° clear and 25°/37° with the normal cloud field. On the first integrated implementation these eight sites yielded the following maximum absolute displayed RGB8 code errors against the per-fragment reference. Temporal history and auto-exposure were disabled for paired readbacks.

| Candidate | Largest difference |
| --- | ---: |
| Linear interpolation of clamped sunlight | 165 |
| Interpolate the unclipped height and radius | 57 |
| Re-evaluate only interpolated values inside the penumbra | 6 |
| Conservative classifier with fragment fallback | 1 |

The one-code residual includes the low-frequency cloud approximation and arithmetic ordering. This bound is empirical for the tested sites. The conservative argument applies only to terrain rejection.

## Cost and reproducibility

The integrated mesh, including the revised seat, has 65,832 vertices and 83,045 triangles occupying 4,156,476 bytes. The [CPU test](../../tests/cockpit.cpp) detected zero collapsed or reversed triangles. On one Ryzen 7 7840HS logical processor, 32 warm builds with mesh capacity retained gave median 1.854 ms and p95 2.056 ms. Creating 34 fresh atlas objects after two warm-ups gave median 4.361 ms and p95 4.925 ms. These are one-time costs and exclude device upload.

[The rendering harness](profile.cpp) wraps indexed rendering and pipeline binding at link time. It records GPU timestamps around exactly the opaque cabin index range, excluding the pilot, transparency and rest of the aircraft. It alternates compiled variants in forward and reverse order. The table gives microseconds per draw with 96 samples per variant at 1920 × 1080 on the RTX 4060 Laptop GPU. These measurements isolate the lighting change on the earlier integrated cabin before the latest screws, close-up printing, seat and local shadow changes. They cannot establish final build cost or game frame rate.

| View | Lighting | Median | p95 | p99 |
| --- | --- | ---: | ---: | ---: |
| Forward glasses | Fragment reference | 185.344 | 191.488 | 193.536 |
| Forward glasses | Conservative classifier | 157.696 | 162.816 | 165.888 |
| Looking down at the gauges | Fragment reference | 780.288 | 817.152 | 827.392 |
| Looking down at the gauges | Conservative classifier | 663.552 | 697.344 | 711.680 |

On the revised cabin the 6.65° airspeed view compared 2,764,800 displayed channel values per device. The classifier changed 715 values on NVIDIA and 224 on Radeon. All changes were one code. Both integrated comparisons passed Vulkan validation. [Compiler statistics](metrics.cpp) for the revised fragment shader on the RTX 4060 gave 128 registers and a 137,344-byte binary. Compiling out vector print kept the same register count and reduced the binary to 133,632 bytes. RADV on the Radeon 780M reported 128 VGPRs, zero spills and zero scratch, with 57,948 and 56,392 code bytes respectively. These counters describe compiler output for the tested drivers. They do not measure memory traffic or execution time.

Example runs from the project root follow. The scene uses terrain derived from [Kartverket, CC BY 4.0](../../assets/SOURCES.md). The optional driver metrics require pipeline executable properties. Set FLY_GPU to NVIDIA or AMD to select the adapter.

```sh
make -s -j2 BUILD=build-cockpit -f Makefile -f research/cockpit/lab.mk \
    cockpit-lab cockpit-stage build-cockpit/cockpit \
    build-cockpit/cockpit-{indicators,print,filter,coverage,fixtures,clearance,metrics}
build-cockpit/cockpit profile
tools/validate build-cockpit/cockpit-indicators
tools/validate build-cockpit/cockpit-print
tools/validate build-cockpit/cockpit-metrics legacy print crystal paint
CABIN_AIM='-.0990,.5735,1.1389,6.65' CABIN_DELTA=1 CABIN_PROFILES=legacy,print,crystal \
    tools/validate build-cockpit/cockpit-profile /tmp/face.png instruments 3 0 35 38 -3 120 1800 50 20
CABIN_AIM='-.13071,.5817,1.171,2' \
    build-cockpit/cockpit-profile /tmp/screw.png instruments 0 0 35 38 -3 120 1800 50 20
CABIN_VIEW='-150,-12,4' \
    build-cockpit/cockpit-profile /tmp/seam.png instruments 0 0 35 38 -3 120 1800 50 20
for view in fpv gauges
do
    CABIN_PROFILES=legacy,principal,vcloud CABIN_DELTA=1 \
        build-cockpit/cockpit-profile "/tmp/$view.png" "$view" 96
done
```

CABIN_AIM specifies aircraft-local metres and vertical field in degrees. CABIN_VIEW takes absolute yaw, pitch and vertical field in degrees. The positional numbers following the view are sample count, bank, sun bearing, sun elevation, climb, speed, altitude, settling frames and terrain clearance. The lab builds keep lighting by fragment in the legacy variant. The print and crystal variants independently remove close-up stroke reconstruction and glass or card detail.
