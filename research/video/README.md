# Low-level flight through a real cockpit camera

Three official camera records test what should stay attached to the aircraft, what should move with the landscape and what originates in the lens. The evidence most relevant to the Wyvern is **localized reflection of the interior in the canopy**. A second effect, a moving coloured ghost, crosses even an opaque brace. Assigning both effects to the transparent surface would put them on the wrong objects.

All observations below concern real flight. The aircraft, speeds, glazing and cameras differ from a Westland Wyvern S.4. They constrain the kinds of signals and their screen scale. They cannot certify the Wyvern's historical equipment, attitude, performance, or canopy material. The [IWM recognition film](https://film.iwmcollections.org.uk/record/5095) and [HMS Albion film](https://film.iwmcollections.org.uk/record/9398) have relevant catalog descriptions. I found no explicit public-domain designation for those films on their record pages and left them out.

## Source records

Each DVIDS record explicitly labels its B-roll public domain. See the [usage notice](https://www.dvidshub.net/about/copyright) for third-party, publicity, insignia and endorsement conditions. This is a private visual study. No recorded imagery or audio enters the game, its art, or its distribution.

> The appearance of U.S. Department of War (DoW) visual information does not imply or constitute DoW endorsement.

| Local file, relative to project root | DVIDS record and source credit | Camera and retained interval |
|---|---|---|
| `.cache/video/840385.mp4` | [Low-level flying through the Mach Loop](https://www.dvidshub.net/video/840385/low-level-flying-through-mach-loop), Tech. Sgt. Rachel Maxwell, 48th Fighter Wing, 14 April 2022 | Aft toward an F-15E crew member, overcast Wales, full 145.095 s, 8,697 frames |
| `.cache/video/835450.mp4` | [F-15E Low level aerials](https://www.dvidshub.net/video/835450/f-15e-low-level-aerials), William Lewis, Nellis Air Force Base, 19 April 2019 | Aft toward an F-15E crew member and both wings, mountains and desert, first 50.050 s, 3,000 frames. DVIDS lists the base in Nevada. No precise flight path was established. |
| `.cache/video/593020.mp4` | [A-10 low-level flying](https://www.dvidshub.net/video/593020/10-low-level-flying), Senior Airman Betty Chevalier, 355th Wing, 21 March 2018 | Forward through the A-10C cockpit, southern Arizona, full 30.063 s, 901 frames |

All three are 1920 × 1080 H.264, 8-bit 4:2:0, exactly one video track and **no audio track**. The first two are limited-range BT.709 at 60000/1001 fps. The last is untagged at 30000/1001 fps. Local files total 213,098,719 bytes. [clips.py](clips.py) checks stream metadata, every presentation timestamp in display order, and the SHA-256 of each encoded video payload via FFmpeg. All 12,598 packets passed. Maximum deviation from nominal timestamps was 5.56 µs. A regular timestamp series alone cannot rule out held pictures.

I selected only these three public-domain B-roll sources from the records above and kept the native video with FFmpeg stream copy. I used the 1920 × 1080 variants of the official HLS manifests for [Wales](https://www.dvidshub.net/video/840385.m3u8), [Nellis](https://www.dvidshub.net/video/835450.m3u8) and [Arizona](https://www.dvidshub.net/video/593020.m3u8). The local excerpts use the first 15, 5 and 11 transport segments respectively. For reproducibility, concatenate those consecutive transport segments in playlist order into standard input. The output command was

```sh
ffmpeg -v warning -nostdin -f mpegts -i pipe:0 -map 0:v:0 -c:v copy -an -sn -dn \
       -map_metadata -1 -movflags +faststart -f mp4 "$id.mp4"
```

All files remain in the local cache. Video Understanding confirmed the silent metadata, overviewed each clip at roughly ten evenly spaced times and inspected the shorter windows below. Measurements use the original decoded sample planes and native frame timing. The offline programs produce numbers only. No runtime dependency, frame cost or GPU memory is added.

## What to compare in motion

| Source and time from the first frame | Observation | Check in the renderer |
|---|---|---|
| 840385, 14–28 s | Fields and clouds rotate behind the harness as the head turns. The mask, hose, webbing and rear arc have distinct depths. | Keep camera, shoulder restraints and head as separate moving bodies. The visor follows the head. |
| 840385, 55.8 s and 83.5–84.5 s | A pale rounded reflection on the right sits over moving dark fields. A larger, fainter shape crosses the upper right clouds. The outside scene remains legible. | Test canopy reflections over nearby dark ground and distant bright cloud in the same bank. |
| 840385, 70.0, 98.0, 126.0 and 140.0 s | A road passes on the left, then individual nearby trees are visible in a later bank. Low cloud curls around ridges, then a cloud deck is visible below. | Evaluate fine moving vegetation, shadowed valley contrast, and transition above cloud separately. A strongly blown sky is unnecessary under this overcast light. |
| 835450, 0–10 s | Small arc-shaped scratches stand out against blue sky. Snow on a distant ridge stays distinct from foreground scrub. | Localized wear should vary with incident light and background contrast. |
| 835450, 15–20 s and 34.8–36.8 s | An oblique, lined card-shaped reflection stays left of the pilot while the horizon rolls. At 20 s the visor has a concentrated glint, the left wing in the image carries blue streaks, and clouds cast shadows over the slope. At 34.8 s the helmet shell catches the sun during a head turn. | Compare several reflection directions within one view. Surface normals, roughness, cabin occlusion and illumination differ on glass, visor, shell, buckles and wing. |
| 835450, 40.0–45.0 s | A small pink ghost sits by the top edge at 40 s. At 45 s a shaded visor and dark cockpit remain readable as the valley walls enclose the aircraft. | Check local highlights and the exposure of faces in a backlit cabin. |
| 593020, 3, 12, 15 and 24 s | The horizon moves from a steep bank through nearly level, into the opposite bank, then returns close to level. The arch and attached hardware stay almost fixed. Separate panes and the central combiner change the outside colour and contrast. | Compare the forward instrument coaming separately from the scenery. The Wyvern has a different layout. |
| 593020, 14.4–16.4 s | A small yellow-green ghost traverses the upper right opaque arch with a broader pale lift on the bright side. It leaves the arch while the aircraft is still banked. | A lens effect can cross an opaque object. A canopy-only reflection cannot explain this appearance. |

## Separating local contrast from camera response

[contrast.py](contrast.py) takes the median native Y′/Cb/Cr code within each sample box. For localized features it subtracts the mean of two symmetrically placed comparison-box medians in the **same frame**, then summarizes these differences in time. This cancels an affine background slope if the flanks are good proxies. It does not undo tone mapping, compression, clipping or background variation. The offsets are apparent code differences, unsuitable as additive linear radiance or glass coefficients.

| Candidate and seconds | Samples | Centre Y′ | Flanking Y′ medians | Paired ΔY′, 10th / median / 90th percentiles |
|---|---:|---:|---:|---:|
| Wales rounded reflection, 55.255–56.957 | 18 | 120 | 91, 85 | 30.8 / 32.5 / 35.0 |
| Wales rounded reflection, 83.000–84.701 | 18 | 118 | 89, 83 | 31.0 / 32.0 / 35.3 |
| Nellis card shape, 17.000–20.404 | 18 | 206.5 | 167, 185 | 26.9 / 30.3 / 32.0 |
| Nellis card shape, 35.002–36.403 | 8 | 209.5 | 185, 190.5 | 19.6 / 22.0 / 24.2 |
| Arizona sample before local peak, 14.014–14.314 | 4 | 64.5 | 49, 72.5 | 1.6 / 3.3 / 3.9 |
| Arizona sample under ghost, 14.815–15.516 | 8 | 106.5 | 58, 82 | 29.9 / 35.3 / 39.7 |
| Arizona sample after local peak, 15.816–16.016 | 3 | 68 | 52, 78 | 1.8 / 3.0 / 4.2 |

The card estimate fails a useful stress test. At 34.201–34.801 s before the second clean window, bright background structure crosses a comparison box. The four-frame median residual reverses to −14.25. Screen contrast alone is ambiguous. Check the moving clip before interpreting a numeric signal. For the arch, the opposite side and dark coaming change by only one code while the local excess rises about 32 codes. A global exposure change alone is inadequate.

The apparent ghost itself moves. In a separate check, I located the warm patch inside the upper arch using the existing 4:2:0 samples. The region spans `[1420,1650) × [126,354)` on the full-resolution grid. Select chroma cells with Cb < 126, Cr > 122 and top-left luma strictly between 78 and 146. Weight positions by `128 − Cb`. This descriptive threshold is specific to the study region. It is never applied to gameplay. The centroid moves from (1531, 232) at 14.414 s through (1551, 281) at 15.015 s to (1568, 290) at 15.415 s. Late in the sequence the feature is already outside the contrast sample while still visible on the brace. Varying the Cb threshold to 124 or 128 moves each of those three centroids by less than 4 px. The looser threshold also reports a spurious patch at 14.014 s. Changes in area and overlap make the first and last faint detections less reliable.

In the two forward Arizona windows, side panes and centre glass show sunlit desert. Comparisons use 12 frames spaced by six frame intervals per window. These are simultaneous samples of different ground, viewing angles and panes.

| Time | Left Y′/Cb/Cr | Forward | Right | Through the central combiner |
|---|---|---|---|---|
| 11.511–13.714 s | 198/103/141 | 198.5/116.5/135 | 200/111/138 | 155/114/134 |
| 23.991–26.193 s | 201/100/143 | 201/117/136 | 193/109/140 | 156.5/112.5/137 |

The median paired combiner deficit is 42 and 45 Y′ codes. The left pane differs from the forward pane by −14 and −16 Cb codes despite close luma. Treat separate transmission paths as a testable hypothesis. An A-10 combiner or side-window tint is not an authoritative appearance target for a 1950s naval aircraft.

## How much of the apparent speed comes from the ground?

[Kalal, Mikolajczyk and Matas](https://cmp.felk.cvut.cz/~matas/papers/kalal-2010-fb_track-icpr.pdf) use a return trip to detect failed point tracks. [Reijalt et al.'s 2026 real-world flow study](https://arxiv.org/abs/2607.10470) identifies large displacement, repetitive texture, occlusion and illumination changes as difficult cases. For these small windows, [tracking.py](tracking.py) uses a transparent measurement with an explicit reject option.

At each of 35 fixed sample centres per region, compare a 25 × 25 luma patch over a ±60 px integer search by zero-mean normalized cross-correlation. Drop patches with standard deviation below four code values, peaks below 0.80, maxima at the search boundary, or competing peaks outside a 9 × 9 neighbourhood within 0.02 of the winner. Match back with the same tests and require at most one diagonal pixel of closure error. A second 33 × 33 measurement checks sensitivity to support size. Unit checks cover a translated numeric array with a brightness offset, a stationary array, an empty patch and a repetitive pattern. The patches overlap. These are descriptive statistics of accepted matches, with a bias toward higher contrast, slower and less deforming features.

| Source and time | Luma region | Accepted / 35 | 25 px support, displacement P25 / P50 / P75, px | 33 px support, median px |
|---|---|---:|---|---:|
| Arizona 12.012 s | Ground in port pane | 17 | 36.6 / 40.0 / 47.2 | 41.4 |
| | Ground through centre pane | 35 | 3.4 / 5.0 / 6.6 | 5.0 |
| | Cockpit textile | 35 | 1.0 / 1.0 / 1.0 | 1.0 |
| Arizona 23.991 s | Ground in port pane | 15 | 44.5 / 47.4 / 51.6 | 47.4 |
| | Ground through centre pane | 25 | 2.8 / 3.6 / 5.7 | 4.0 |
| | Cockpit textile | 25 | 1.0 / 1.0 / 1.0 | 1.0 |
| Wales 97.998 s | Nearby crowns | 19 | 35.5 / 39.8 / 42.8 | 40.2 |
| | Higher meadow in view | 14 | 14.3 / 14.4 / 16.3 | 15.7 |
| | Harness | 25 | 0.0 / 0.0 / 0.0 | 0.0 |

These pairs are separated by 33.367 ms each. At 12.012 s the foreground port-pane median is eight times the forward median. In Wales it is about 2.8 times the meadow value. Framing, scene depth, radial position and rotation all affect these ratios. A zero integer displacement can hide subpixel motion. At 20.003 s in the Nellis material only two matches for nearby fine scrub survived this interval, and none survived with 33 px support. This evidence is too weak to estimate that slope's speed from the pair. Halving the time step to one native frame (16.683 ms) gives 17/35 and 12/35 near matches. The resulting medians are 16.0 and 17.8 px, compared with 1.4 px at the ridge and 1.0 px at the harness. Median near correlation is just 0.82. This supports a large difference between regions with lower confidence in the exact magnitude.

For a **hypothetical** 0.40 ms exposure, the Arizona 40–47.4 px foreground displacements imply about 0.48–0.57 px of integration at 1080p, even though frame-to-frame travel at 240 Hz would be about 5–6 px. The formula is `blur_pixels ≈ observed_pixels × exposure_seconds / interval_seconds`. A 1/120 s exposure would give 10–12 px on those same features. The source shutter speeds are unknown. This illustrates why a single screen blur proportional to FPS or throttle would smear the cockpit and ridge incorrectly. Evaluate the projected motions of world points and attached hardware separately. Choose shutter from the simulated camera, then test history rejection against those motions.

## What the camera and canopy should each supply

* **Glazing.** A reflected cockpit object stays coherent as the scenery moves behind it. The physically relevant radiance is the first visible surface along the reflected ray, which may be the coaming, instruments or another window. A map containing only sky and an average ground colour cannot produce the nearby lined reflection. An aircraft-local reflection approximation should preserve occlusion and direction, with the outdoor environment where the reflected ray actually escapes. Reuse an existing local visibility representation if practical. This study supplies reference evidence and no timings for a new rendering pass.
* **Transmission.** At the time of this audit `shaders/glazing.frag` used 0.065 inside alpha and scaled reflected environment by 0.09 times a single-interface Schlick term. The effective environment coefficient at normal incidence was 0.00387. A clear uncoated thin plate in air is a useful radiometric check. [Shimadzu's PMMA sample](https://www.shimadzu.com/opt/products/ref/ref-app03.html) measured index 1.492584 at 589.3 nm. The [thin dielectric treatment in PBRT](https://www.pbr-book.org/4ed/Reflection_Models/Dielectric_BSDF) sums internal reflections. With the two [Fresnel polarizations](https://www.rp-photonics.com/fresnel_equations.html) summed independently, the unpolarized two-interface reflection is `Rs/(1+Rs) + Rp/(1+Rp)`. This yields 0.0752, 0.0909, 0.1501 and 0.3805 at 0°, 45°, 60° and 75° respectively. The [existing sight helper](../../shaders/sights.glsl) already implements the one-square-root, one-division form for a different refractive index. Generalizing its parameter would avoid an extra model. Fresnel weight must multiply the proper reflected radiance. Applying the full weight to a bright sky surrogate for a dark cockpit would wash out the image. Real compound canopies may add absorption, coating, curvature, polarization and secondary images. The PMMA values are a transparent baseline.
* **Camera.** [Talvala et al.](https://graphics.stanford.edu/papers/glare_removal/) measured loss of contrast due to scattered light inside cameras. [Qian et al., CVPR 2026](https://xiaolongqian.github.io/DeVeiler-page/) treat stray glare as varying across the field independently of scene depth. [Hullin et al.](https://pure.mpg.de/pubman/item/item_3567600_1/component/file_3591754/HullinEtAl-LensflareRendering-SIGGRAPH2011.pdf) model flare paths through a lens. [Bodonyi et al.](https://doi.org/10.1007/s00371-024-03625-7) precompute sparse polynomial transfer to reduce repeated ray work. This would require a lens prescription. The records here do not identify one. In gameplay, first check whether a strong source can reach the lens, allowing an off-axis source. Keep a weak spatially varying veil and any ghost downstream of scene and canopy shading, before tone mapping. An uncalibrated flare sprite, a fixed scratch pattern on the final screen, or a permanent exposure lift would all survive lighting changes where the observed signal disappears.

## Repeat the checks

From the repository root with the three private files in place, use Python 3, FFmpeg and ffprobe. The two measurement programs use NumPy and the tracker also uses SciPy.

```sh
python3 -B research/video/clips.py
python3 -B research/video/contrast.py
python3 -B research/video/tracking.py
```

On the shared workstation, prefix each command with `env FLY_JOB=cpu .cache/reserved`. No graphical or audio device is opened. One pass on the shared Ryzen 7 7840HS, constrained to one SMT pair, took 11.09 s for contrast and 11.23 s for tracking including imports and decode. GNU time reported maximum resident set sizes of 91,080 and 107,864 KiB respectively. Those maxima describe the largest process. Concurrent aggregate memory may be higher. These are offline checks under contention. They do not measure game throughput.
