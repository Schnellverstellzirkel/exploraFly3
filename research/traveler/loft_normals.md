# Which side of the coaming faces the sky?

Inspect the light on the felt behind the receiver from above. In cabin
metres place the eye at (.510, .425, .180) and look at (.520, .920, −.205)
with 12° vertical field of view, clean, 1280 × 720. In the 12.8 s pose,
the cloth to the right of the case showed a dark sawtooth cutting across
the grain and fine bright triangles on the cowl. The blade and case
could cast neither shape. On one offending cloth triangle, the three
normal heights were .977, .974 and −.971. Interpolation passed close to
zero before normalization.

The [surface derivatives](https://pbr-book.org/4ed/Geometry_and_Transformations/Normals)
have a consistent ordering across these open sheets. The survey runs
right then aft, continuing down around the rolled edges. Use the same
outside, ∂v × ∂u, for winding and for every sampled normal. Deciding
the sign from the eye at each vertex introduced opposing normals where
the line of sight grazed a crest. The [indexed mesh test](loft_normals.cpp)
reported 66 triangles with both signs on the cowl, 27 on its seal, 71 on
the felt and 29 on the lip.

Eight lip triangles still failed after fixing the orientation. At the
outer end, the tangent along the brow nearly parallels the transverse
1.8 mm roll. Even steps around that arc left a jump of over 140° between
neighbouring normals. As in [Open Cascade's angular deflection criterion](https://github.com/Open-Cascade-SAS/OCCT/blob/master/dox/user_guides/mesh/mesh.md),
measure the turn of the surface normal. For the existing three steps,
spherically interpolate the top and front **unit** normals at equal
angles, then recover the corresponding roll parameters accounting for
the two cross product lengths. This preserves the circular section and
its contact lines with the same vertex and index counts.

```sh
make -f Makefile -f research/traveler/loft_normals.mk build/traveler-loft-test
build/traveler-loft-test
```

All 4,248 triangles on the original surfaces pass. The lowest dot
product of a vertex normal with its triangle is .582 and with a neighbour
.382. In the close check the dark boundary now follows the edge of the
receiver's cast shadow.

At 1920 × 1080 compare the original head track with revision `3080574`.
For each of 930 F4 frames, take one native sample at offset (2,2) per
4 × 4 [class cell](gaps.md), including boundaries, outside the titles.
On 8,292,449 samples for those four parts RGB MAE against the pilot
changed from 13.5274 to 13.5279 and temporal Y′ MAE from 9.5980 to
9.5976. The native track sees little of the back slopes. At 13 s the
largest single-channel change in the clean and F4 game captures was
five codes. Both captures matched the 13-draw preview byte for byte.
The adjustment runs once during mesh construction.

## Folded keeper

The [revised cowl](cowl.md#hinge-and-windshield-foot) includes a small
fold over the seal. The width parameter of this piece runs forward,
opposite to the adjoining bead. Give each patch its own cross product
order. In the integrated mesh this turns exactly 96 triangles upward,
restores the bright top of the keeper and leaves the other lofts
unchanged. All 7,032 triangles pass the same test.

Compare against `38a2924` on its new camera track. Project the 30 × 16 mm
patch at the windscreen foot on a .5 mm grid, rejecting samples next to
the image edge or title. In the middle second of every three, 323,148
samples remain. Y′ MAE falls from 24.30 to 23.71 and first-difference
MAE from 7.48 to 7.30. The modeled keeper still looks uniformly bright
where the recorded fold has a dark edge.
