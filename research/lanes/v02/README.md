# Staged lane update

This is a private experiment for v0.2. The normal build uses the
[shipped layer](../README.md). The experimental asset and shader
interpret the paint field together. Keep the two versions paired
when rendering. They use identical road clearance and list layouts.

## Sources and scope

Contains data under the [Norwegian Licence for Open Government Data](https://data.norge.no/nlod/en/2.0)
distributed by [Statens vegvesen](https://dataut.vegvesen.no/dataset/nasjonal-vegdatabank).
The prototype adapts NVDB Vegoppmerking, langsgående (object type 99)
and Vegdekke (241) via [NVDB Les](https://nvdbapiles.atlas.vegvesen.no/swagger-ui/index.html?urls.primaryName=Vegobjekter).
Accessed 2026-12-26. See the [road credits](../CREDIT.md) and
[bridge credits](../BRIDGES.md) for additional attribution. The stone
material uses [Rock Face 03](https://polyhaven.com/a/rock_face_03)
by Poly Haven, [CC0](https://polyhaven.com/license). The game simplifies
these observations and changes the terrain. No endorsement is implied.

* [Product specification for longitudinal markings](https://tfprod1.sintef.no/datakatalog/eksport/produktspesifikasjon-2.39/99.pdf)
  and the [feature catalogue](https://objektkatalog.geonorge.no/Objekttype/Index/EAID_BD5ED811_F436_430f_B55D_2B97D03479A7)
  distinguish broken edges, warning, divider and double lines.
  [N302, 2025 edition](https://store.vegnorm.vegvesen.no/n302)
  and [the dimensions on page 21](https://kudos.dfo.no/documents/348110/files/45332.pdf#page=21)
  inform the nominal dash cycle. The shader estimates 3 + 3 m broken
  edges and 9 + 3 m warning or 3 + 9 m divider patterns. Posted speeds
  and location-specific restrictions are outside this model.
* The 954 marking and 326 paving records are matched by the same
  midpoint and heading test used for widths. Only lines and multilines
  qualify. An asphalt inference requires an explicit asphalt material.
  Historical oil gravel, ambiguous polygons and unsupported paint types
  are excluded. Road category remains the fallback.
* On 281.1 km of source highway after trimming the bridge interfaces,
  263.98 km have relevant longitudinal records. Of 252.19 km with one
  unambiguous edge style, 78.86 km disagree with a width-only solid-edge
  rule. The largest error in Olden occurs at short width increases where
  the road retains broken edges. Another 2.56 km classified as likely
  gravel receive pavement or marking evidence. These figures precede
  clipping to the game islands.
* Keep widths, coordinates and simplification breaks unchanged. For
  each simplified segment, use the class covering the greatest input
  length. Four profiles each in two material classes encode bare asphalt,
  10 or 15 cm dashed edges, a solid edge with no centre, 10 or 15 cm
  warning lines, broken dividers and double yellow. Two bits of the
  original phase select the profile. Seven phase bits provide 4.69 cm
  steps for 6 m cycles and 9.38 cm for 12 m cycles. Paint remains
  symmetric. Mixed and directional markings are approximate. There are
  still abrupt shoulder changes at width boundaries.
* The staged material approximates Gaussian tyre ruts 23 to 38 mm deep
  by changing normals. It uses two mip-filtered aggregate samples at
  different scales and softens gravel margins. Geometric height stays
  on the terrain, so banked roads crossing steep slopes still inherit
  the terrain's large-scale cross slope.
* The airframe reflection uses a stereographic Jacobian. For ray
  `v` and hemisphere sign `h`, define `k=1+h*v.z` and
  `pole=(v.xy/k,h)`. The normalized derivatives are
  `(1,0,0)-v.x*pole` and `(0,1,0)-v.y*pole`. Scale by `k` and intersect
  with the tangent plane. The sign follows the active map tile, including
  its overlap where the ray points into the opposite hemisphere.
  A double-precision finite-difference comparison tested 63764 tangent
  derivatives including 14887 overlap rays. Relative RMS was 4.37e−10,
  maximum 1.01e−8. This isolates the math from float shader rounding.

## Reproduce privately

Begin with the source extracts and private renderer in the
[main procedure](../README.md#gpu-measurement). The private builder
applies a unified diff to a new file under `.cache/lanes/v02` using
the `patch` utility. It compares all 280079 duplicated records with the
shipped file and rejects changes to any page, list, coordinate or width.
No normal build target references this directory.

```sh
research/lanes/v02/fetch
(cd .cache/lanes/v02 && sha256sum -c ../../../research/lanes/v02/source.sha256)
python3 research/lanes/v02/paint.py
python3 research/lanes/v02/probe.py
make -s -f Makefile -f research/lanes/lab.mk -f research/lanes/v02/lab.mk \
    BUILD=build-lanes -j2 build-lanes/lanes-v02
build-lanes/lanes-v02 .cache/lanes/v02/marked.efl
research/lanes/v02/stage
tools/validate build-lanes/lanes-check .cache/lanes/v02/marked.efl --source
(
    export LANES_ASSET=.cache/lanes/v02/marked.efl
    for scene in olden low vatn; do
        .cache/lanes/v02/lanes-bench 96 "$scene"
    done
    .cache/lanes/v02/lanes-reference olden .cache/lanes/v02/olden.png
    tools/validate .cache/lanes/v02/lanes-look .cache/lanes/v02/crossing.png \
        5428 4090 22 301 -17 -3 193 51 59 1024 320 12 576 assets/olden.efh
)
```

Measured with the same paired 1080p protocol and RTX 4060 Laptop GPU as
the shipped layer. The following are paired delta milliseconds.

| Scene | Land p50 / p95 / p99 | Mirror p50 / p95 / p99 | Total p50 / p95 / p99 |
| --- | --- | --- | --- |
| Olden | .02150 / .26010 / .97178 | .00131 / .01821 / 1.10285 | .02282 / .56669 / 1.21846 |
| Low village | .06963 / .23859 / 1.04653 | .00934 / .62141 / 1.17965 | .07971 / 1.02208 / 1.25152 |
| Vatn | .00307 / .00717 / 1.18272 | .00035 / .00227 / .00339 | .00474 / .01933 / 1.18253 |

The two runs have similar medians. Contention makes small speed
differences and the long timing tails inconclusive. The staged file is
2401234 bytes with unchanged 3709560-byte GPU size. Its SHA-256 is
`5b921d21c67031e91c6917e02314aa720387579416205829c18d8ce087abf3f4`.
The source clearance tests reproduce the shipped distances. Separate
native camera comparisons in the [main notes](../README.md#native-camera-checks)
show reduced high-frequency contrast and a remaining gap from the
reference photograph.
