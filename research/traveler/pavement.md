# Reflection from aggregate and paint

## Broadening a forward-scattering material

The [2026 microflake preprint by Jonathan Dupuy](https://arxiv.org/abs/2609.20394)
derives a particularly useful unit-reflectance material. It becomes Lambertian
at normal incidence and concentrates at grazing incidence. It sums all
orders for a particular quadratic normal distribution. It has no width
control. [EON](https://jcgt.org/published/0014/01/06/) addresses a different
problem, rough surfaces that get brighter in backscatter. Our approach
observes a broad forward peak. The difference matters for sunlit pavement.
[Asphalt measurements by Puttonen et al.](https://ieeexplore.ieee.org/abstract/document/4804801)
also show that the angular response changes with the state of the surface.

Let both unit directions point away from the surface. Write L and V for
their positive elevations expressed as cosines to the normal, and φ for the
difference in azimuth measured from mirror alignment. Define

    a = L + V
    d = 1 + L V
    b = sqrt((1 − L²)(1 − V²))
    r = b / (d + a)

Then d² − b² = a². The microflake response times π becomes

    a / (d − b cos φ) = (1 − r²) / (1 + r² − 2r cos φ).

This is a Poisson kernel on the circle. Its mean is one and its nth
Fourier coefficient is r^|n|. Introducing an independent, symmetric
azimuthal deflection with the same family of distributions and first
moment q therefore just multiplies r by q. That gives the engine a
continuous control from fully diffused (q = 0) through the original
material in the q → 1 limit. It is an effective angular scattering law.
The broader laws need not be exact solutions of the original microscopic
random walk.

There is no need to evaluate angles, roots, Fourier sums, convolutions
or even a half-vector on the GPU. Substitute r, cancel the common factor,
and write the near-cancelling denominator in terms of a vector sum

    π f = ((1−q²)d + (1+q²)a) /
          ((1−q)²d + (1−q²)a + q |light + eye|²).

This is symmetric in the two rays. For any one pair of elevations the
azimuth integral of f is 2. Integrating 2 V dV over [0,1] gives one for
every incident elevation. This property also holds for a mixture of
materials and for q varying symmetrically with the two elevations.
An incidence-dependent amplitude multiplier would generally break it.
Real materials absorb light, so their albedo and illumination are applied
separately. The shader uses q below one, including for nearly tangent rays.

## Validation

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-azimuth
tools/validate build/survey-azimuth
```

[azimuth.cpp](azimuth.cpp) compares 840 directions with direct numerical
integration of the original microflake kernel against 8,192 azimuthal
deflections in double precision. It integrates the GPU response under a
uniform white dome at six incidences, six widths and 96 × 1,024 directions
per pair. Every one of the 3,539,784 samples is evaluated in both directions.

| Maximum relative error | Radeon 780M | RTX 4060 Laptop |
| --- | ---: | ---: |
| Angular convolution | 2.03e−7 | 2.16e−7 |
| Unit energy under a uniform dome | 4.83e−8 | 4.59e−8 |
| Reversed rays | 0 | 0 |

These are numerical checks of [the lobe](../../shaders/azimuth.glsl).
They say nothing about the fit to real paint, brightness calibration of the
sky or the image processing in the recording.
