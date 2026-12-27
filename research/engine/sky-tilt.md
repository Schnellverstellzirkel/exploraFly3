# Diffuse light on a tilted receiver

A wall lit from the horizon does not see half the light falling on a meadow. [Perez transposition](https://www.pvsyst.com/help/physical-models-used/irradiation-models/perez-transposition-model.html) treats the horizon and solar region separately. [Ramamoorthi and Hanrahan](https://graphics.stanford.edu/papers/envmap/) show why nine spherical harmonic coefficients can approximate general diffuse lighting. More recent work on [directional factorization](https://arxiv.org/abs/2610.24811) also uses a rotated basis. Here the available input is an atmosphere with rotational symmetry about the vertical, broken by a single sun. There is an opportunity to use that constraint.

## From the sky integral to a shader

On one sky ring, fix the cosine μ to the zenith. A surface normal with vertical component z sees the incident radiance times max(0, a + b cos φ), where a = μ z and b = sqrt((1 − μ²)(1 − z²)). The visible half-angle α is acos(clamp(−a/b)). For a fixed solar azimuth we need only cosine modes. The first three Fourier coefficients are

- (a α + b sin α) / π
- b (α − cos α sin α) / π
- 2 b sin³α / (3 π)

Separate the exact horizontal solution. Each remaining mode has a known factor of the horizontal normal length raised to its order, and even or odd symmetry under z reversal. Constrain the vertical-wall values. Least squares in z fits four remaining coefficients on each ring. This step uses the integration kernel alone. The code in [sky.cpp](../../engine/sky.cpp) never reads simulated or real pictures.

For the incident field, integrate phase moments through order three once per ring and solar altitude. Interpolating illumination linearly across the ring then gives a closed product through order two. Two density samples within each path segment locate a scattering-weighted light sample and reduce bias near the surface. Divide out the horizontal sun length to each azimuthal order during table generation. Restore it after interpolation. This prevents a false loss of angular contrast close to solar noon.

Each frame adds seven RGB vectors in the existing scene buffer. The sine and cosine of solar bearing fit in padding. Each normal evaluates a polynomial with no directional texture fetch. A clear-sky fraction excludes diffuse cloud returns from the angular correction. The cockpit already has a baked visible fraction. Use the mean over the accessible hemisphere to avoid multiplying by projected area twice. The direct beam, specular reflection, terrain shadows and room for reflected light from below stay separate.

## Numerical experiment

Build with `make -f Makefile -f research/engine/lab.mk build/sky-tilt`. Run `build/sky-tilt` and `build/sky-tilt holdout`. Each set contains 2,184 combinations of height, sun and receiver orientation. The second changes all three and uses 72 × 132 angular samples with 88 steps per ray. Each reference marches azimuths independently with the existing atmospheric coefficients and source tables. SH2 uses the nine-coefficient kernel projected at the full resolution of this reference. The horizontal baseline scales the same production horizontal irradiance by the projected sky fraction. Values are relative RGB L2 errors for each group.

| Receiver | Horizontal | SH2 | Ring model | Second set horizontal | Second set SH2 | Second set ring |
|---|---:|---:|---:|---:|---:|---:|
| Wall | 36.04% | 0.94% | 0.24% | 36.45% | 0.94% | 0.24% |
| Upward | 19.71% | 1.08% | 0.58% | 21.63% | 0.60% | 0.64% |
| Downward | 44.79% | 2.98% | 1.30% | 45.12% | 1.36% | 1.40% |
| Low sun, all | 35.44% | 1.93% | 1.20% | 35.05% | 1.12% | 1.13% |

The second set informed the zenith normalization and is now a regression set. The model performs particularly well on walls. Dense SH2 remains slightly more accurate on some slopes. These results cover unobstructed clear skies. They cannot establish accuracy for overcast skies, occlusion, arbitrary environments or actual camera footage.

The table took around 5.5–6 ms to generate once on the Ryzen 7 7840HS. Adding a third azimuthal mode gave little benefit for the added work. In two alternating pairs on the RTX 4060 Laptop GPU the 1440p cockpit crossing measured 183.5 and 181.3 FPS before and 186.6 and 181.3 after the change. These 480-frame headless runs exclude startup. The spread is larger than the difference.
