# Wyvern in sun, shade and motion

## What the camera sees

Compare the pipe, roundel and panel bays in the [272 deck photograph](https://aviadejavu.ru/Images6/AN/AN97-1/37-2.jpg), [WN334](https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg) and [VZ757](https://aviadejavu.ru/Images6/MY/MY96-11/10-1.jpg). The mouth is dark even on a bright side. Residue narrows below the markings. On the [painted Sea Fury, page 9](https://www.fleetairarmfriends.org.uk/wp-content/uploads/2021/01/Jabberwock-100-Extract.pdf#page=9) the reflection on the cowling widens across bays and picks out individual fasteners. The scans establish shapes and relative contrast. They cannot establish absolute reflectance.

Compare the [pilot's notes, forward view](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed1/ap4272c-pn-ed1-p6.pdf#page=2) with the forward framing in [A-10 low-level video](https://www.dvidshub.net/video/593020/10-low-level-flying) at 1, 4, 14 and 26 seconds, crop (520,240)–(1110,630). In [F-15E footage](https://www.dvidshub.net/video/835450/f-15e-low-level-aerials) at 14, 17, 20 and 36 seconds, crop (0,520)–(520,1000), the narrow wing glint varies as the horizon moves. Reflected cockpit objects stay close to the glass frame. These modern aircraft give motion cues only.

## Material changes

* The new broad exhaust coat duplicated the projected mass already in [airWear](../grime/README.md). Keep the latter. The rolled edge and carbon-coated bore use the outlet's cut ellipse. The centre cap approximates a deeper duct.
* The enamel already has a filtered gradient map. Reduce the second diagonal perturbation. Preserve the chalk, oil, abrasion, paint lots and fasteners. Filter the Gaussian joint's mean **and** second slope moment, adding only unresolved variance to GGX width. This specializes [projected-space filtering](https://www.jcgt.org/published/0010/02/02/) to procedural grooves. The [position-normal manifold](https://cseweb.ucsd.edu/~ravir/liwenglint_sig.pdf) targets arbitrary normal maps and would require additional storage.
* Integrate the [correlated Smith lobe](https://google.github.io/filament/Filament.html) under uniform illumination. Fit the unit-mirror energy and fifth-power Fresnel contribution separately as rational functions of roughness and normal-view cosine. On a separate 24 × 41 grid, RMS reflectance error against quadrature went from .05407 to .00331 for F₀=.042 and .14739 to .00715 for F₀=.55. This checks single scattering only. Two broad taps in the existing live probe supply lower-hemisphere fill. The [2026 spatial-angular approach](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70542) precomputes illumination. Here the aircraft moves between snow, rock and water.
* Reflection rays use the hood, rake, rail and moving head. Reflected coaming and display use simple geometry, including the actual emitting rectangle with mean colour by band. The display's bonded cover has 0.36–0.48% clean specular reflectance at normal incidence, informed by [Sampica, p. 3](https://pstc.org/wp-content/uploads/2021/05/2010SampicaJames.pdf#page=3). The [iFly X7](https://iflygps.com/Store/Product/all-products/ifly-efb-x7-aviation-tablet) informs the 2600 cd/m² limit. The 11% diffuse daylight return is an estimate. Aircraft shadows now cross the display. The plate fans' baked probes lie under the inset, giving zero visibility even on the exposed rubber. Extend the four adjacent LCD moments onto that rim. Refresh them with the study below after mesh or bake changes.
* [NASA §2.3.1](https://ntrs.nasa.gov/api/citations/19890002348/downloads/19890002348.pdf#page=10) shows transient condensation in humid air. Estimate suction cooling from wing loading and use cloud coverage and [cloud-base separation](https://www.weather.gov/media/zhu/ZHU_Training_Page/Met_Tutorials/Weather_Theory.pdf#page=14) as humidity proxies. Moisture variations move with the cloud phase. This first scattering layer ended at the wing. The [wing condensation study](../wingmist/README.md) replaces it with air volumes and a short wake. Exploration boost retains its fictional heat and shock cues.

## Checks

All film and still comparisons used the game, default pilot, single region and 1920 × 1080. Unaided and F4 share these materials and use their ordinary camera paths.

| Native still crop, coordinates from top left | 56196c0 | 118a3ce | Candidate |
|---|---:|---:|---:|
| Port below roundel, route 8 at 2 s | 215.0 | 109.8 | 219.0 |
| Same location, route 12 at 4 s | 102.6 | 46.8 | 112.2 |
| Sunlit outlet centre | 69.0 | 69.3 | 14.3 |
| Sunlit red disc, R−G | 43.4 | 44.1 | 55.1 |

The first three rows use mean 8-bit Rec.709 luma, measured before any crop resizing. Half-open boxes are (1301,699)–(1322,715), (1153,688)–(1191,707) and (1289,588)–(1314,616) for residue, outlet and red. Unmarked paint at (1107,551)–(1181,607) retains 0.66 luma RMS after subtracting a σ=1.25 px Gaussian average, down from 0.79. In three held-chart views the 95th/5th percentile ratio of linearized output luminance in (795,222)–(890,279) is 11.7, 17.2 and 15.0. Shade is dimmer than before.

Each film has 18 lossless frames at 30 Hz. The table shows 118a3ce → candidate. ΔY′ is mean absolute adjacent-frame change in fixed crops. It includes genuine light and camera motion. The broad flashing stripes in the pull have gone. The port highlight still moves. The F4 chart remains small until the pilot looks down.

| Film and sampled rectangle | ΔY′ | Mean hull + canopy ms | Median GPU ms incl. capture |
|---|---:|---:|---:|
| Port, red disc above | .56 → .62 | 5.02 → 5.41 | 26.37 → 26.54 |
| Route 1 F4, (699,652)–(821,811) | 6.27 → 4.98 | 3.69 → 3.87 | 27.18 → 26.77 |
| Fin, (440,843)–(665,986) | 11.41 → 1.35 | 3.18 → 3.28 | 21.23 → 21.64 |

These short Radeon 780M RADV captures include other passes and shared-machine variation. The local materials cost extra GPU time. Vulkan synchronization validation passed on the static captures, including the boost transition at 4.34 s and full deployment at 5.8 s. The grime and fastener probes and Vulkan 1.2 SPIR-V validation passed.

```sh
python3 research/wyvernlight/check.py   # NumPy
make -f Makefile -f research/wyvernlight/lab.mk build/fly build/wyvern-study
out=.cache/wyvern-study
build/wyvern-study "$out"
export FLY_PILOT=default
wyvern_study_flight() { build/fly --single --size 1920x1080 "$@"; }
wyvern_study_flight --route 8 --mount port --start 2 --capture "$out/bank.png"
wyvern_study_flight --route 12 --mount port --start 4 --capture "$out/ice.png"
wyvern_study_flight --route 1 --replay "$out/close.eft" --start 4 --capture "$out/close.png"
for r in 3 7; do
    wyvern_study_flight --route "$r" --replay "$out/chart$r.eft" --start 4 --capture "$out/chart$r.png"
done
wyvern_study_flight --route 8 --mount port --start 2 --seconds .6 --fps 30 --film "$out/bank.mkv"
wyvern_study_flight --route 1 --mount cockpit --glasses --start 4 --seconds .6 --fps 30 --film "$out/lens.mkv"
wyvern_study_flight --route 8 --replay "$out/pull.eft" --start 1 --seconds .6 --fps 30 --film "$out/pull.mkv"
```
