# Wyvern S.4 coaming optics

## Evidence and scope

The [January 1955 Pilot’s Notes, A.P. 4272C–P.N., part I §§53–55, pp. 32–33](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf#page=14) identify the centre-mounted Mk. 4E. I checked the scanned type directly because some OCR reads the E as a 6. The notes describe a retracting carriage and an optional recording camera. [Part VI, figure 2](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p6.pdf#page=4) locates the mount above the central flight instruments. This photograph shows very little of the device. It cannot establish its precise deployed silhouette or its exact fit to an earlier serial.

[Science Museum Group, object 1993-2977](https://collection.sciencemuseumgroup.org.uk/objects/co240785/gyro-gunsight-cockpit-fighter) lists aluminium alloy and steel and measures a unit **with recorder** at 200 × 190 × 280 mm in length, width and height. The [photographs of a 1950 example](https://aeroantique.com/products/gun-sight-gyro-stabilized-mk-4e-ggs) show the rounded protective pad, two adjacent lenses, inverted circular dial, cut-out side brackets, nameplate and knurled wheel. [Caird’s photos](https://cairdpublications.com/scrap/armbitguns/armbitguns.htm) clarify the port lever and folded tinted shade. These individual examples inform proportions and silhouette. They do not prove the exact subvariant or condition on a particular S.4. The geometry is hand-authored, with no imported model, photo, image trace or embedded artwork. The free-flight aircraft carries a static, unlit visual model with a clear view out. It has no projected symbol, targeting logic or operable weapon.

## What changed after comparing shapes?

I measured the front of the loose object in [DSCN3938](https://aeroantique.com/cdn/shop/products/DSCN3938.jpg?v=1605570225) and used the approximate pad width for registration. In the 600 px reference its edges are at x ≈ 100 and 484. In the unmodified 960 px inspection frame they are at x ≈ 244 and 716. Manual landmarks carry several pixels of uncertainty. Camera distance, pose, distortion, object variant and ageing differ, so these checks guide proportions only. No colour comparison is implied.

| Landmark divided by pad width | Reference | Earlier mesh | Revised mesh |
|---|---:|---:|---:|
| Pad height | .40 | .38 | .38 |
| Pad bottom to casting base | .66 | .46 | .58 |
| Port drum centre below main hub | .29 | .06 | .20 |
| Top of glass above pad | .28 | .42 | .36 |

Side and overhead photographs helped distinguish the hidden case from the lower carriage. I deepened the casting, lowered the drum, seated both lens crowns inside rolled rims and reduced the height of the clear opening. The final installed geometry occupies **198 × 181 × 241 mm** including the rails and omitting the recorder. Clearances constrain the proportions. I used a serviceable pad and finish without reproducing the deep cracks of this museum-age example. The exact optical material, the shape of the underside and the support interface remain uncertain.

The [bevel](https://docs.blender.org/manual/sl/5.0/modeling/modifiers/generate/bevel.html) and [weighted normals](https://docs.blender.org/manual/en/5.0/modeling/modifiers/normals/weighted_normal.html) references describe keeping broad faces flat while preserving edge highlights. The turned fittings and moulded cover implement that principle directly, sharing the flat and radial normals at the limits of each chamfer. The support openings use real silhouette geometry. Fine marks use the shared filtered lettering and knurl materials. [AMD’s primitive subgroup analysis](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-from_vertex_shader_to_mesh_shader/) and [meshoptimizer’s indexed mesh guidance](https://github.com/zeux/meshoptimizer) informed the sequential rings, local indices and omission of redundant seams and hidden bases.

## How much scene light crosses the plate?

A collimated ray exiting a plane-parallel plate in air has the original direction. At scenery distances its lateral shift is negligible. The primary visible change for a thin clear plate is energy split, evaluated once per covered pixel on a single layer. The [PBRT 4e thin dielectric model](https://pbr-book.org/4ed/Reflection_Models/Dielectric_BSDF) sums reflections between the two parallel interfaces as an infinite geometric series. A transparent plate considerably thicker than the coherence length of daylight supports an incoherent sum. See [Wageningen WPR-1040, pp. 12–14](https://www.kasalsenergiebron.nl/content/onderzoeken/2021/WPR-1040_Eindrapport_Zonder_emissie_naar_hoge_transmissie.pdf#page=13) and [Multiple reflections in an approximately parallel plate](https://www.sciencedirect.com/science/article/pii/S0030401897001387).

The plate uses the visible d-line refractive index 1.51680 of [SCHOTT N-BK7](https://media.schott.com/api/public/content/41e799d0bf874807a0bb8e702fbb75b5?v=54856406), a current crown-glass proxy. Internal transmittance for 10 mm of this proxy is about 0.998 at 700 nm. The actual historical glass, any partial reflector coating and absorption remain unknown.

For a lossless polarization channel with single-interface reflectance r, total plate reflection is 2r/(1+r). I keep s and p separate during that nonlinear operation, then average the two powers. With c = absolute cosine of incidence, e = index squared and k = e − 1, the shader reduces the two Fresnel fractions to one division and one square root, without a grazing singularity.

```text
s = 2c² + k
p = (e² + 1)c² + k
R = 1 − c sqrt(c²+k) (p+es)/(ps)
T = 1 − R
```

This returns 0.080917 at normal incidence, approximately 0.0967 at 45° and 1 at grazing. A Vulkan compute probe passed validation over 65,536 evenly spaced cosines on two devices. The maximum absolute difference against a double-precision Snell/Fresnel plus separate geometric-series reference was 2.43 × 10⁻⁷ on the RTX 4060 Laptop and 2.50 × 10⁻⁷ on the Radeon 780M (RADV). Averaging the single-interface polarizations first gave a peak error of 0.0233 against the same reference. This test measures optical arithmetic only. Correct reflection also depends on the shared cockpit environment, layer order, local visibility and shading model. No second scene render or texture is needed by the helper. Near objects can expose lateral refraction or ghosting that this model neglects.

## What appears in the reflection?

An exterior probe at the aircraft cannot see nearby cockpit hardware. [Reflection probes](https://dev.epicgames.com/documentation/unreal-engine/reflections-captures-in-unreal-engine?lang=ko) rely on a coarse spatial approximation, and [screen-space reflections](https://docs.unity.com/en-us/engine/7000.0/manual/lighting-overview/lighting/reflection-probes/ssr/ssr-introduction) lack information about hidden surfaces. [Planar rendering](https://docs.vulkan.org/tutorial/latest/Building_a_Simple_Engine/Advanced_Topics/Planar_Reflections.html) offers a second view but requires another projection and its framebuffer. The small, fixed assembly permits a cheaper local intersection.

For each covered sample, `sightReflection` transforms the reflected direction into body space and intersects the bounded horizontal deck. The lens positions, radii and slopes are shared by C++ and GLSL through `engine/sights_layout.inc`. The two crowns have a continuous radial normal field. A derivative-filtered footprint blends the boundaries. The variance of the slope within a square pixel is the sum of the squared slope derivatives divided by 12. It broadens the GGX highlight as the footprint grows. The secondary hit samples the existing aircraft shadow, sky, weather and light data. Rays outside the bounded casting keep the exterior probe. No extra texture, pass or dynamic geometry is required.

The geometry test sampled a 32 × 16 grid on the glass from the pilot position and from ±25 mm horizontal eye offsets. It intersected the opaque triangles twice to reject blocked primary rays and classify the first reflected hit. **1,507 of 1,536 visible samples** struck hardware within 120 mm. Of those, 792 hit the lens surfaces. The projected circles disagreed with the triangle classification for 16 of 1,536 samples (1.04%). This measures the lens mask. It does not validate reflected radiance. The secondary bounce omits detailed bracket silhouettes, the raised edge of the housing, microtexture and the full local ambient occlusion field. The transparent plate follows the windscreen in one blended draw, giving the appropriate order from the crew position. Overlap in exterior views can have the opposite order.

The footprint classifier missed 38 nearby hits and predicted 5 extra ones on the full assembly. Inspection of the misses located the main error at the sides, where rays leaving the deck can still intersect the port wheel or the support arches. An exterior probe can show through there. A common cockpit visibility query would better handle these and other reflected cabin objects.

## Integration and cost

`fly::wyvern::sights(Builder&)` contributes the opaque parts to the existing interior and shadow ranges. `sightsGlass(Builder&)` appends one two-triangle glass patch tagged with detail 1. `glazing.frag` evaluates its reflectance and the direction-dependent source. The build contributes 2,827 vertices (135,696 B) and 3,190 triangles (38,280 B of indices), 173,976 B of packed geometry in total. Both ranges share the existing immutable aircraft buffer. This assembly adds no per-frame CPU rebuild, draw submission, upload or descriptor. The shared light bake still processes the extra opaque triangles at startup.

I tested [NVIDIA’s early depth guidance](https://developer.nvidia.com/blog/advanced-api-performance-shaders/) by changing only generation order. Issuing the pad and raised fittings before the case lets the opaque depth test reject covered samples. The test rasterizer counts single-sample depth updates from a 1920 × 1080 camera at 65° vertical field of view. In construction order it found 75,212 updates across 36,640 visible opaque pixels. Coarse front-to-back order reduced that to 37,816 for the same coverage, a 49.7% drop. This estimate excludes helper lanes, hardware quantisation, scene occlusion and cache effects.

`tests/sights.cpp` also checks finite attributes, normals, winding, state restoration, draw separation, engraved glyph intersections and storage reuse. The minimum vertical vertex gap to the triangulated windscreen was 52.24 mm in the timed build and 78.36 mm after the revised canopy geometry. All 153 rays within ±2° yaw and ±1° pitch around the nominal −6.5° view traversed the glass without striking the sight. These are sample tests of the specified envelope. The sight builder and its geometry test also passed with AddressSanitizer and UndefinedBehaviorSanitizer enabled.

### Measurements

`tests/sightsview.cpp` uses the real Wyvern vertex shader, cockpit, lettering, finish, baked light, glazing and print passes in an isolated fixture. It supplies neutral surroundings, a cleared shadow map and no terrain. Positive frame counts select the actual pilot eye and 1920 × 1080 timing mode. I used 48 warmup submissions, then 384 samples on the RTX 4060 Laptop GPU. [Vulkan timestamp queries](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html) bracket the work after the clear. Adjacent ranges may overlap, and observed timestamp increments of about 1.024 µs limit resolution for a single quad.

| Work in the isolated fixture | p50 µs | p95 µs | p99 µs |
|---|---:|---:|---:|
| Static CPU emission, Ryzen 7 7840HS, 512 warm builds | 98.59 | 116.57 | 132.65 |
| GPU opaque hardware and glass, construction order | 20.48 | 21.50 | 23.55 |
| GPU opaque hardware and glass, revised order | 14.34 | 14.34 | 17.41 |
| GPU plate per instance, local reflection | .61 | .64 | .64 |
| GPU plate per instance, exterior probe only | .19 | .22 | .22 |

Both orders produced byte-identical inspection PNGs. The construction-order run emitted the carriage, case, complete dial, pad, lenses and supports, with the dial cover before the markings and knob. The final ordering is in `engine/sights.cpp`. The two plate-only rows use 32 blended instances on the same target per timing sample to estimate sustained throughput. Only one instance is drawn for the inspection PNG and in flight. GPU clocks and system load varied. These are measurements from a shared machine and the absolute timings vary across runs.

In the full `inside` view the local reflection changed 6,715 pixels in the projected aperture (x 886–1033, y 518–563). The mean absolute channel change within the changed pixels was 1.67/255, with a maximum of 6/255. The local variant measured 0.4024/0.4055 ms p50/p95 for the **entire aircraft colour pass** over 80 timed frames after 40 warmups. The exterior-only variant measured 0.3827/0.4280 ms. These separate runs include all the aircraft shaders and changing rotors. They do not isolate the cost of the glass.

To check whether the plate branch slowed the shared canopy shader, the optional paired fixture draws the same transparent geometry twice in one submission, alternating order each frame. It averages the two differences from each AB/BA pair before sorting. Under the neutral fixture lighting the **canopy and plate** measured 102.40 µs median with local reflection and 101.38 µs with the exterior probe. The difference over 192 pairs was 1.02/2.05/2.56 µs p50/p95/p99. Omitting the plate geometry while using those same shaders gave a paired difference of 0.51/1.54/15.87 µs. At this timing resolution and load, the larger whole-aircraft gap did not reproduce in the controlled test.

At this snapshot the fixed exposure used by `wyvern-shot` heavily compressed shadow detail in the forward panel. About 81% of samples in the central body region at x 885–1034 and y 582–729 were below luma code 8/255. I shared these measurements with the camera developer. The live controller, exposure and display transform can change this result.

## Reproduction

The private lab makefile keeps the comparison outside the game. The optional `sights-exterior` target copies the test executables and substitutes only the plate reflection source in a private shader. The narrower `sights-probe` target skips the terrain renderer. `.cache/reserved` manages the shared workstation queue and can be omitted on another host. Shared terrain in `wyvern-shot` is adapted from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [asset provenance](../../assets/SOURCES.md).

```sh
.cache/reserved make BUILD=build-sights -s -j2 -f Makefile -f research/sights/lab.mk \
    build-sights/sights build-sights/sightsglass build-sights/mounts sights-exterior
.cache/reserved taskset -c 14 build-sights/sights
.cache/reserved build-sights/mounts
.cache/reserved tools/validate build-sights/sightsglass
.cache/reserved env FLY_GPU=780M tools/validate build-sights/sightsglass
.cache/reserved tools/validate build-sights/sightsview build-sights/front.png 0 0 23
.cache/reserved build-sights/sightsview build-sights/port.png 57 -27 24
.cache/reserved build-sights/sightsview build-sights/high.png 0 -13 21 0 0 82
.cache/reserved taskset -c 14 build-sights/sightsview build-sights/paired.png 0 -6.5 65 384 -145 33 1 1
.cache/reserved taskset -c 14 build-sights/sightsview build-sights/canopy.png 0 -6.5 65 384 -145 33 1 2
.cache/reserved tools/validate build-sights/wyvern-shot build-sights/inside.png inside
for variant in build-sights build-sights/sights-exterior; do
    .cache/reserved taskset -c 14 "$variant/sightsview" "$variant/eye.png" 0 -6.5 65 384 -145 33
    .cache/reserved taskset -c 14 "$variant/sightsview" "$variant/repeat.png" 0 -6.5 65 384 -145 33 32
    .cache/reserved "$variant/wyvern-shot" "$variant/scene.png" inside 1 80
done
```
