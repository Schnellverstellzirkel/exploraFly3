# Kerrville · glasses landing

The target is the continuous final approach in
[Kick Ass Adventure's Grumman Traveler flight](https://youtu.be/SvJ_o_QdmI0?t=118)
into Kerrville Municipal, Texas. Compare the 930 frames in [118, 149)
seconds at 30 Hz. Frame 390 in this interval is 131 s in the video.
The runtime uses measured motion and separately generated geometry.
Keep the source video local. Text overlays and the soundtrack are excluded.

## Camera motion within the cabin

[cabin.py](cabin.py) starts at 131 s and tracks forwards and backwards.
It uses reciprocal pyramidal Lucas–Kanade flow against fixed landmarks,
normalized correlation on two fasteners and point-to-normal constraints
along the curved seal. At each step a robust perspective pose solve
penalizes large translation changes under partial occlusion. Nominal
depths set the scale. This follows the idea of separating background and
moving rigid components in [dynamic structure from motion](https://openaccess.thecvf.com/content/ICCV2025/papers/Chen_Back_on_Track_Bundle_Adjustment_for_Dynamic_Scene_Reconstruction_ICCV_2025_paper.pdf).
Coordinates are right/down/forward. Use the [measured delivered
projection](../video/glasses.md) with a 1,575 px focal length at 1920 × 1080.

The third upper fastener has no target point in the pose solve. In the
separate [720-line track](../rhythm/GLASSES.md) take every 26th sighting
of that fastener to estimate its location relative to the cabin. Project
that point into the remaining 524 views. The 1080-line equivalent error
was 1.41 px median, 2.37 px at p90 and 4.38 px at p99. Both encodes
come from the same flight. This checks the track at that point. The
absolute head translation and the unknown dimensions of the cabin remain
coupled, especially when only the upper frame is visible.

To reproduce, use a local 1920 × 1080, 30 Hz copy, a scratch directory,
FFmpeg, OpenCV, Python, NumPy and SciPy. The last argument to the script
is optional and runs the independent landmark check.

```sh
mkdir -p .cache/traveler
ffmpeg -v error -ss 118 -i "$SOURCE" -an -frames:v 930 -vf extractplanes=y \
    -pix_fmt gray -f rawvideo .cache/traveler/grumman.luma
python3 research/traveler/cabin.py .cache/traveler .cache/rhythm/meta/track-118.csv
```
