# Pilot glances

These measurements distinguish looking around from the smaller residual
motion in [steady flight](GLASSES.md). They describe projected image motion.
The head, aircraft, optical stabilization and edit all contribute.

## Grumman and glasses

In the [Grumman flight](https://youtu.be/SvJ_o_QdmI0?t=51), the pilot
looks between the side window and the cowl, then down into the panel.
For every pair of frames, fit one rotation to the matched unit bearings.
Use five reweighted proper orthogonal Procrustes fits with a Cauchy
weight on the chord error, scale max(2 px, median error) at the
[measured focal length](../video/glasses.md) of 1,050 px.
The yaw and pitch columns sum the two local angular increments. Arc
sums their Euclidean lengths. Speed is the norm after smoothing the two
components (Gaussian σ = 0.75 frame). The interval is the time between
crossing 10% and 90% of the arc, linearly interpolated. The last column
is the median per-frame median chord error in focal-plane pixels.

| Window (s) | Yaw | Pitch | Roll | Arc | Peak °/s | 10–90% (s) | Error |
|---|---:|---:|---:|---:|---:|---:|---:|
| 41.43–42.66 | −41 | 1 | −1 | 41 | 70 | .646 | .61 |
| 51.62–52.61 | 41 | 1 | −10 | 41 | 96 | .450 | .74 |
| 53.60–54.50 | −72 | 10 | 13 | 74 | 153 | .495 | 1.36 |
| 59.22–60.40 | 85 | −41 | −10 | 96 | 153 | .601 | 2.02 |
| 68.73–69.57 | 48 | 0 | 14 | 48 | 116 | .426 | 1.14 |
| 70.77–71.72 | 44 | −22 | 6 | 50 | 81 | .569 | 1.64 |
| 72.60–73.81 | 36 | −19 | −5 | 44 | 86 | .596 | .59 |

Angles are in degrees. The roll column gives rotation of the image
(clockwise positive). The same horizontal direction can accompany either
sign of roll. Changes in aircraft bank and parallax preclude deriving
a fixed head roll from this column. The cut at 74 s is excluded.

## Warbirds

The [Tri-State Warbird Museum Mustang](https://youtu.be/RQCBihrk0EY?t=695)
offers quick wing checks in a bank. Its lens projection is unknown.
Instead of inferring angles, take the median horizontal motion over
tracks within 148 px of the centre at 480 × 360. Use native 30 Hz
luma and reject tracks with more than 1 px forward-backward error or
18 levels of patch error. At least 36 tracks survived per pair over
694–708 s. Time the absolute horizontal path within each selected window.

| Window (s) | Net frame widths | Peak widths/s | 10–90% (s) |
|---|---:|---:|---:|
| 695.10–695.96 | +.600 | 1.86 | .362 |
| 695.96–696.60 | −.462 | 1.67 | .354 |
| 700–701.15 | +.925 | 2.03 | .434 |
| 703.78–704.50 | −.500 | 1.14 | .427 |
| 704.51–705.10 | +1.065 | 4.10 | .273 |

These are hand-selected examples. Changing window endpoints changes
the measurements, especially during the last rapid reversal.
[Warbird formation flying](https://youtu.be/M9FY0GMhhHk?t=814)
shows a long hold off the wing. A camera facing the pilot in
[a civilian mock dogfight](https://youtu.be/zLqrlcw3DSk?t=559)
shows a substantial sustained side and upward look even as the bank
changes. Both are edited. The [K8 glider](https://youtu.be/loOehgr1i0Y?t=190)
gives an example of a relatively steady panel during a turn. These are
qualitative checks. The dogfight camera does not measure a glasses view.

## Reproduce

Run from the root with NumPy, SciPy, OpenCV, FFmpeg and local silent
copies. The script uses the existing Grumman flow cache. On an empty
cache generate the first three chunks using the procedure below.
The optional second source is the native 480 × 360 Mustang clip.

```sh
for i in 0 960 1920
do
    python3 research/rhythm/glasses.py "$i" "$((i+960))"
done
python3 research/rhythm/glances.py /path/to/mustang.mp4
```

[Head movement and its relation to hearing](https://pmc.ncbi.nlm.nih.gov/articles/PMC10338176/)
reviews the task dependence of voluntary turns.
[Head-EyeK](https://ludwigsidenmark.com/src/documents/Head-EyeK.pdf)
discusses separate gaze and head trajectories. A glasses camera rides
on the latter. The timing ranges here constrain large looks, with faster
response reserved for small player corrections.

## Repeatable in-game flight

[pilot.cpp](pilot.cpp) applies integer relative mouse counts, recenter
events and stick inputs to the normal flight code. It writes the actual
flight to a replay and reports lens position in aircraft axes. A second
file uses the same inputs with the clean camera. The driven trajectory
contains no captured camera poses from the references.

```sh
make -f Makefile -f research/trace/lab.mk build/pilot-glances build/fly
build/pilot-glances /tmp/glasses.eft
build/pilot-glances /tmp/clean.eft clean
for mode in glasses clean
do
    build/fly --single --route 1 --replay /tmp/$mode.eft --size 1600x900 \
        --fps 30 --seconds 14 --film /tmp/$mode.mp4
done
```

Compare the port wing check at 1–2 s, instrument glance near 3.5 s,
sustained bank from 5 to 8 s and reversals at 10–12 s. The same angles
occupy fewer pixels in the game at its default 124° horizontal field
than in the cropped glasses video. [GLASSES.md](GLASSES.md) details
the projection, motion and steady-flight comparison.
