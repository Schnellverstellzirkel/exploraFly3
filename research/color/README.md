# Tracing colour through the flight renderer

The strongest errors have different causes even within one frame. At a fixed pose, the Olden fields have too much blue after the light has crossed the valley. Direct sun accounts for most of the excess brightness on two Olden summits. In Vatn the same cloud change helps water while hurting adjacent cliffs. In Tafjord, ice and rock disagree in opposite directions within a single patch. These distinctions matter when changing an illuminant, material or camera response.

This study uses the three original sRGB photographs locally, with no change to their pixels. The instrumented code runs in a separate executable. No colour from these photographs, inferred exposure, light direction or per-region correction is stored in the game. Terrain adapted from © Kartverket under CC BY 4.0. See [asset sources](../../assets/SOURCES.md).

## Survey

The [21 survey areas](../matching/areas.json) include Olden 0–9, Vatn 10–15 and Tafjord 16–20. Supplementary areas S0–S2 isolate three Olden fields, S3 and S4 sample gaps in the sky and S5 takes the land in Vatn's cove. Coordinates in [audit.py](audit.py) refer to the unscaled original pixels, with the origin at top left.

The primary observation below is a 26 December 2026 13:12 UTC build, after the geology update, before the adaptive shadow response. The first comparison column uses the earlier 12:48 build. Multiple components changed between builds. Read those differences as an integration check. The controls below change one quantity at a time. The two land shader binaries had SHA-256 prefixes `577b6411c00d` and `125ca9e0f5d1` respectively. The display shader had prefix `ac0b30c638c5` in both.

