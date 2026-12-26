# Weathering on a working Wyvern S.4

The [1956–57 carrier photographs of VZ749](https://aviadejavu.ru/Site/Crafts/Craft20546.htm) and the [formation photograph](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) show a pale fuselage above the exhausts. The [folded-wing view of aircraft 361](https://i.postimg.cc/Vs3qH0kP/2-RARE-Original-Royal-Navy-Photo-Westland-Wyvern.jpg) shows a dark outlet just above the inner wing and a much lighter fairing. These are black and white reproductions under different lighting. The photographs constrain the location and approximate extent of visible marks. Their exposure, tone curves and cleaning histories are unknown. All patterns are original analytic shading. No photograph is sampled at runtime.

## What collects around a fastener?

The [FAA airframe handbook, corrosion-prone areas](https://www.faa.gov/documentLibrary/media/Advisory_Circular/AC_65-9A.pdf#page=180) describes the trapping of exhaust residues at fairings, joints and hinges. The [US Navy cleaning manual](https://upload.wikimedia.org/wikipedia/commons/1/14/TM-1-1500-344-23-2.pdf#page=25) identifies salt, leaked fluids and exhaust gases as contaminants and describes frequent cleaning aboard ship. This is general evidence for which details deserve attention. It does not document 813 Squadron’s actual wash routine.

The original skin used one uniformly dark 26 mm shoulder band around each joint. A clipped linear falloff now models dirt retained at the shoulders. Its pixel average comes from integrating the two halves of the triangle. A separate ring of deposits around a fastener has profile

\[
H(u,v)=e (u^2+v^2)\exp[-(u^2+v^2)]
\]

where \((u,v)\) are offsets in units of 1.2 head radii. The centre stays polished. The ring reaches its maximum just beyond the head. [Yu et al., CVPR 2024](https://www.cvlibs.net/publications/Yu2024CVPR.pdf) motivate an area-preserving Gaussian approximation to a pixel filter. The extension here integrates the second moment in each chart direction to handle the hole in the ring.

For physical scale \(r\), offset \(x\) and footprint \(w\), put \(V=r^2+w^2/6\), \(k=x^2/V\), \(a=r^2/V\). Gaussian convolution gives a filtered zeroth moment \(G=\sqrt a\exp(-k)\) and a second moment \(G(1/2+a(k-1/2))\). The pair of axes gives

\[
\bar H = e G_xG_y[1+a_x(k_x-1/2)+a_y(k_y-1/2)].
\]

When the head spacing disappears, replace the along-seam Gaussian by its integral per pitch \(\sqrt{\pi}r/P\) and its normalized second moment by 1/2. This retains a fine line at an oblique angle. The footprint is diagonal in joint coordinates. It neglects the cross term of a rotated elongated pixel. The nearest-joint choice and chart derivatives come from the parent skin shader.

## Where should the exhaust stain end?

A height-only streak on the fuselage ignored the local width of the body and left the projecting fairing clean. The replacement evaluates a cross-section at each surface point. The two sources coincide with `pipeCenter` and the oblique outlet in `engine/exterior.cpp`. If \(s\) is distance aft of the outlet centre, the dispersion width grows as \(0.152 + 0.094s\) metres. Geometric dilution is inverse area. A separate exponential sink accounts for material lost downstream. Both are approximations. The receding aft fuselage naturally samples less of the plume. Streamwise variations use a small number of modes fixed in local coordinates. Inspired by [filtered solid Gabor noise](https://graphics.cs.kuleuven.be/publications/LD11FSGN/LD11FSGN_paper.pdf), a mode with a phase change of \(w\) radians across a pixel is attenuated by \(\exp(-w^2/24)\). This is a conservative estimate from the componentwise footprint.

The coaming gets a second deposit immediately beside the rolled lip. It follows the eighth power of the fairing’s transverse chart coordinate so it occupies only the innermost part of that surface. The broad mode displaces the finer striations by up to 7 mm. A corresponding term in the footprint accounts for this change in spatial frequency. Existing dirt raises the retention of soot at the seams.

The shader converts equivalent carbon loading to attenuation in linear RGB. [Bond and Bergstrom](https://lweb.cfa.harvard.edu/hitran/HITRAN2012/Aerosols/papers/bond_aerscitech_2006.pdf) give 7.5 ± 1.2 m²/g at 550 nm for fresh uncoated particles. [Forestieri et al.](https://acp.copernicus.org/articles/18/12141/2018/) measured near-inverse-wavelength absorption in mature soot with a somewhat different mass coefficient. The [2025 review of ambient black carbon](https://www.nature.com/articles/s41612-025-01288-2) emphasizes the variation with morphology and coating. We use 610, 550 and 460 nm and a two-pass vertical optical depth for the diffuse paint. The deposit also broadens the paint highlight. Published airborne values set an order of magnitude. The model omits multiple scattering and angle-dependent transmission through a deposited film. No carbon loading was measured on a Wyvern.

## Why does the lower fuselage have a separate streak?

The freely dispersing plume gave the fairing a local stain. On every side view it missed a second, narrower trace under the aft lettering. This matters because applying a stronger free plume would also darken the upper fuselage and the national marking. The [JFM measurements of scalar dispersion in a turbulent boundary layer](https://www.cambridge.org/core/journals/journal-of-fluid-mechanics/article/coherent-organisation-of-passive-scalar-from-a-point-source-in-a-turbulent-boundary-layer/33B23A35C5BAAB110C26CC865CA630BA) describe the different behaviour of near-wall sources. [2025 measurements of point-source dispersion](https://eprints.soton.ac.uk/501746/1/1-s2.0-S0142727X25000918-main.pdf) detail limitations of homogeneous Gaussian plume models. The [NASA Juncture Flow data, Figure 7](https://turbmodels.larc.nasa.gov/Other_exp_Data/JunctureFlow/Papers/NASA-TP-20240004000-Kegerise-JFsymmetricwing.pdf#page=25) illustrate the sensitivity of flow in the trailing wing–fuselage corner to incidence. The exact Wyvern flow and service history are unknown.

A second fraction travels with the surface after clearing the aft fairing at \(y=-1.728\) m. Deposition is approximated by the probability of *first* contact with an absorbing wall. Using the [half-line first-passage density of Redner and Meerson, equation 2](https://sites.santafe.edu/~redner/pubs/pdf/hitting-corrected.pdf#page=3), map time to downstream distance \(s=Ut\), measure the initial gap \(a\) from the modelled outlet centre to the hull, and separate the along-wall spread. The resulting capture kernel is

\[
F(s,h) = {A \over s^{3/2}\sqrt{V}}\exp\left[-{K\over s}-\lambda s-{(h-h_c)^2\over 2V}\right],\quad K={a^2U\over 4D_\perp}.
\]

The approximately 219 mm stand-off and an effective \(D_\perp/U=0.003\) m give \(K\approx4\) m. The cross-flow chart variance \(V=0.05^2+0.0015s+w^2/12\) includes pixel width \(w\). The centre \(h_c=-0.227-0.140\,2^{-0.48s}\) relaxes from the lower lip toward the axis on the elliptical body chart. The near-wall sink \(\lambda=0.96\ln 2\) per metre is twice that of the diffuse component. The adopted \(A=2.8\,\mathrm{m}^{5/2}\) sets the effective amount of residue. Diffusivities, sink and loading are modelling assumptions. They need aircraft-specific evidence before they can be given predictive meaning.

The first-passage shape is low at the fairing, peaks further aft and decays along the hull. The singular reciprocal can be skipped entirely for \(s<0.04\) m, where the entrance exponential is below \(4\times10^{-44}\). In an infinite flat chart the area integral is \(A\pi\sqrt{2/K}\exp(-2\sqrt{K\lambda})\). Multiplying by the reference loading of 64 mg/m² gives 15.237 mg per side before streak modulation or seam retention. This theoretical mass provides a normalization check.

### A check against four period scans

[photometry.py](photometry.py) uses the [fuselage survey cameras](../fuselagefit/README.md) at the original scan dimensions and projects two rows of three points on the same curved surface. Samples are at \(y=-2.85,-3.05,-3.25\) m, with chart heights \(h=-0.19\) and \(-0.32\) m. Each sample is a 7 × 3 pixel median of the encoded intensity, weighted by 0.2126, 0.7152 and 0.0722 for RGB. The row median suppresses isolated strokes and panel lines. The reported contrast is \(100(1-\mathrm{lower}/\mathrm{upper})\) in percent. At VZ749 these are the two windows centred around (457,659) and (456,669), below the aft lettering and clear of the upper illustration.

| Native plate | Prior channel and smoke | Free plume | With wall capture | Scan |
|---|---:|---:|---:|---:|
| [WN334 port](https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg) | 1.52 | 3.45 | 20.32 | 38.39 |
| [VZ796 starboard](https://aviadejavu.ru/Images6/MI/MI98-2/33-1.jpg) | 0.33 | 3.51 | 20.37 | 27.92 |
| [VZ757 starboard](https://aviadejavu.ru/Images6/MY/MY96-11/10-1.jpg) | 2.16 | 5.16 | 22.62 | 42.55 |
| [VZ749 lower photograph](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) | 3.76 | 6.05 | 20.80 | 51.67 |

All three game variants used the same frame and lighting at each pose, including the same VZ749 paintwork for all plates. These are development comparisons. The scans informed the design and the choice of a conservative surface exposure. All four showed the same direction of error. Shifting the six sample windows together by −2, 0 and +2 pixels in each axis kept the new contrast above the original at all nine offsets on every plate. In the VZ796 view the new range was 10.2–21.9% versus 21.2–30.0% in the scan. These are sensitivity tests, with no statistical interpretation.

The strongest residual is the oblique VZ749 formation view. The native shoulder and lower patch read 116 and 92 versus 180 and 87 in the scan. Fillet height, partial shadow, lighting, markings and the film curve all affect these figures. Further darkening the paint to reproduce the darkest photograph would conflate those factors with the material. Distinguishing them calls for independently aligned wing-root geometry and illumination. In the VZ749 scan the head radii project to about 0.2–0.4 pixels. Fastener deposits have to be checked at a closer scale.

## Where should liquid residue run?

The [S.4 Pilot’s Notes, Part I §7](https://www.scribd.com/document/646343033/Wyvern-s4-Small) locate the oil reservoir on the starboard side ahead of the firewall. The manual describes a later configuration than VZ749. The [1997 cutaway](https://aviadejavu.ru/Site/Arts/Art62350.htm) also identifies outboard wing tank fillers. [NASA Glenn’s surface oil flow images](https://www.grc.nasa.gov/www/k-12/airplane/tunvoil.html) illustrate how small deposits stretch along the direction of local surface shear. [Dorsey, Pedersen and Hanrahan](https://graphics.stanford.edu/papers/flow/) describe the coupled processes of transport and deposition.

The shader uses a stationary approximation. One short gravity run starts below the starboard service panel. A thin trailing film follows the fuselage chart. Weaker trails originate at the outboard filler rings. A Gaussian cross-flow profile broadens with distance, conserves its transverse integral before an exponential loss term, and is filtered at the pixel scale. A thin oily film reduces roughness as well as darkening the paint. These are plausible traces of service, with no evidence of an actual leak on the photographed aircraft. The locations use the current model’s access panel and filler charts. The coefficients, colours and exposure are artistic estimates. There is no live fluid simulation.

## What does the game pay?

`shaders/skin.glsl` includes [grime.glsl](../../shaders/grime.glsl) after the definition of `Joint`. The call `airWear(base,rough,p,localN,pixel,j,q,radius,vec2(wd,wa))` uses the skin's existing nearest fastener, physical head radius and two footprint widths before the polished rim and cavity are applied. The channel and the old smoke term were removed. The shader does no texture fetches and adds no descriptor, vertex, transient image, buffer, transfer, draw, simulation or CPU submission work. It increases program size and fragment arithmetic. The SPIR-V size difference was 16,704 bytes in the build with paint, stencils and local aircraft lighting. The driver’s machine-code size was not measured.

The [optional test](../../tests/grime.cpp) compares a Vulkan compute dispatch of the same shader functions against double-precision error-function integrals of the continuous profile. A sweep covers 128 × 64 positions, a 4 mm head radius, 52 mm pitch and all 64 pairs of footprint widths from 0.05 to 92 mm. Areas are normalized to unit peak before the paint coefficients are applied.

| Quantity | Observed value |
|---|---:|
| Anisotropic ring coverage RMS error | 0.01207 |
| Largest-width isotropic coverage RMS error | 0.03560 |
| Point sample coverage RMS error | 0.08011 |
| Largest ring mass error in the finite 160 × 52 mm window | 0.366% |
| RMS change error over 390,144 subpixel steps | 0.00308 |
| Point sample RMS change error | 0.02820 |
| Worst seam coverage error | 0.0000128 |
| Cross-flow RMS coverage error at 100 mm from the hatch | 0.01554 |

The motion sweep compares the change in filtered coverage between positions 1.25 mm apart whenever the step is smaller than the cross-seam pixel width. It isolates the shader kernel from temporal reconstruction. An additional 64,000 first-passage samples cover a 20 × 1.6 m chart. The GPU cross-flow coverage has RMS error 0.0000327 against the analytic box average. The sum differs from the infinite-domain mass by 0.000103% on the GeForce RTX 4060 Laptop and 0.000090% on the Radeon 780M. Vulkan synchronization validation passed on both GPUs.

With the fasteners out of reach, the fairing test point retained 81.62% of its initial green reflectance. The aft shoulder at \(y=-4\) m retained 98.63%. The lower panel beneath each side’s markings retained 58.63% and 57.35% at \(y=-3.05\) m. The tail at \(y=-6.1\) m retained 93.20%. The smooth trace from the starboard hatch retained 85.10% and changed perceptual roughness from 0.35 to 0.277. The corresponding port panel and wing underside were unchanged. These are checks of the material response, independent of the lighting and tone mapping.

### GPU cost

The GeForce RTX 4060 Laptop ran 100 paired samples per camera under ordinary dynamic clocking, with host threads pinned to CPUs 14 and 15. All entries are GPU timestamp measurements of the Wyvern colour stage in milliseconds. Each cell gives the median and p95. The final column summarizes the new time minus the previous time in each individual pair.

| Camera and resolution | Prior | Integrated | Paired increase |
|---|---:|---:|---:|
| Chase 1920 × 1080 | 0.1065 / 0.1096 | 0.1137 / 0.1188 | 0.0072 / 0.0123 |
| Port 1920 × 1080 | 0.3348 / 0.3656 | 0.3543 / 0.3799 | 0.0195 / 0.0440 |
| Exhaust 1440 × 960 | 0.5632 / 0.5944 | 0.5960 / 0.6277 | 0.0328 / 0.0645 |
| Pilot 1920 × 1080 | 0.3912 / 0.4239 | 0.3922 / 0.4157 | 0.0020 / 0.0215 |

Timing depends on visible area, shader compilation, clock rate and other workloads. The pilot median increase is small compared with the p95 spread. Treat the results as an estimate for this build. The run did not measure full-frame throughput, register spills or hardware cache traffic.

## Reproduction

The optional [interleaved timing test](interleave.py) derives its two private sources from the current engine and the existing aircraft camera test. It restores the prior channel and planar smoke equations in one shader and alternates that pipeline with the integrated shader in ABBA order. One pair receives identical time and rotor phase. Camera sampling and all the rest of the renderer remain active. Each run discards 48 warmup frames and reports a pair for every two measured frames. The private source generator verifies the expressions it replaces and stops if the renderer changes. The screenshot is recorded separately before the timing loop. All terrain in game captures is adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md).

```sh
mkdir -p .cache/grime
.cache/reserved make -s -j2 -f Makefile -f research/grime/lab.mk BUILD=build-grime build-grime/grime build-grime/grime-pairs
.cache/reserved tools/validate build-grime/grime
.cache/reserved tools/validate build-grime/grime-pairs .cache/grime/verify.png pipe 1 4
for view in chase port pipe eye; do
    scale=2
    if [ "$view" = chase ]; then scale=1; fi
    .cache/reserved build-grime/grime-pairs ".cache/grime/$view.png" "$view" "$scale" 200
done
```

For a scan comparison, first export the survey mesh and cameras as described in the [survey instructions](../fuselagefit/README.md). Place the original unscaled scan at the local path given as the third argument to the script. The Python probe only reads intensities and requires Pillow.

```sh
.cache/reserved make -s -j2 -f Makefile -f research/fuselagefit/lab.mk BUILD=build-grime build-grime/fuselage-shot
.cache/reserved build-grime/fuselage-shot .cache/fuselagefit/WN334-side.txt .cache/grime/side.png
python3 research/grime/photometry.py .cache/fuselagefit/model.bin .cache/fuselagefit/WN334-side.txt .cache/grime/scan.jpg .cache/grime/side.png
```
