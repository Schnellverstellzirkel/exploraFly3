# Shrubs on folded rock

The camera passes use the [Kartverket terrain and land cover](../../assets/SOURCES.md).
The [Geiranger vegetation photograph](https://commons.wikimedia.org/wiki/File:Geiranger_fjord_rocks_and_vegetation.jpg)
shows irregular green crowns and shadowed interiors near exposed stone.
Meneerke bloem's [Norwegian alpine scene](https://commons.wikimedia.org/wiki/File:Alpine_zone_with_dwarf_birch.jpg)
also shows a much lower, finer and more reflective layer against the sun.
The two places have different populations, light and scales. They guide shape
and inspection. No reference pixels enter the renderer.

## Registration

The old habitat gate rejected slopes above a rise of .78 per metre. It also
rejected the greenest survey cells. The new marginal population draws on
the same mineral exposure, soil occupancy and plant heights as the
[ground surface](../geology/heath.md). It uses the otherwise vacant
0.5 m, 1 m and 2 m candidates where the bank or alpine conditions permit.
The probability and crown span depend on local occupancy. A plant and a stone
still compete for one position. The result of that competition is decided
before applying species range and fade, so a shrub cannot become a boulder
by crossing the 70 m boundary.

The terrain bends horizontally at fractures. Each instance starts in its
unfolded survey bin. On the quarter-cell lattice let u, v be the local
fraction across one 2.5 m square. Interpolating a bilinear field on the two
triangles replaces the mixed term uv with min(u,v). Multiply the difference
by the mixed corner coefficient divided by 16 to recover the correction in
the original 10 m cell. This uses the same four samples as ordinary bilinear
interpolation. The renderer evaluates the two shears at this weight and uses
symmetric chords across the footprint to estimate a bearing plane.
Subsequent adaptive subdivision still approximates the sheared surface.
The taper at range and silhouette edges may differ from the ground mesh.

Using the camera to reconstruct chart positions changed the quantized support
normal in 304 of 5,028 matches as the camera crossed a near ledge. Deriving
the chart position from the integer source bin removes this source of
swimming. Wind remains separate. Two 28-frame pans of 1.8 m per simulated
second gave these results with 12 warm-up frames and temporal filtering.

| View | Matched pairs | New or unmatched | Normal, variant or mass changes | Maximum drift in mm |
|---|---:|---:|---:|---:|
| Near ledge | 5,028 | 18 | 0 | .0016 |
| Along shelf | 12,685 | 14 | 0 | .0050 |

The independent surface capture keeps the terrain depth before scatter.
The probe projects the raw GPU output onto that surface and estimates
signed separation along the stored normal. At 12 m all 188 tested ledge
roots projected onto vegetation. The centre 90% were between −.74 and
+.92 mm. At 6 m this was −.98 to +1.10 mm for 83 roots.
The estimate rejects grazing samples and reports deep intersections
separately. At other viewpoints the root can be occluded or the pixel
can land on the mineral side of a boundary.

## Projected leaves

[Botanical descriptions](https://www.treesandshrubsonline.org/articles/betula/betula-nana/)
give rounded dwarf birch leaves around 10–15 mm long. The previous
broadleaf shoots carried much larger pointed blades. At startup a branching
model grows a 250 mm reference shoot with 201 rounded blades, petioles and a
woody spine. Each blade has a roll, camber and taper. Its visible normal
projects onto a Lambert equal-area disc. A small depth raster captures the
disc coordinates, pigment and fractional coverage in the last unused
256² cell of the forest atlas. The same geometry supplies the sun mask.
The mip chain weights normals and pigment by coverage before the threshold
correction. Growth scales the reference dimensions.

[Visible-normal filtering](https://research.nvidia.com/sites/default/files/pubs/2015-08_The-SGGX-microflake/sggx.pdf)
motivated storing orientation separately from colour. This is a reduced
single-view estimate. It discards hidden surfaces and the distribution's
higher moments. A trial storing separate normal maps for both standard
silver birch sprays improved angular variation but left oversized silhouettes
and cost a second texture lookup. The dedicated dwarf shoot uses one lookup,
including a surface highlight that broadens over the footprint. Its angular
response is an approximation to the separate cuticle and diffuse terms
in [Bousquet et al.](https://www.ipgp.fr/~jacquemoud/publications/bousquet2005a.pdf).

Each leader still has five shoots. Each shoot turns its six vertices
across a fork with the shared edge following the twig. The spare byte of
the original vertex holds roll. The eight extra forms cost 30,720 bytes
of immutable geometry and no additional texture storage. At very short
range thin or edge-on forks can still read as planes.

## Intercepted light

The previous attenuation constants predated the change to curved
birch projections. Rebuilding the original study on the earlier branch
gave 6.98% and 7.09% projected area errors for the short and tall populations.
The corrected model fits a separate path density over six ellipsoids
per crown. On heath the sun also traverses those same six volumes on its
way to a leaf. The emitting shoot excludes a short sun-dependent interval.
All three forms use the original 224² CPU raster and original rejection limits.

| Form | Single volume area RMS | Six volumes area RMS | Flux RMS | Interleaved flux RMS |
|---|---:|---:|---:|---:|
| Short | 3.66% | .31% | .55% | .43% |
| Tall | 1.57% | .71% | 1.11% | .75% |
| Heath | 38.80% | .76% | 1.35% | .88% |

The single-volume heath control reuses the short model. The six-volume area
comparison tests three withheld azimuths at each of seven elevations per
plant form. The last column changes both azimuths and elevations. This
tests the approximation against plant geometry, without claiming agreement
with physical irradiance in a real stand.

## Reproduction

Run in a disposable output directory. Set `$out` to an existing writable directory.
Use a release build, no external shader replacements and a single GPU.

```bash
make -j2 -f Makefile -f research/shoreflora/lab.mk -f research/color/lab.mk \
    build/shoreflora-bushes build/shoreflora-lab build/color-probe
build/shoreflora-bushes
world=(4429.32644 -15079.89395 982.85434 34 -6 0 193.1 51.4 41)
lens=(1120 168 9.35 700)
build/color-probe vatn "$out/sub" --terrain --support --stride 2 --look "${world[@]}" "${lens[@]}"
SHORE_VIEW=eye SHORE_TAA=1 SHORE_WARMUP=12 SHORE_SAMPLES="$out/root" \
    build/shoreflora-lab vatn "$out/still" 20 1120 700 "${world[@]}" 168 9.35
python3 research/shoreflora/sockets.py "$out/root" --surface "$out/sub.f32" \
    --look "${world[@]}" "${lens[@]}"
world=(4432.66322 -15074.94698 982.22717 34 -6 0 193.1 51.4 41)
SHORE_VIEW=eye SHORE_TAA=1 SHORE_WARMUP=12 SHORE_SAMPLES="$out/walk" \
    SHORE_SERIES=all SHORE_TRAVEL=1.8 \
    build/shoreflora-lab vatn "$out/side" 28 1120 700 "${world[@]}" 168 9.35
python3 research/shoreflora/sockets.py "$out/walk" --frames 28 --travel 1.8 \
    --look "${world[@]}" "${lens[@]}"
```

The Python checks need NumPy and SciPy. Series capture drains the queue.
Measure performance separately with `SHORE_SERIES` unset.