* Each cell is a disjoint 16 × 16 tile, or 8 × 8 in a supplementary area. Exclude cockpit and visible aircraft outlines, erode the engine's sky, land and water regions by 4, 12 and 6 pixels at Olden, Vatn and Tafjord respectively, and reject pixels where replay disagrees with the stored HDR frame. Require at least half the tile. The engine class is a proxy for the photographed class. Differences in snow lines and the exact positions of clouds, waves and shadows remain.
* Average linear display RGB per tile, then convert to [CIELAB](https://www.cie.co.at/publications/colorimetry-part-4-cie-1976-lab-colour-space-1) using the native [sRGB D65 white](https://registry.color.org/rgb-registry/srgb). Use the same primaries and white for both images. This avoids an intermediate D50 conversion. [CSS Color 4](https://www.w3.org/TR/css-color-4/) gives the transfer and colour conversion equations.
* **Early**, **12** and **AE** are medians of [CIEDE2000](https://www.cie.co.at/publications/colorimetry-part-6-ciede2000-colour-difference-formula-1) over tiles, at the earlier meter endpoint, current fixed gain 12 and current meter endpoint. The remaining columns refer to the latter. The native endpoint gains were 11.1210, 16.1221 and 7.2639 respectively. Dynamic-range compression is held at zero here and measured separately below. **p90** shows the upper tail. Signed medians are engine minus photo. Positive L* means brighter, positive a* redder, positive b* yellower. **CH** retains the weighted chroma, hue and rotation terms of ΔE00 with its lightness term removed. **OK** is median Euclidean [Oklab](https://bottosson.github.io/posts/oklab/) distance × 100.
* **Shift** gives the range over the nine coordinate offsets formed by zero and ± one erosion radius on each axis. These use common support, so their unshifted score may differ slightly. The range measures registration sensitivity. It cannot measure weather or date uncertainty. The samples overlap across windows. Avoid giving each area equal statistical weight or treating these differences as thresholds for perceiving errors in moving content. A spatial and temporal metric such as [ColorVideoVDP](https://www.cl.cam.ac.uk/~rkm38/pdfs/mantiuk2024_ColorVideoVDP.pdf) would require matched sequences and viewing conditions.

| Area | Tiles | Early | 12 | AE | p90 | ΔL* | Δa* | Δb* | CH | OK | Shift |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 0 Wooded headland | 141 | 7.6 | 6.8 | 6.9 | 10.6 | -3.1 | 4.2 | -4.0 | 6.5 | 2.8 | 6.8–7.2 |
| 1 Shadowed crowns | 35 | 8.3 | 6.8 | 7.1 | 9.5 | -3.8 | 4.1 | -4.4 | 6.4 | 3.6 | 6.9–7.3 |
| 2 Forest edge | 92 | 6.9 | 6.6 | 6.6 | 11.6 | -0.8 | 3.1 | -5.0 | 6.4 | 2.7 | 6.2–7.4 |
| 3 Pasture and track | 155 | 11.5 | 11.5 | 11.3 | 14.8 | 2.4 | 4.1 | -17.3 | 10.5 | 6.0 | 11.2–11.8 |
| 4 Water and silt | 207 | 6.7 | 7.2 | 6.5 | 7.9 | 2.4 | 8.2 | -3.7 | 5.7 | 3.6 | 6.4–6.6 |
| 5 Far reflection | 40 | 7.3 | 7.8 | 7.7 | 11.5 | -6.9 | 3.3 | -7.6 | 5.8 | 6.2 | 7.7–8.7 |
| 6 Northern snow face | 118 | 9.3 | 21.1 | 19.6 | 28.7 | 21.8 | -3.3 | 3.1 | 6.7 | 18.9 | 18.7–22.0 |
| 7 Pyramid summit | 91 | 7.5 | 17.6 | 15.2 | 27.6 | 16.6 | -1.9 | 7.5 | 6.6 | 14.5 | 14.5–18.5 |
| 8 Far glacier | 113 | 5.7 | 6.3 | 6.1 | 12.8 | 3.5 | 3.1 | 4.2 | 4.8 | 4.7 | 5.6–6.5 |
| 9 Valley haze | 265 | 7.3 | 7.0 | 7.7 | 13.7 | -1.8 | 2.9 | 7.0 | 5.6 | 6.0 | 7.7–7.8 |
| 10 Bare cliff | 308 | 13.0 | 13.1 | 12.6 | 24.4 | 0.8 | -1.2 | -1.8 | 4.9 | 10.2 | 11.9–12.8 |
| 11 Cove | 89 | 19.6 | 23.5 | 19.6 | 24.6 | -23.6 | 0.4 | 0.5 | 2.2 | 20.3 | 18.1–21.2 |
| 12 Exposed bedrock | 252 | 17.1 | 14.7 | 11.0 | 17.2 | -8.4 | -2.3 | 3.8 | 4.8 | 8.5 | 10.6–12.5 |
| 13 Alpine water | 285 | 13.6 | 17.4 | 13.3 | 15.8 | -16.3 | 1.2 | 10.5 | 5.2 | 14.4 | 13.3–13.4 |
| 14 Sunlit shoulder | 207 | 17.1 | 20.0 | 20.6 | 30.7 | 10.5 | -2.6 | 20.7 | 16.3 | 13.6 | 18.4–22.5 |
| 15 Snow patches | 240 | 19.1 | 11.9 | 11.0 | 36.6 | -0.5 | -1.3 | -3.6 | 5.4 | 7.5 | 10.6–12.4 |
| 16 Banked ridge | 117 | 32.0 | 18.5 | 29.5 | 50.5 | -31.9 | 1.0 | -3.7 | 6.1 | 27.5 | 29.3–30.6 |
| 17 Snow channels | 130 | 12.5 | 15.8 | 16.6 | 49.0 | -10.5 | 1.0 | -6.3 | 5.1 | 16.7 | 15.7–17.4 |
| 18 Distant cirque | 7 | 21.0 | 19.0 | 17.3 | 37.2 | -19.8 | 1.3 | -1.4 | 4.7 | 17.0 | 15.1–18.1 |
| 19 Cloud shelf | 247 | 19.5 | 17.6 | 19.6 | 34.5 | 5.1 | 1.6 | 13.0 | 10.6 | 17.6 | 18.9–20.1 |
| 20 Mountain shadow | 70 | 18.6 | 22.7 | 18.5 | 41.1 | 7.2 | 1.6 | -11.5 | 9.7 | 16.4 | 18.3–19.0 |
| S0 Managed field A | 18 | 11.3 | 11.6 | 11.1 | 11.9 | 6.2 | 8.0 | -18.6 | 10.0 | 7.2 | 11.0–11.3 |
| S1 Managed field B | 4 | 13.1 | 13.0 | 13.4 | 13.7 | -2.7 | 8.7 | -25.3 | 13.2 | 6.4 | 13.1–13.8 |
| S2 Managed field C | 16 | 14.8 | 14.4 | 15.0 | 20.0 | -3.5 | 10.9 | -26.7 | 14.2 | 8.1 | 14.2–15.4 |
| S3 Northern sky | 400 | 4.9 | 5.5 | 4.5 | 5.2 | 4.6 | 2.7 | -4.2 | 2.9 | 4.3 | 4.4–4.6 |
| S4 Zenith gap | 48 | 16.0 | 2.5 | 14.7 | 16.5 | -15.0 | -0.5 | 2.3 | 0.8 | 13.0 | 14.0–15.4 |
| S5 Cove land | 122 | 18.7 | 14.9 | 10.7 | 14.2 | -10.5 | -0.2 | 3.4 | 3.6 | 9.7 | 10.1–11.8 |

### Recheck with opaque trees and the adaptive camera

The 13:18 UTC build added a second, substantial source of opaque geometry after the terrain pass. A terrain replay at an individual crown uses a different BRDF and has to be rejected for the lighting decomposition. Restricting the displayed comparison in the same way discards 58% of area 1, skewing its colour toward gaps. The default `audit.py` now includes all opaque geometry for display measurements and records each area's separate replay coverage for the light budget. Use `--replay-only` to reproduce the earlier selection.

On the complete display sample the median ΔE00 for Olden areas 0, 1 and 2 was 4.7, 4.5 and 5.6. Area 1 had ΔL* −0.7 and Δb* −1.4. Area 2 had ΔL* +4.4. The pasture remained at Δb* −17.7. These views suggest keeping the crown reflectances tied to [independent stand measurements](../botanics/README.md). Gaps in the tree cover require their own checks.

[response_control.py](response_control.py) reproduces the [optics](../optics/README.md) meter on the same captured HDR input, including its 2,048 stratified texels, quarter-stop histogram and fractional quantile limits. It checks the gain and adaptive compression against the native controller. On the 13:18 build the gains were 10.9229, 16.0662 and 7.2586. Only Vatn received compression, with strength 0.077035. The adaptive and uncompressed observations below used the same field of view, time, scene, light, exposure and display dither.

| Vatn | ΔE00 before | ΔE00 adaptive | ΔL* before | ΔL* adaptive |
|---|---:|---:|---:|---:|
| 10 cliff | 12.6 | 12.8 | +1.7 | +3.8 |
| 11 cove water | 19.7 | 17.2 | −23.6 | −20.0 |
| 12 bedrock | 11.0 | 9.6 | −8.6 | −5.6 |
| 13 alpine water | 13.3 | 10.6 | −16.4 | −12.7 |
| 14 shoulder | 20.6 | 20.5 | +10.4 | +11.5 |
| 15 snow patches | 11.1 | 11.1 | −1.2 | +1.4 |

On the 12:48 input the very same meter predicted strength 0.25770 and area 13 ΔE00 13.6 → 4.2. The landscape revision changed the histogram and the benefit of the camera adjustment. A separate [global photographic control](https://www-old.cs.utah.edu/docs/techreports/2002/pdf/UUCS-02-001.pdf), using only Reinhard et al.'s simple luminance compression at the same gain, reached 8.6 on 13 in the 13:12 build but raised area 5 from 7.7 to 12.4. The original paper's key estimation and local processing are outside this control. Also on that build, dividing by the estimated RGB of a sunlit horizontal neutral reflector, normalized to the same Y, changed ΔE00 in area 3 from 11.3 to 12.1 and area 16 from 29.5 to 29.3. Single global adjustments leave large residuals.

## Separating the sources of colour

The following controls use the 13:12 snapshot. The private probe records the original scene-linear value **H** stored before exposure and replays the terrain shader with identical geometry and inputs. On a segment free of intervening clouds and the far-sky blend,

```
H = path + transmission × (direct + diffuse)
```

The path term is the renderer's answer for a black endpoint. The direct term for land includes the unscattered sunlight BRDF. For water the two endpoint terms are reflection with glint and the water body. The latter can have a negative linear sRGB primary after spectral projection.

**Equivalent** below is a diagnostic answer to a narrow question. What scene RGB would produce the observed photo RGB *under the virtual camera* at the current exposure? [The optics inverse](../optics/invert.py) verifies the forward result, and we reject clipped RGB codes and negative or nonfinite solutions. This estimate cannot identify the original radiance. Exposure metadata, camera rendering, cabin reflections, atmospheric conditions, snow state and registration are uncertain. A real photograph may include local processing. All five columns use the same simple, invertible rays. The restriction retained 91.3% of area 4's eligible pixels. The values are means in renderer units × 1000, rounded independently.

| Area | H | Path | Direct or reflection at eye | Diffuse or body at eye | Equivalent |
|---|---:|---:|---:|---:|---:|
| 1 | 4.10/6.43/9.25 | 2.03/3.82/8.33 | 1.91/2.15/0.52 | 0.15/0.46/0.41 | 4.76/8.31/9.15 |
| 3 | 12.67/13.69/10.23 | 1.40/2.62/5.75 | 10.96/10.26/3.62 | 0.31/0.81/0.86 | 11.65/12.70/3.89 |
| 4 | 5.76/24.59/32.09 | 1.97/3.60/7.71 | 2.40/3.81/6.54 | 1.39/17.18/17.85 | 2.25/25.13/28.79 |
| 5 | 11.63/30.24/43.41 | 4.44/7.81/15.94 | 6.16/9.58/14.75 | 1.04/12.86/12.74 | 16.30/39.10/46.82 |
| S0 | 11.51/14.49/8.92 | 1.34/2.50/5.49 | 9.88/11.10/2.74 | 0.29/0.89/0.69 | 8.23/12.98/2.12 |
| S1 | 10.26/13.61/9.24 | 1.54/2.86/6.23 | 8.48/9.96/2.41 | 0.25/0.79/0.60 | 10.91/16.09/2.82 |
| S2 | 13.13/14.44/10.04 | 1.52/2.81/6.12 | 11.30/10.80/3.17 | 0.32/0.83/0.76 | 11.13/16.19/2.35 |
| 11 | 1.64/4.76/10.93 | 0.36/0.82/2.36 | 1.52/2.00/3.24 | -0.24/1.95/5.32 | 6.65/11.67/21.07 |
| 13 | 1.72/4.54/10.02 | 0.30/0.68/1.96 | 1.68/1.82/2.36 | -0.26/2.05/5.70 | 2.07/8.25/18.76 |

### Olden pastures, forest and lake

For a land endpoint with nonnegative RGB response, the path term sets a floor at this gain. In area 3, 86.4% of equivalent blue samples are below that floor. The figure is 100% in all three managed strips. Changing only a grass pigment cannot reproduce those RGB values with this air model and camera. Keep the [independently measured field reflectances](../plots/README.md) while checking path scattering, the daylight spectrum and the camera's response to dark coloured surfaces.

[diagnosis.py](diagnosis.py) compares independent black-receiver estimates from the [haze study](../haze/README.md). At each centre, replace only the path with the direct integral plus a Monte Carlo secondary term over directional terrain, using far-field albedo 0.075. Hold every other term fixed, including transmission. The numbers are mean sRGB codes for matched 9 × 9 apertures. The Monte Carlo term samples the central path, so variation across the aperture remains approximate.

| Centre in pixels | Existing | Replaced path | Photo |
|---|---:|---:|---:|
| Tree crowns (446,446) | 34/48/63 | 26/39/49 | 34/53/59 |
| Field (350,697) | 81/93/71 | 78/88/61 | 62/81/23 |
| Pasture (313,631) | 74/86/70 | 70/81/59 | 77/95/31 |

The independent estimate reduces the field's blue path from 5.51 to 3.75, still above its equivalent 1.97. Removing all additive scattered light in a separate limiting test lowers area 3 ΔE00 from 11.3 to 7.1, but raises the crowns from 7.1 to 15.5, the glacier from 6.1 to 29.7 and the valley from 7.7 to 30.4. A terrain-aware secondary source deserves testing alongside correctly lit crowns. The atmospheric term must retain its dependence on direction, terrain, altitude and illumination.

Near water in 4 has nearly the expected green. Its red from the path and reflection alone already exceeds the camera equivalent. The far reflection in 5 is short of red and green. Independently validate reflected sky and directional roughness before revisiting [water absorption](../lakewater/README.md). A uniform increase in water colour cannot reconcile these signs.

### Direct illumination and snow

[partition.py](partition.py) separates samples by engine material after depth and occlusion checks, before reading the photo for the comparison. Open means both snow and tree cover at most 10%. Snow and canopy each require more than 90% coverage. This table uses L* of **one mean** display-linear RGB per group. It probes the light budget, so it differs from the medians above. Direct share is the fraction of total scene-linear Y at the camera from the direct beam. The last column suppresses that beam at the receiver only, retaining the path, sky and exposure. It is an artificial diagnostic extreme.

| Area and group | Share of usable pixels | Direct share | Photo L* | Engine L* | No direct L* |
|---|---:|---:|---:|---:|---:|
| 1 canopy | 32.3% | 28.6% | 23.3 | 19.7 | 15.0 |
| 3 open | 69.7% | 77.4% | 37.4 | 41.1 | 11.7 |
| 6 snow | 5.6% | 84.9% | 87.8 | 94.3 | 51.0 |
| 6 open | 75.0% | 77.9% | 44.4 | 68.8 | 28.4 |
| 7 open | 54.3% | 71.1% | 39.0 | 60.8 | 28.8 |
| 10 open | 90.4% | 0.0% | 45.1 | 45.5 | 45.5 |
| 12 open | 74.9% | 0.0% | 43.5 | 35.7 | 35.7 |
| 14 open | 96.2% | 73.9% | 59.1 | 67.6 | 29.9 |
| 15 snow | 6.6% | 0.0% | 53.2 | 92.7 | 92.7 |
| 15 open | 89.8% | 0.0% | 50.8 | 40.9 | 40.9 |
| 16 open | 59.1% | 16.6% | 65.6 | 27.1 | 23.2 |
| 20 snow | 55.9% | 0.0% | 59.9 | 78.1 | 78.1 |
| 20 open | 32.8% | 0.0% | 68.2 | 25.5 | 25.5 |

Sunlit open rock in Olden 6 and 7 is too bright even after excluding snow. The beam supplies 78% and 71% of Y. Open Vatn 10, by contrast, is within half an L* unit when the beam is absent. First verify the [geology BRDF](../geology/README.md), especially its directional response under direct light, against independent measurements, and check plausible partial cloud shadow. In Vatn 15 and Tafjord 20, opposite signed errors within a patch indicate that snow placement matters greatly. In 20 the photographed pixels under predicted snow are actually darker on average than those under predicted open land. A scene-wide exposure increase will brighten both.

[bounce.py](bounce.py) bounds sensitivity to the legacy diffuse model. Let *F* be the renderer's cosine-weighted sky fraction, *A* its cloud-modified sky irradiance divided by π and *B* direct-normal irradiance divided by π. Recover the local effective diffuse response from the replayed endpoint after subtracting the beam. Hold this response fixed. Compare the original sky term to an isotropic black-surrounding case *FA*, a single bounce from like material on level ground at local cloud transmission and a deliberately generous one-bounce case *FA + (1−F)(A+B)*. The last assumes a white, unshadowed, beam-normal neighbour facing the receiver across all blocked directions. It is an upper comparison **within this model**. Real sky anisotropy, transient clouds, directional reflectance and multiple scattering exceed its scope. See [terrain-aware shortwave transport](https://gmd.copernicus.org/articles/16/1937/2023/gmd-16-1937-2023.html).

For land with less than 10% snow and less than 10% of endpoint Y from direct light, the table gives the log₂ ratio of mean equivalent to predicted Y at the camera. Positive values mean the virtual equivalent is brighter.

| Area | Pixels | Mean F | Existing gap in EV | Gap with generous bounce |
|---|---:|---:|---:|---:|
| 1 crowns | 1,526 | 0.58 | +0.49 | −0.67 |
| 12 bedrock | 64,718 | 0.79 | +0.44 | −0.59 |
| 16 banked ridge | 17,474 | 0.85 | +2.36 | +1.69 |
| 20 mountain shadow | 6,043 | 0.86 | +2.20 | +1.50 |

A measured local terrain source can matter in Vatn. In Tafjord, inspect [seasonal coverage](../bankview/README.md), camera placement, high cloud, haze and veiling reflections in the glider canopy. The photographed dark cockpit occupies a substantial part of the frame. The matched landscape render contains no cockpit at all. This changes what the camera meters.

### Measuring the effect of the cockpit

The 13:23 UTC control retained the same Tafjord eye, angular projection, terrain, illumination and weather. It added the production Wyvern at the [banked pose](../bankview/README.md), holding the shutter at 0.3963 ms during metering changes so the propeller has the same motion blur. The opaque aircraft covered 49.6% of the frame. The camera's native meter gain rose from 7.2586 to 10.7029. Dynamic compression rose from zero to 0.60395. Both displays agreed with independently computed responses within one code. The windscreen changes the entire view, so the simple terrain decomposition through the glass has no valid support and is omitted.

[cockpit.py](cockpit.py) retains tiles jointly visible around the source aircraft and the rendered airframe with a six-pixel margin. Each entry gives median ΔE00 / signed ΔL*. The first column uses the landscape alone. The next two apply the occupied camera's gain and then its compression numerically to the same landscape HDR values. **Through glass** is the actual cockpit render. **Panel meter** controls for the different silhouettes. It uses only actual rendered light readings, taking the occupied meter's counts for rays hidden by both aircraft and the landscape meter's counts elsewhere. The photographed panel outline covers 35.3%, with 34.8% common to both. This smaller masked meter gives gain 10.0525 and compression 0.60664. No photographed RGB enters either meter.

| Area | Tiles | Landscape | Gain only | Gain and compression | Through glass | Panel meter |
|---|---:|---:|---:|---:|---:|---:|
| 16 ridge | 29 | 30.1 / −34.4 | 23.9 / −25.9 | 11.1 / −0.1 | 11.7 / −1.8 | 11.2 / −0.8 |
| 17 snow channels | 56 | 18.5 / −10.4 | 15.8 / −1.2 | 13.0 / +7.2 | 12.5 / +4.7 | 13.1 / +6.4 |
| 18 cirque | 3 | 16.6 / −16.8 | 19.5 / −5.3 | 10.2 / +7.3 | 11.5 / +3.5 | 10.4 / +6.4 |
| 19 clouds | 202 | 19.6 / +5.0 | 18.9 / +10.0 | 14.8 / +12.2 | 14.7 / +11.3 | 14.9 / +11.7 |
| 20 shadow | 56 | 18.7 / +13.6 | 22.0 / +22.9 | 21.1 / +25.7 | 19.4 / +22.4 | 20.6 / +24.9 |

This accounts for much of the ridge's lightness deficit on the common subset, without adding energy to the terrain. The remaining strong positive error in 20 is consistent with the separate snow survey. The glider has different glass, panel reflectance and silhouette from the Wyvern. The panel control tests sensitivity to occupied area only. Three tiles give little information on the distant cirque.

## Sun and weather controls

[sun.py](sun.py) uses the [NOAA solar geometry](https://www.gml.noaa.gov/grad/solcalc/solareqns.PDF), a [23.44° obliquity bound](https://nssdc.gsfc.nasa.gov/planetary/factsheet/earthfact.html) and spherical [grid convergence](https://arxiv.org/pdf/1002.1417#page=3) from equation 24 for the survey's UTM 32N axes. For true azimuth *a*, elevation *e* and latitude *φ*, sin δ = sin φ sin e + cos φ cos e cos a. Clamp solar declination δ while retaining hour angle to get the closest feasible unit direction. The original lighting choices were illustrative. The photographs give no reliable capture time here.

Add the horizontal [camera coordinates](../../engine/views.hpp) to each [survey origin](../geology/melt.py), including the [separate Tafjord origin](../bankview/align.py). The resulting [EPSG 25832](https://epsg.io/25832) easting and northing pairs in metres are (384209.4529, 6850600.4988), (390024.22, 6873827.33) and (424966.326536, 6887654.157971). The geographic positions in the script were computed with [pyproj](https://pyproj4.github.io/pyproj/stable/api/proj.html) 3.8.0 using `Proj("EPSG:25832")(x, y, inverse=True)`. The spherical approximation agrees with `get_factors` to 0.000001° here. These positions describe the source surveys before fictional adjustments.

| Reference | Grid azimuth / elevation | Implied δ | Highest at this azimuth | Closest feasible |
|---|---:|---:|---:|---:|
| Olden | 193° / 51° | 23.12° | 51.33° | unchanged |
| Vatn | 245° / 49° | 31.81° | 39.50° | 239.50° / 41.58° |
| Tafjord | 220° / 47° | 23.43° | 47.01° | unchanged |

The Tafjord direction is near the summer limit. The Vatn excess is large enough to warrant physically feasible daylight directions in a future time-of-day system. The closest feasible direction follows solely from geography. In the 13:12 build it changed sampled ΔE00 for 11 from 19.7 to 17.8, for 13 from 13.4 to 11.7 and for 14 from 20.3 to 20.7.

[cases.py](cases.py) reads native-resolution renders with diagnostic output sampled every fourth pixel. One sample corresponds to a linear average of the matching 4 × 4 region in the photo. The resulting 16 × 16 tile scores can differ from full sampling, particularly in small area 18. The study also tests **ordering** of nearby like-cover land pairs along rows and columns 16 or 32 pixels apart. It compares the sign of scene Y differences to that of photographed Y differences exceeding 0.30 stops. It excludes snow cover ≥8%, large depth, altitude or canopy changes and distances over 20 km. This helps separate illumination from monotone camera response. Pairs overlap. Terrain brightness depends on material too, so interpret ordering with caution. See [geometry-aware shadow evaluation](https://openaccess.thecvf.com/content/CVPR2025W/EarthVision/papers/Masquil_S-EO_A_Large-Scale_Dataset_for_Geometry-Aware_Shadow_Detection_in_Remote_CVPRW_2025_paper.pdf).

* **Olden.** Test the reference, highest sun at its azimuth and two summer tracks at half-hour intervals. Across 40 cases the best agreement outside the northern summit was 68.93%, up from 65.43%. Inside the held region it changed from 76.23% to 76.96%. At this direction the sampled error of area 6 worsened from 20.3 to 21.2. Even its lowest error over the entire sweep was 14.0. Solar angle alone offers weak evidence for a correction.
* **Vatn.** Keeping the original sun as a control, clearing clouds lowers sampled ΔE00 in 11 from 19.7 to 10.2 and in 13 from 13.4 to 3.1. Cliff 10 goes from 12.3 to 25.4 and area 15 from 11.2 to 25.5. Both signs also occur at the nearest feasible direction. In the original cloudy scene cloud transmission of direct light is close to zero in 10, 11, 12, 13 and 15, with 14 near 0.76. Validate the [diffuse and reflected contributions under cloud](../clouds/README.md) independently of direct-beam visibility.
* **Tafjord.** At the reference weather and clear sky plus sixteen evenly spaced advection phases spanning ±4,800 s, sampled 16 ΔE00 ranges from 21.7 to 35.2 and its ΔL* stays below −23. Clearing clouds shifts 19 ΔE00 from 19.8 to 38.4. The large difference between exposed terrain and snow is robust to these weather changes.

## Reproduction and safeguards

No new game targets, shader bindings, per-frame memory or scene-dependent lookups are required. The laboratory executable builds a second shader from the current source, replacing only unambiguous expressions. It binds the same inputs as the land pass, samples the final half-float scene and writes one private storage buffer. The original frame also drives the unmodified exposure meter. Passing negative controller time selects its steady endpoint. Re-rendering immediately at the measured gain and optional compression removes changes in pose, weather, jitter and adaptation lag.

The full record has eight float32 RGBA vectors. The first is actual HDR plus axial depth. Next come endpoint RGB with range, path RGB with cloud overlay, transmission with class, direct or reflected RGB with direct cloud transmission, diffuse irradiance divided by π with sky factor, normal with maximum absolute replay residual and a context vector. Land context holds snow, stands, terrain sun visibility and height. Water context holds Fresnel, glint, visibility and level. The largest readback is 123 MiB at 1280 × 786. The optional series writes a 4-pixel lattice while rendering the original full-resolution field.

In the 13:12 build replay was within 1.05 half-float ULP at the largest RGB channel for 99.675%, 99.980% and 99.997% of pixels in Olden, Vatn and Tafjord. Opaque additions may replace the stored depth after the terrain pass. In the 13:18 build with forest geometry the first figure dropped to 66.282%. Light decomposition rejects those replacements. The adaptive display check every fourth pixel, using the original captured HDR for **all** surfaces, gave p99 within 0.900 code and maximum 0.998 code on all three poses. It includes a sub-code display dither. The three Vulkan validation runs reported no errors. A local single-worker run of the three-view numerical audit on the 13:12 captures took 2.03 seconds and 294 MiB peak resident memory on a Ryzen 7 7840HS. This timing excludes rendering and applies only to the analysis.

The scripts need Python with NumPy, SciPy and Pillow, the native build dependencies, the three local JPEG attachments and the terrain assets. Run from the repository root. Store outputs in an ignored directory. On a shared workstation use the project's core reservation wrapper for each build and run, serializing Vulkan. The example uses ordinary shell commands for standalone use.

```bash
d=.cache/color-run
mkdir -p "$d"
make -s -j2 -f Makefile -f research/color/lab.mk BUILD=build-color build-color/color-probe
for view in olden vatn tafjord
do
    tools/validate build-color/color-probe "$view" "$d/$view" >"$d/$view.log"
done
set -- "$d/olden" "$d/vatn" "$d/tafjord"
python3 -B research/color/audit.py "$@" --csv "$d/display.csv"
python3 -B research/color/audit.py "$@" --replay-only --csv "$d/terrain.csv"
python3 -B research/color/diagnosis.py "$@" --csv "$d/controls.csv"
python3 -B research/color/response_control.py "$@" --csv "$d/camera.csv"
python3 -B research/color/partition.py "$@" --csv "$d/material.csv"
python3 -B research/color/bounce.py "$@" --csv "$d/bounce.csv"
tools/validate build-color/color-probe tafjord "$d/tafjord-pilot" --cockpit 310.25 0 32.27 >"$d/tafjord-pilot.log"
python3 -B research/color/response_control.py "$d/tafjord-pilot"
python3 -B research/color/cockpit.py "$d/tafjord" "$d/tafjord-pilot"
python3 -B research/color/sun.py
for pair in olden-sun vatn-nearest vatn-cloud tafjord-cloud
do
    view=${pair%%-*}
    python3 -B research/color/sun.py "$view" --cases "${pair##*-}" >"$d/$pair.txt"
    build-color/color-probe "$view" "$d/$pair" --series "$d/$pair.txt" >"$d/$pair.log"
    python3 -B research/color/cases.py "$d/$pair"
done
```

The optional `diagnosis.py --haze DIR` reads `DIR/local-v2.log` and `DIR/mc-v2.log`. Produce these with the [independent haze instructions](../haze/README.md), redirecting the Olden `haze-local 128 8 5 24` and `skylocal` four-replicate 0.075-background runs respectively. The legacy bounce experiment assumes the 13:12 diffuse expression in `landscape.glsl`. Check the expression before interpreting it on later builds. All sensitivity grids retain the original light choices in `sun.py`. Adaptive comparisons are in `response_control.py` and the audit CSV's `endpoint_de` and `endpoint_dL` columns. The printed AE control and angular sweep hold compression at zero.

For a separate colour arithmetic test, download the numerical vectors from [Sharma, Wu and Dalal](https://hajim.rochester.edu/ece/sites/gsharma/ciede2000/). The 34 published comparisons include near neutrals and hue wrap. Maximum error was 0.00004950 against four-decimal reference values. The test also checks symmetry, exact equality, all 256 transfer codes, the black and white endpoints and the three source ICC profile labels.

```bash
curl -fsSL https://hajim.rochester.edu/ece/sites/gsharma/ciede2000/dataNprograms/ciede2000testdata.txt -o "$d/validation.txt"
python3 -B research/color/metrics.py "$d/validation.txt"
```

## Isolating material and occlusion at a gameplay pose

The first argument selects a map and the starting weather. `olden` uses Olden,
`vatn` uses Geiranger and `tafjord` uses Tafjord. The camera arguments after
`--look` have the order used by `build/look`, without the final map path.
These are eye east, north, height in metres, heading, pitch, roll, sun azimuth,
sun elevation, vertical field of view (angles in degrees), width, density,
exposure and height in pixels. Set the weather and any time offset separately.

```sh
make -f Makefile -f research/color/lab.mk build/color-probe
build/color-probe vatn /tmp/rim --material --stride 2 --look \
    290.91720 -18738.34364 25.61336 83.702405 1.540550 -0.776558 \
    193.1 51.4 35.301003 2194 168 9.35 758
```

The example writes `/tmp/rim.f32`, 379 rows by 1,097 columns by 32 binary32
values. At stride S the probe reads pixel S·i + floor(S/2) along each axis
and discards an incomplete final step. Bound the total to 128 MiB per sample
grid. The stride affects diagnostics only. The camera still resolves all
2,194 by 758 pixels. The auxiliary dispatch uses the actual terrain shader.

Restrict analysis to terrain (index 15 near 1, excluding mixed shoreline).
The two optional modes replace the usual lighting decomposition in the
following zero-based channels.

| Indices | `--material` | `--visibility` |
|---|---|---|
| 16–18 | Linear ground RGB albedo | Ledge light, tangent visibility, host confidence |
| 19 | Direct specular term | Fracture weight |
| 20–22 | Host normal | Same |
| 23 | Tundra fraction | Same |
| 24–26 | Shading normal | Same |
| 27 | Maximum RGB difference on replay | Same |
| 28–31 | Snow, stand weight, lit ground, elevation in m | Same |

Range in metres is available at 7. A stand drawn in front of rock can be
nearer than the CPU's first rock intersection. Reject mismatches before
comparing shadows. See [the receiver experiment](../outcrop/lighting.md).

The `--support` mode compares the two slope estimates available in
surveyed Norwegian terrain. Keep ground pixels (15) and mask displaced
faces using 19. The diagnostic evaluates the fine estimate without
footprint attenuation at the hit's plan coordinates. It does not undo
the slip deformation. Ground channels are as follows.

| Indices | Meaning |
|---|---|
| 0–3 | Land survey sample |
| 16–18 | Broad terrain normal |
| 19 | Fracture weight |
| 20–22 | Host normal selected for shading |
| 23 | Tundra fraction |
| 24–26 | Fine normal with survey confidence applied |
| 27 | Interpolated survey confidence |
| 28–29 | Snow and stand weight |
| 30–31 | Width in metres at normal incidence and elevation in metres |
