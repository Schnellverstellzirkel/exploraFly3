# Vegetation on rock benches

A crack is a possible site for roots. A crown grows out over the exposed
rock beside it. The [first site model](niches.md) used the same footprint
for both. On green shelves it also shaded the foliage with the normal of
the stone and amplified the bright side twice, once in the aerial
measurement and again in direct light.

## How large is a clump?

[heath_sites.py](heath_sites.py) samples four square kilometres of
paired ground and surface rasters at 0.5 m. In each, take sites on green
unforested slopes with vertical normal component 0.61–0.84. Find the
shortest Euclidean distance from the observed surface to a column of
ground within 4.5 m. A vertical difference alone overstates the separation
on a slope. Measure its variation along contours and uphill on a basis
tangent to the ground. All lengths are in metres.

| Site | Count | 25% | Median | 75% | 90% | 1 m across / up | 3 m across / up |
|---|---:|---:|---:|---:|---:|---:|---:|
| Knee | 9852 | .098 | .199 | .485 | .827 | .211 / .178 | .358 / .322 |
| Massif | 2076 | .191 | .312 | .601 | 1.179 | .237 / .199 | .426 / .354 |
| Overlook | 8488 | .027 | .099 | .290 | .667 | .227 / .193 | .355 / .344 |
| Strand | 14873 | .098 | .181 | .375 | .689 | .186 / .158 | .300 / .283 |
| Synthetic, filtered | | .075 | .165 | .458 | .826 | .202 | .304 |

The last two columns give the square root of the semivariance. The two
returns include rock, interpolation, classification error and seasonal
growth. They constrain scale and spacing. They cannot identify individual
plants. Data adapted from [© Kartverket](../../assets/SOURCES.md)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

## Response

[heath.py](heath.py) grows smaller shoots around scattered centres, then
integrates the open hemisphere in 24 directions. Average the unnormalised
horizontal moments, sky access and square root of height across footprints.
The 32 m field lives in the 349,524 bytes after level zero of the drainage
layer. Water uses integer level-zero reads. The land pass samples only
levels one through nine, with a single filtered read on suitable slopes.
The site model still determines whether anything grows there. Project
the height and light response on a horizontal chart warped with the stone,
attenuate it towards vertical faces, and converge to its means over
0.82–1.6 m footprints. Store no additional texture or descriptor.

Run at the repository root with Python, NumPy, SciPy, tifffile and zstd.
The survey comparison needs the Kartverket service or a warm cache.

```sh
python3 research/geology/heath_sites.py --cache .cache/survey
python3 research/geology/heath.py .cache/check-heath.zst
cmp .cache/check-heath.zst assets/heath.mat.zst
make -f Makefile -f research/uplands/probe.mk build/uplands-mapping
tools/validate build/uplands-mapping
```

All nine regional layouts matched every base texel and every mip byte.
On the same Hoven shelf as in [niches.md](niches.md), Y′ percentiles
10/50/90 changed from 60/100/173 to 57/85/149. The photograph gives
39/81/127. High-pass standard deviation at σ = 1 px changed from 15.35
to 15.21 against 14.79 in the photograph. Steep face percentiles held at
46/80/138. The reference has local exposure edits. Judge feature spacing
and structure separately from absolute light. The shelf still has too much
directionality and the shading cannot move a silhouette.

A 44 m/s cross-flight at 500 m gave tracked RMS residuals 2.83 → 2.85
in the direct view, 3.00 → 2.98 through glasses. Paired 1080p land pass
timings on the Radeon 780M used alternating order at every camera pose
(`build/wall-pass 86 1080 --pair OLD/build/shaders`). At 5500, 2000, 500,
100 and 20 m the median changes were −.007, +.053, +.268, +.229, +.096 ms
respectively. The independent three-projection experiment cost +.525 and
+.631 ms at 500 and 100 m. These measurements apply to the development GPU
and this particular mountain traverse.
