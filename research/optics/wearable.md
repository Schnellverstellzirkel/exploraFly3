# Depth tolerance of the head camera

The pilot should be able to check the mirror without pulling focus from the sky.
A focus sweep with the original wide camera measured 0.019 reciprocal metres at
the wide stop and 2.078 when pointing at the mirror. Both are sensible autofocus
targets for a large camera. The switch is conspicuous in a wearable recording.

[TechInsights](https://www.techinsights.com/zh-cn/node/58180) identifies the IMX681
and 1 µm pitch in the Wayfarer. The [manufacturer's brochure](https://visionsourceshowcase.luxottica.com/wp-content/uploads/Ray-Ban-Meta-Brochure.pdf#page=19)
gives 3024 × 4032 stills. The game's landscape output assumes a 3024-site
horizontal crop. The 1.6 mm focal length, f/2.2 aperture and fixed 1 m focus
are model choices, pending a measured lens profile. Zoom reframes the scene at
the same delivery quality. It does not open a larger pupil.

For a sensor focused at vergence q and a surface at d, similar triangles give
the radius in pixels as 0.5 × pupilDiameter × focalPixels × |d − q| / (1 − fq).
Choosing q = 1/m minimizes the worst blur from 0.5 m through infinity.
At 1920 × 1080 the endpoints have a radius of 0.37 pixels. A
[convex mirror](https://openstax.org/books/university-physics-volume-3/pages/2-2-spherical-mirrors)
with 310 mm radius places distant objects at most another 155 mm behind its
surface in the paraxial approximation. For a 480 mm viewing distance the surface
and the virtual image both stay within 0.41 px. We keep the actual mirror
depth for body reprojection. This overestimates the blur radius of the reflection
by up to 0.19 pixels head-on at that distance. No material mask is needed.

Small discs contribute r²/4 per axis to the existing shutter and optical
covariance. Only very close objects reach the larger gather. The maximum
includes the exact centre sample as a guard for thin foreground edges.
The lens has no focus motor. The meter skips the second histogram and its
reductions while retaining exposure, highlights, shutter and adaptation.
The calibrated, rectified approach rig retains its separately measured falloff.

## Check

Build with `make -f Makefile -f research/pilot/lab.mk build/pilot-shot`.
Run with `PILOT_WIDTH=1920 PILOT_HEIGHT=1080 PILOT_GLASSES=1 build/pilot-shot /tmp/check- flight tilt survey mirror chart`.
This captures the live F4 resolve after 12 stationary samples at 120 Hz.
The normal camera still runs its own autofocus. Crops here used a private
pilot, so the exact contents of the reflected face vary. Exposure gain in the
wide view was 5.446877 in both versions.

| 1080p crop (x, y, w, h) | RMS adjacent 8-bit luma difference before | After |
|---|---:|---:|
| Flight, mirror (916, 350, 137, 37) | 6.05 | 10.27 |
| Flight, mountain (318, 528, 285, 175) | 3.77 | 3.70 |
| Tilt, mirror (879, 341, 310, 91) | 5.12 | 7.82 |
| Chart, LCD (594, 301, 325, 341) | 8.55 | 8.31 |

Differences are measured over horizontal and vertical neighbours with equal
weight, using OpenCV grayscale. They check edge retention, without establishing
optical identity to a real device.

### Synchronizing reusable camera buffers

A live, paused Kerrville inspection with four F5 captures under X11
exercised a different submit pattern from a headless render. Synchronization
validation reported two storage-write conflicts when reusing frame slots.
The meter had host-read visibility only. The tile records were protected
between passes within a frame but lacked a reuse barrier before resolve.
A fence marks the host retirement point. Reusing the storage on the GPU
also needs the [write-after-write memory dependency](https://docs.vulkan.org/guide/latest/synchronization_examples.html).
Extend the existing meter dependency to cover compute writes and include
the tile slice with the half-resolution buffer before resolve. In the
same interactive test on llvmpipe the count went from 112 to zero.

The recording path now compiles the shared reprojection kernel without
the defocus declarations, shared workgroup storage or tile writes. Its
own lens still samples the same linear history. The ordinary view uses
both reuse dependencies. The meter dependency remains in both modes.
In alternating 930-frame 1080p runs on the RTX 4060 Laptop the reported
resolve stage averaged 0.603 ms with the general shader and 0.594 ms
with the specialized shader. Total frame medians overlapped. Five RADV
PNG captures at 0, 7, 13, 24 and 28 seconds matched byte for byte.
The live test also passed with two F4 switches and five F5 captures.
