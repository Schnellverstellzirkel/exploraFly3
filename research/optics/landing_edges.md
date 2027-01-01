# Dark and light sides of moving F4 edges

The [Grumman approach](https://youtu.be/SvJ_o_QdmI0?t=118) provides
930 frames of synchronized 1080p30 replay from second 118.
The [Blue Line landing](https://www.youtube.com/watch?v=JDKAohJXYpI)
provides 576 portrait 1080 × 1920 AV1 frames. The
[Waco landing](https://www.youtube.com/watch?v=9Yh4t5KET40&t=14s)
uses a portrait picture inside a 1920 × 1080 H.264 edit. Use 1,800
frames at 30000/1001 Hz from 14 s and keep the central 792 columns
to avoid titles and pillarboxes. These last two recordings check
transfer across aircraft and encoding histories.

## Diagnosis

In the native crops at 13 and 24 s, the lining blends too gradually
into the seal. The rim of the compass shows too much variation in
motion while the face of the dial looks unusually clean. A stronger
lateral colour tail made the rim bluer but less stable. Recentring the
nine near-disc samples also failed to improve moving silhouettes.

As [Lee et al.](https://library.imaging.org/admin/apis/public/api/ist/website/downloadArticle/ei/38/8/IQSP-256)
show, depth complicates natural edge measurements.
[The camera study](edge_motion.md) separates five material boundaries.
The local slope and 50% crossing remove position and angle from the
median profile. Surface finish, motion blur, neighbouring structures and
the codec still matter. The [new test](landing_edges.py) also compares
unregistered views. It groups profiles by inward or outward direction,
step height (split at 95 Y′ codes) and brighter plateau (split at 145
and 190). Common groups with at least 80 accepted scans get equal weight.

## Response

[Hardware ISP controls](https://doc.sophgo.com/cvitek-develop-docs/master/docs_latest_release/CV180x_CV181x/en/01.software/ISP/ISP_Tuning_Guide/build/html/5_Module_Function.html)
separate overshoot and undershoot.
[MOD-ISP §S2](https://arxiv.org/html/2612.18891v1) gates detail recovery
continuously. In [F4 development](../../shaders/camera_delivery.glsl)
a dim, optically spread step now needs less agreement between the
fine and broad bands for recovery. The shader reuses the near-disc fraction
from the [optical integral](../../shaders/glasses.comp). Shutter blur
contributes no extra gain. It recovers the darker side where the step
is large and the direct signal exceeds the noise floor. It also limits
overshoot on bright returns and pools more charge variance in regions
of high dispersion. These are engineering approximations. The lens, exposure,
geometry, codec, projection and controls stay fixed.

## Measurements

Both builds (`083ce56` and `ea2d063`) used the stock pilot and a
freshly compiled recording shader. The [fit and check windows](../traveler/compare.py)
cover 180 and 240 frames. Each number below is a mean absolute error
in codes. Measure Y′ in studio range and B′−Y′ and R′−Y′ after
subtracting plateau colours, in full range.

| Median profile comparison | Before Y / B / R | After Y / B / R |
|---|---:|---:|
| Five boundaries, fit | 3.729 / 4.176 / 3.536 | 3.578 / 4.146 / 3.558 |
| Five boundaries, check | 3.934 / 4.243 / 4.115 | 3.819 / 4.196 / 4.122 |
| Five boundaries, all | 3.886 / 3.967 / 3.580 | 3.744 / 3.954 / 3.593 |
| Angular groups, Grumman (12) | 3.910 / 3.502 / 2.655 | 3.880 / 3.490 / 2.689 |
| Angular groups, Blue Line (9) | 5.062 / 7.304 / 3.727 | 5.058 / 7.242 / 3.725 |
| Angular groups, Waco (12) | 5.604 / 6.287 / 4.331 | 5.564 / 6.283 / 4.356 |

The largest improvement is on dim edges. The lining’s 20–80%
rise shrank from 2.62 to 2.38 px against 2.27 in the pilot video.
Its undershoot rose from 3.5% to 7.1% against 10%. The upper seal
overshoot fell from 12.8% to 12.2% against 9.6%. The post error
rose by 0.17 Y′ code. The compass rim remains broad at 1.96 versus 1.25 px.
The two independent landings show small, mixed differences.

Median profile change at 3–9 px/frame rose from 1.71% to 1.80%
of step height against 2.32% in the recording. The end-to-end
[comparison](../traveler/compare.py) gives unchanged RGB MAE of
7.244 and temporal Y′ MAE of 3.623 → 3.616.

The 30 frames at second 13 separate camera and distribution effects.
Lining profile error drops 3.06 → 2.00 in lossless RGB and 3.08 → 1.99
after H.264. Both exports include the shader’s recording stage.
H.264 reduces the new rim’s
B′−Y′ excess from 25.9 to 23.2 codes and variation along the edge from
6.13 to 5.62. The recording measures 38.2 and 4.43 respectively.

## Transfer to the Wyvern

Across 54-frame clips of Olden and Geiranger from seconds 4 and 15,
the first 12 frames show −2.2% to +0.6% change in median
[dial detail](delivery.md) and at most 0.26 code in median brightness.
Limiting all highlights in dim areas cost up to 7.6% of dial detail.
Each full clip shares only 4–7 angular groups with the landings.
Changes in Y′ error range from −0.11 to +0.13. The small samples do
not establish an improvement across unrelated landscapes.

The [control replay](readout.md#reproduction) gives p90 epipolar errors
of 1.00 → 1.04 px in the wing glance, 0.47 → 0.47 on the panel and
0.65 → 0.63 while banking. Clean captures at game second 13 in Kerrville
and second 4 in Olden were byte-identical across builds.
[GPU validation](delivery_check.cpp) found no neutral reversals, tint or
flat-field fluctuation. Alternating builds in ABBA then BAAB order
on a Radeon 780M at 1080p gave mean resolve times of 2.214 → 2.233 ms
in Kerrville and 2.220 → 2.190 ms in Olden. Both differences fall
inside the run variation. No new textures, fetches or passes.

## Reproduce

Use the [export and timing commands](edge_motion.md#reproduce) for
both builds. Make an additional pair of one-second native F4 exports
from second 13 with the same settings, one lossless RGB and one H.264.

```sh
python3 -m research.optics.edge_motion "$SOURCE" "$BEFORE" "$AFTER"
python3 -m research.optics.edge_motion "$SOURCE" --start 13 --count 30 --clips \
    before.mkv before.mp4 after.mkv after.mp4
python3 -m research.optics.landing_edges --kerrville "$SOURCE" \
    --captain "$CAPTAIN" --waco "$WACO" "$BEFORE" "$AFTER"
```

For each route use `--single --route 1` or `--single --route 2` with
`--mount cockpit --glasses --start 4 --size 1920x1080 --fps 30 --seconds 1.8 --mute --film route.mp4`.
Repeat with `--start 15`. Pass the before and after route files to
`landing_edges --fjord` and [delivery](delivery.md#reproduce) with
`--flight`.
