# Reflected sunlight from cut grass

## What survives the lens

In the [recording](https://youtu.be/SvJ_o_QdmI0?t=124), the cut
field comes alive as the view passes through the solar reflection.
Many of the bright and dark tufts move across the glass with the ground.
The [previous grass](shoots.md) had similar variation on the side
away from the sun, but little near reflection. A common increase in
transmission contrast raised temporal error on the dim side as well.

Use the [terrain samples](fillets.md) every 15 frames and retain
maintained turf with eight neighbours of the same class, stable land
and no depth change above 30% among neighbours. Reject sky access
below .94, mineral channel over .025 and grades over .115. Restrict
to −160 < x < 150 m. From the measured range and tracked axes estimate
the view and light half-vector. Compare with the [local normal](aggregate.py)
from central differences at ±max(2.5 m, .008 × range). Small angles
select a reflection, independently of screen position and pitch. The
projection and depth are approximate, especially near oblique edges.

## Separate the outer surface

Leaf [directional measurements](https://doi.org/10.1016/j.plaphe.2025.100135)
vary with species and surface traits. [Bousquet and colleagues](https://doi.org/10.1016/j.rse.2005.07.005)
separate relatively neutral surface reflections from the coloured
interior. Here the [dielectric](../../shaders/binder.glsl) has normal
Fresnel reflectance .04. Its effective slope parameter ranges from
.075 to .123 with the existing filtered tuft density. Only cut, flat
blades in the lower layer share that orientation. Thinner patches
leave more of these blades exposed. The incident and outgoing gaps
through two bands of straw are required to align. Reuse the
[overlap estimate](verge.md) for each and multiply by the probability
that both paths clear the standing shoots and at least one hits the mat.
Weight tissue under the wax by Schlick transmission on both paths.

Retain the integrated azimuthal blade response, but estimate standing
shoot and litter transmission separately. Group native residuals by
angle and vegetation activity. A broad .28 roughness lobe over-lit
adjacent angles and an initial green correction added roughly two
levels late in rollout. Reduce the upper-layer change and retain more
response in the litter. These are fitted daylight parameters. The
recording alone cannot identify leaf properties or fully separate
glazing and atmospheric scatter.

Run `python3 research/traveler/verge.py` for direct return at maximum
survey brightness and +30% contrast of exposed soil. The maximum over
five activities and both extremes of the tuft-dependent wax and upper
interception parameters was .791 in green. The difference between
64 and 128 quadrature nodes per axis stayed below .000001. This checks
uniform, level patches under the field sun, excluding local lean,
colour fluctuation and height gradients.

## Paired checks

Compare `f225630` and `e67e4e9` using [the same native export and
error measures](fillets.md#native-checks). For the angle groups,
measure detail in 4 × 4 cells and motion to their successor. Detail
is RMS within-cell luma deviation. The 0–5° sample includes 252,608
pixels. Adjacent samples and frames are correlated.

| Group | RGB error | Temporal error | Detail before / after / pilot |
|---|---:|---:|---:|
| 0–5° | 9.33 → 8.12 | 5.79 → 6.24 | .81 / 1.32 / 2.50 |
| 5–10° | 8.19 → 7.97 | 3.47 → 3.49 | .71 / .74 / 2.02 |
| 10–20° | 7.21 → 7.07 | 2.21 → 2.20 | .69 / .68 / 1.68 |
| Above 50° | 5.12 → 5.08 | 2.67 → 2.62 | 1.10 / 1.06 / 1.45 |
| All land, 930 frames | 8.007 → 7.934 | 3.842 → 3.841 | 2.01 / 2.01 / 2.81 |
| Entire image, 930 frames | 6.913 → 6.901 | 3.508 → 3.507 | 5.25 / 5.25 / 5.51 |

Near reflection, absolute frame change rose from 1.73 to 2.74 against
5.40 on film. The pattern of individual tufts differs, so temporal
error there rose despite the closer contrast. Away from the glint
some of the already weak detail was lost. Land RGB over the 496
frames at offsets 5–12, outside the sampled poses, fell from 7.99 to
7.92. The 390-frame split gave 6.88 to 6.77. In the last 120 frames
land was still too bright and RGB error rose by about .09.

Repeat the [off-axis views and seven-second handover](fillets.md#native-checks).
The glint crossed the western field at the 17 m pose and disappeared
on the reverse look. Paired airport compute times on the Radeon 780M
changed by +.004 ms over 22 tracked and off-axis views and −.011 ms
over 12 exterior views. The shader retained eight waves per SIMD
with 128 vector registers and no spills or extra resources.
