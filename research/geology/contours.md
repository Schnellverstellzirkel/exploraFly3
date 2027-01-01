# Which direction should the ribs run?

An exposed 4.9 km wall south of Hoven showed diagonal layers all the way
from the edge of a snow shelf into a steep return. In the
[May view by Ximonic, Simo Räsänen](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
the little bright fragments line up down the face. The old
[direction estimate](README.md) constrained an axis in a pair of height
windows. Rotation **around** that axis was an incidental cross product
with world east. This matters because the 177 m bed has more than twice
as much slope variance in its second direction as in its first.

## Choosing a frame

[Implicit rock blocks](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04360946/)
give discontinuities a role in defining the shape of the rock. Here the
cliff already slips along two [oblique families](../outcrop/README.md).
The planes are generated. We have no geological core survey. Take the
intersection of their primary boundaries as an axial line. Its normalized
direction S is about (.177, −.077, .981). This is also the first
coordinate of the long channels on both side projections. The cap uses
the two transverse coordinates.

To choose the transverse direction we tested two constructions.

- Preserve the previous roughness direction G as closely as possible.
  The side axis Y is normalize(G × S).
- Bisect Y and the normalized first joint covector. Both vectors are
  perpendicular to S, so the resulting frame is orthogonal and has
  unit scale. This compromises between the topographic gradient evidence
  and the discrete orientation of exposed joint faces.

Both change only the rotation. The chosen **bisector** also applies to
the lower-cost cover and placement queries. Keeping the same basis
matters for [projection support](../outcrop/transport.md) and for the
alignment of the chip, fault, snow and vegetation fields.

## Surface test

[contours.py](contours.py) uses the 0.5 m output grid of the
[Kartverket terrain service](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
Grid spacing says little about point density on a steep face. These
are overlapping samples and scales, and include interpolation effects.
The masks select terrain by height and inclination, without selecting
a particular rock colour. No sampling of the photograph enters the
estimate.

1. For radii 1, 2, 4 and 8 m, find contour and downhill directions on
   a low-pass tangent plane. Span the same **surface** distance in both
   directions. A fixed horizontal stencil would measure a much longer
   chord downhill. Project deviations from a four-times-longer chord
   onto the host normal. Combine the two residuals into a unit tangent
   vector d.
2. Measure gradient variances on the corresponding material levels.
   For each face of the frame take the transported diagonal covariance,
   times the squared weight used by the projection. Assume uncorrelated
   phases. Sum those matrices to obtain C. This approximates the
   unwarped mineral field and excludes postprocessing and direct light.
3. For unit host normal n, report dᵀCd / (tr(C) − nᵀCn). The denominator
   is the power in the local tangent. An isotropic prediction scores
   0.5. Report both a uniform mean and a mean weighted by 1 − n.z².

From the repository root with the usual geology dependencies and
`assets/strata.mat.zst`, run

```sh
OPENBLAS_NUM_THREADS=1 python3 research/geology/contours.py
```

| Group | Probes | Previous | Intersection | Bisector |
|---|---:|---:|---:|---:|
| Massif, slip, esk, strand | 1,014,636 | .51165 | .52663 | .52888 |
| Knoll, overlook, Hoven side | 1,014,897 | .49195 | .50872 | .51315 |
| Pooled by slope | 2,029,533 | .50256 | .51837 | .52162 |
| Pooled uniformly | same | .50248 | .51686 | .52007 |

The groups are cross-checks. The Hoven face was already known from
the visual diagnosis. The aggregate improvement is small. The thin
sample in esk actually favours the old frame, and the new direction
is still a regional approximation. A change to the small-scale field
alone gave a similar colour histogram but left the large diagonal bands.

## Rendering checks

For the unrolled 4K projection check in [transport.md](../outcrop/transport.md),
pass `--joints` to `transport.py` for current images. Low primary
projected area on the whole wall changes from .0144% to .0268% of
896,537 samples. The inside return changes from 3/406 to 2/406.
The old displaced-position lookup had 317/406.

The new basis changed the frequency distribution in motion. We tested
the 96 m joint layer at its previous −.56 mip bias and one third of a
level higher (−.23). A higher value admits more of the next prefiltered
band at the same pitch. Only this layer changes. The primary material,
its two spatial phases and the broad bed are filtered independently.

Use the lateral flights in [transport.md](../outcrop/transport.md).
Numbers are mean per-pair luma RMS after tracking, in 8-bit levels.

| Flight | Previous basis | Bisector, −.56 | Bisector, −.23 |
|---|---:|---:|---:|
| 1.52° along the Geiranger wall | 2.97 | 3.11 | 2.92 |
| 2.38° Hoven | 3.27 | 3.75 | 3.57 |
| 200 m | 3.29 | 3.43 | 3.20 |
| 20 m | 2.40 | 2.60 | 2.59 |

The smallest band loses 2–4% of its contrast to the filter on the first
three flights and none on the fourth. Four-pixel RMS changes by at most
.05 level between the filter settings. On the 20 m flight both detail
and tracking residual increased relative to the old basis. Hoven needs
further attention. Direction agreement on the static face alone doesn't
guarantee more stable motion.

With the [wall timing probe](wall_pass.cpp), two interleaved pairs of
40 frames at 1080p on a shared Radeon 780M gave 2.925 to 2.926 ms for
land at 5.5 km, 3.726 to 3.703 at 2 km, 7.825 to 5.981 at 500 m, 7.332
to 6.096 at 100 m and 5.995 to 5.193 at 20 m. Depth and other passes
varied too. Do not extrapolate a frame rate from these. The terrain-only
compute shader stayed at 128 allocated vector registers with no spills
or new reads. The projections still skip axes outside their support.
The direction of the face relative to each axis affects cost.
