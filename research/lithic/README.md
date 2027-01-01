# Directional light in fractured rock

A bright area on a granite or gneiss face can be a mineral vein, the
tilted lip of a joint catching sunlight, or a gap receiving less sky.
Separating those effects is important when circling a face. This material
adds directional transport at intervals below the terrain grid. It applies
to the Norwegian surveys and keeps the existing snow and plant allocation.

## Geometry and lighting

[NGU mapping at Åknes](https://static.ngu.no/upload/publikasjoner/rapporter/2008/2008_042.pdf),
[mechanical weathering](https://diglib.eg.org/items/746b88cc-a946-435d-a248-986036057849),
[implicit blocks](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04360946/)
and [recent joint trace modelling](https://link.springer.com/article/10.1007/s00603-026-06119-1)
inform the geometry. The joint tile is synthetic. It cannot identify a
particular local discontinuity. A 96 m periodic patch contains tilted slab
faces, smaller cross cuts, 696 bounded offsets and 1,310 finite joints with
bevelled lips. Both attached blocks and recesses left by detached neighbours
appear. A weathering field breaks up the partings. Pigment varies across
the plates and quartz occurs intermittently. Position is evaluated in the
[existing survey frame](../geology/README.md), shared across views.

[Sloan and Cohen](https://www.ppsloan.org/publications/bs.pdf) sample
azimuthal horizons. [Heidrich et al.](https://www.cs.ubc.ca/~heidrich/Projects/HFVisibility/)
connect direct occlusion to scale. [Ambient apertures](https://www.chrisoat.com/papers/AmbientAperture_I3D2007.pdf)
and [bent cones](https://graphics.tudelft.nl/Publications-new/2011/KRES11a/SS_Bent_Cones_Klehm11.pdf)
suggest how to compress a directional opening. For the flight renderer the
goal is a relightable, filterable response with no per-frame height march.

The bake takes 14 samples along each of 16 azimuths to 2.25 m, wrapping at
the map edges. At each azimuth start at the highest of the geometric
horizon, the local tangent and zero elevation. Integrate the positive
incidence cosine over solid angle from that limit to zenith. The area
divided by π gives the hemispheric access A. Its vector moment points
towards incoming irradiance, including off-centre openings. Average pigment
and both pigment-weighted integrals over each mip footprint before
normalising. RG stores the tangent components of this direction, B relative
pigment and A the integrated access. The loose blocks in layer zero retain
their original bytes. Their directional correction uses height and squared
tilt fitted against ray tests. Relative sky occlusion was already present
in that field.

At a directional cosine c the diffuse lobe is
`A max(0, c − k) / (1 − k)²`. A resolved texel uses k = 1 − A. Each mip
drops the cutoff by one fifth of its original value, reaching an ordinary
cosine at 3 m per pixel. The sphere integral remains πA. The shader passes
the ratio to the existing direct cosine and attenuates specular visibility
at the same opening. Indirect light uses A. The coarsest map and mirror
retain mean sky access. Tangent perturbations support overhangs without
dividing by the vertical component. This local approximation does not
replace terrain cast shadows or multiple scattering.

## Reproduction

From the repository root with a working Vulkan build, NumPy and zstd, run

```sh
mkdir -p .cache
make build/strata build/geology build/waterpatch
build/strata .cache/strata.mat.zst .cache/talus.mat.zst .cache/geometry.f32
cmp .cache/strata.mat.zst assets/strata.mat.zst
cmp .cache/talus.mat.zst assets/talus.mat.zst
python3 research/lithic/raycheck.py .cache/geometry.f32
tools/validate build/geology
tools/validate build/waterpatch
```

The optional geometry export contains independent joint and talus arrays of
1024² float pairs in height and relative pigment order. The check traces
48 half-texel intervals in each of 24 off-axis directions. Twelve additional
elevation samples per azimuth form an equal-solid-angle reference over
24,576 texels in 96 patches. Values below are RMS error in unit-irradiance
diffuse response. The rays use a denser quadrature over the same geometry.
They quantify approximation error, independent of flight exposure.

| Pitch in metres | Normal alone | Static occlusion | Fixed cone | Filtered cone | Sky |
| --- | ---: | ---: | ---: | ---: | ---: |
| .094 | .1728 | .1609 | .1114 | .1114 | .0106 |
| .188 | .1456 | .1383 | .0921 | .0901 | .0076 |
| .375 | .1207 | .1190 | .0868 | .0741 | .0063 |
| .750 | .1003 | .1022 | .0907 | .0587 | .0055 |
| 1.500 | .0860 | .0886 | .0933 | .0415 | .0053 |

The separate talus check estimates coefficients in the western half and
checks the rounded shader approximation in the eastern half. RMS error in
sky access falls from .1434 with the mean alone to .0927. Loose scree is
less accurate than the full joint representation.
