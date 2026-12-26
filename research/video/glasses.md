# Field of view from the published glasses video

Use a **centred rectilinear camera at 62.7° horizontal, 37.85° vertical** for the [16∶9 flight reference](https://www.youtube.com/watch?v=SvJ_o_QdmI0). At 1280 × 720 this means square pixels, principal point (640, 360) and focal length **1,050 px**. At 1920 × 1080 it means 1,575 px. The diagonal is 69.93°. These angles describe one rounded setting. The evidence supports about **63° horizontal**, with several degrees of uncertainty.

The video carries a “Filmed with Meta Glasses” label. These measurements describe the delivered crop, including any digital correction, stabilisation, edits and recoding. They give no reliable focal length in millimetres, original sensor coverage, native crop or device generation. No manufacturer's field of view, aircraft dimensions, terrain model or known runway dimensions entered the calculation. All code here runs offline. A renderer with an ordinary perspective matrix needs only the focal setting. The evidence gives little reason to add another distortion pass.

## Three checks on the delivered projection

### Fields during head pans

Uncorrected optical flow contains substantial aircraft translation. Treating every feature as infinitely distant yields focal estimates from 1,022 to 1,193 px. Allowing depth-dependent parallax narrows this spread to 1,041–1,053 px and reduces the pooled median image error by 58%.

| Time, s | Frame pairs | Matched observations | Rotation only, px | Ground plane, px | Median / p90 reprojection, px |
| --- | ---: | ---: | ---: | ---: | ---: |
| 39.60–48.40 | 26 | 1,122 | 1,021.91 | 1,043.18 | 0.724 / 1.763 |
| 65.80–71.47 | 31 | 2,214 | 1,135.43 | 1,053.47 | 0.579 / 1.599 |
| 75.20–85.40 | 36 | 2,349 | 1,193.30 | 1,040.95 | 0.704 / 1.859 |
| Combined | 93 | 5,685 | 1,084.99 | **1,045.56** | **0.653 / 1.747** |

Time windows include candidate frames. Matches overlap in time. Reprojection errors in the last column are for the plane model. Rotation alone had 1.544 / 4.319 px pooled error. Adding a free per-pair magnification to the plane model gave f = 1,048.85 px and 0.641 / 1.673 px. Magnification ratios between views had 10th and 90th percentiles 0.9963 and 1.0131. These can absorb model errors as well as real stabilisation or zoom.

[glasses_data.py](glasses_data.py) detects SIFT points on the recorded luma planes. A manual time-varying mask selects distant terrain and excludes the static overlays. The extractor screens descriptor matches at a 0.78 nearest-neighbour ratio and uses [USAC MAGSAC](https://arxiv.org/abs/1912.05909) with a 5 px homography gate. Each surviving pair has at least 24 correspondences, 440 px of horizontal coverage in both views, at least 90 px median-vector displacement and at least 190 px/s median-vector speed. This gate can preferentially retain points that follow a simple planar transform. It is one reason to check other types of evidence.

[glasses_motion.py](glasses_motion.py) back-projects relative coordinates p into three-component rays a with last component one. It predicts each second view by

    b ∝ R a + t (n · a)

R and t are separate per pair. The vector n comes from the approximate ground vanishing line in the first view, marked independently from the skyline. Its scale is absorbed into translation. Features near that line receive very little translation. The calculation fits one common focal length and optionally one common radial coefficient. This geometric constraint matters. A free homography from a single pair on an unknown plane does not determine focal length. See [Ding et al., CVPR 2025](https://arxiv.org/abs/2501.07499) for identification with multiple views and shared plane normals. Our approach uses marked normals and multiple pairs, so the accuracy of the skyline matters.

The fit starts at the least-squares rotation, iterates robust weighted updates for rotation, translation and optional zoom, and profiles the shared parameters over those fits. It scores reprojection in recorded pixels with pseudo-Huber loss at 1 px, then averages per pair. Moving the marked ground line vertically by ±40 px gives 1,046.76–1,050.70 px. Restricting motion to over 600 px/s gives 1,032.44 px on 14 pairs. Dropping each entire shot in turn gives 1,042.28–1,047.35 px. A separate 1920 × 1080 encode over 45.6–48.4 s gives 1,031.10 px after dividing feature coordinates by 1.5 (19 pairs, 791 observations). This checks the effects of recoding and feature selection on the same recorded motion.

### A summit and saddle

A separate test in [glasses_lines.py](glasses_lines.py) tracks two small features on the skyline through 119 frames in four bursts at 161.60–163.00, 164.00–164.80, 170.40–172.00 and 172.70–173.20 seconds. At 170.40 s their x coordinates are approximately 798 and 1,158 px. By 171.20 s they have travelled to roughly 88 and 455 px. Their observed separation changes even at constant angle because of the projection.

Manual guides identify the same summit. A local sky-to-ground transition and a difference of Gaussian smoothings locate the peak and the saddle to its right. The angle between their back-projected rays should change little as the head turns. The robust fit allows an unknown log angle per burst and optionally a linear drift in time for translation. Residuals are 300 times log-angle error to measure fractional change on a scale similar to the observed separation.

* Static separation gives 1,039.8 px. Allowing drift gives **1,060.8 px**, median absolute relative angular error about 0.52%. Four starts from 400 to 3,200 px converge to the same value.
* The early and late sets separately give 1,098.7 and 1,028.2 px. The skyline features span only a few pixels of relief. Selection, occlusion and changing viewpoint matter more here than solver precision.
* Freeing both principal coordinates gives 1,044.3 px with centre (633.7, 253.1). The airborne plane fit with free centre and distortion instead prefers (631.0, 323.6). There is little vertical variation in the data. A fixed vertical offset is poorly supported.

### Runway threshold

At 133.8–134.8 s the view crosses a painted transverse bar. In each group of four adjacent columns, the extractor finds opposite luma transitions, rejects weak candidates and estimates both edges from their local gradients. The fit models each edge and their midpoint independently as straight lines after radial correction. It minimizes vertical error in the original recorded pixels with Cauchy scale 0.5 px. The table shows medians across frames. Signed bow is chord height minus fitted midpoint, with y positive down.

| Visible span | Frames | Top / bottom d | Midpoint d | Signed bow, px | Median midpoint error, flat / fitted, px |
| --- | ---: | ---: | ---: | ---: | ---: |
| Under 600 px | 13 | +0.0443 / +0.0262 | +0.0369 | +0.708 | 0.240 / 0.196 |
| At least 700 px | 14 | −0.0201 / −0.0128 | −0.0153 | −0.889 | 0.417 / 0.369 |
| All | 31 | −0.0075 / +0.0005 | −0.0037 | −0.108 | 0.296 / 0.297 |

The long spans support mild barrel curvature. The short spans and the airborne fit point the other way. The sign changes within one second. The small bow could also include runway crown, imperfect paint edges, windscreen refraction, moving blades, stabilisation and compression. A painted bar near the centre has limited radial leverage. Here it is a check on the magnitude and stability of curvature. It cannot determine focal length on its own. [Wildenauer and Micusik](https://bmva-archive.org.uk/bmvc/2013/Papers/paper0106/paper0106.pdf) explain the value of independent vanishing directions and scoring measurements in the distorted image.

I also tested whether the long stripe edges and the two transverse lines at the bar and far ends of the stripes determine the focal length together. At frames 4022–4038 a robust line fit estimates a forward vanishing point near (560, 365). The two transverse lines intersect thousands of pixels outside the frame. For exactly orthogonal directions and a centred rectilinear camera, f² is the negative dot product of these two image points relative to the centre. Keeping the same forward lines and stripe ends, I varied only the portion of the bar used in the fit.

| Bar support | Median inferred f, px | p10–p90, px |
| --- | ---: | ---: |
| Full detected bar | 730 | 635–879 |
| Same x interval as visible stripe ends | 1,253 | 884–1,787 |
| Same x interval plus 50 px on both sides | 1,091 | 833–1,431 |
| Same x interval plus 100 px on both sides | 945 | 796–1,162 |

Just changing the support moves the estimate by over 500 px. At frame 4035 the full-width bar and far stripe boundaries differ in slope by only 0.0144. A 2 px deviation across a 300 px baseline changes the inferred slope by 0.0067. I dropped this unstable estimator from the focal recommendation.

## How well can distortion be distinguished from focal length?

The model maps displayed pixels p relative to the principal point to rays by

    a = (p.x / D, p.y / D, 1)
    D = f (1 + d |p|² / 640²)

A negative d corresponds to observed barrel distortion, positive to pincushion. This division parameter uses a 640 px reference radius. Do not copy it directly into a forward polynomial shader. The solver reprojects to the recorded image with the finite quadratic root. [Wadenbäck et al., 3DV 2026](https://arxiv.org/abs/2508.21190) examine joint radial and homography fits. [Tordoff and Murray](https://www.robots.ox.ac.uk/ActiveVision/Papers/tordoff_murray_cviu2004/tordoff_murray_cviu2004.pdf) discuss focal bias from residual distortion under rotation.

For horizontal coordinate u near the centre, the ray angle is approximately

    u/f − (1/(3f³) + d/(f·640²)) u³

With unknown pan angles, much of the information is in relative angular compression. Values of 1/f² + 3d/640² near a common constant give similar relative compression. This numerical ambiguity is visible in the measured profile.

| Fixed or fitted d | Best f, px | HFOV | VFOV | Median px | Mean robust cost |
| ---: | ---: | ---: | ---: | ---: | ---: |
| −0.015 | 985.54 | 66.79° | 40.31° | 0.660 | 0.427751 |
| 0 | 1,045.56 | 62.94° | 38.00° | 0.653 | 0.422197 |
| +0.00960 fitted | 1,090.53 | 60.34° | 36.43° | 0.650 | 0.421169 |
| +0.015 | 1,118.62 | 58.82° | 35.52° | 0.651 | 0.421498 |
| +0.030 | 1,210.35 | 54.35° | 32.83° | 0.661 | 0.425841 |

For each withheld airborne shot, estimate intrinsics on the other two. Fit poses on two thirds of the held-out correspondences in x order and assess the remaining third. Median errors for a rectilinear model are 0.866, 0.619, 0.741 px. Free radial gives 0.858, 0.619, 0.745 px. The largest gain is **under 0.008 px**. The initial homography gate used all points, so this is a conditional cross-check. The skyline-only free fit runs into a search boundary, reaching f = 5,000 px with d = +0.1092 and negligible improvement. Splitting the skyline by time even changes which boundary it reaches.

Consequently the **58.8–66.8°** range from d = ±0.015 is a sensitivity scenario. It does not bound the true angle or represent a statistical confidence interval. There are only three airborne shots, a short ridge sequence and one bar. Matched points and adjacent frames are correlated. An original full-resolution stream with measured angular motion or straight calibration targets extending to the edges would help separate distortion, crop and focal length.

## Reproduction

The local references are silent 30 Hz H.264 video streams under `.cache/footage/youtube/`. No media or extracted imagery is included here. The first 1080p segment is truncated near its end. The repeat stops before that region. The measured source SHA-256 values were

    7399b0e41545ec7ed2c73a1b715e29364f2bfc638faceb40b82565b1537f43a1  glasses-720.mp4
    73cdccead6f9f2290e3024abd33331d911f6badc744132c47b92063e5b2ea4ee  glasses-first.mp4

From the project root, using FFmpeg/ffprobe 6.1.1, Python 3.12.3, NumPy 2.5.3, SciPy 1.18.1 and opencv-python-headless 5.1.0.95 for the SIFT and segment extraction, run each step with one BLAS thread. The two verify commands require only NumPy and SciPy. Data stages write numerical arrays into `.cache/video/measurements/`.

```bash
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1
python3 -B research/video/glasses_motion.py verify
python3 -B research/video/glasses_lines.py verify
for stage in ridge bar 1188 1974 2256 1368
do
    python3 -B research/video/glasses_data.py "$stage" || exit 1
done
python3 -B research/video/glasses_motion.py report
python3 -B research/video/glasses_motion.py sensitivity
python3 -B research/video/glasses_lines.py ridge
python3 -B research/video/glasses_lines.py bar
python3 -B research/video/glasses_lines.py vanishing
```

Synthetic planes at f = 926 with d = −0.025, 0 and +0.030 recover f within 0.004 px and d within 0.000001. Synthetic straight lines and a two-point pan also pass. On the shared Ryzen 7 7840HS, a run of the airborne report and sensitivity stages took 7.78 s and 6.06 s after extraction, peaking below 92,000 KiB RSS each. Ridge, bar and vanishing point checks took 1.30 s, 0.72 s and 1.13 s. These are single offline runs under load. **No frame-time or GPU work** is required for these calibration scripts.
