# Traveler overhead magnetic compass

On the [Kerrville approach](https://youtu.be/SvJ_o_QdmI0?t=118) the 12 moves
past the nose of the little aeroplane during the flare. The period of the
brightest rim marks is 10°, with small spots halfway between. A horizontal
heading alone missed the early reading by more than 10°.

## Instrument and fit

[Precision Aviation's installation bulletin and drawings, pp. 2 and 5–6](https://www.pai700.com/pai700instructions2020.pdf)
show a PAI-700 dry compass, its miter drive, compensator and overhead bracket.
The [FAA instrument chapter, Fig. 8-38](https://www.faa.gov/sites/faa.gov/files/regulations_policies/handbooks_manuals/aviation/phak/10_phak_ch8.pdf#page=27)
explains the fixed index, graduations and eddy-current damping. I used the
observed marks to identify the design family. Exact model and trim are uncertain.

* I held the `4ccca86` eye and aircraft poses fixed. Triangulating stationary
  [case patches](eye_survey.py) placed the upper port fold at 0.628 m
  forward and the lower corner at 0.608 m. The fitted front starts at
  0.623 m. I used the radial symmetry of the tick band to constrain the lens
  plane and checked the port, starboard and underside contours along their
  projected normals. The rear return was about 11 pixels too high. It now
  curves under the case with a 6.6 mm radius.
* These are effective dimensions in the cabin reconstruction. The aperture
  measures 72.6 mm here, larger than the manufacturer's nominal 2.25 inch
  opening. Depth from a few centimetres of head motion, camera scale and
  the unknown enclosure limit the physical accuracy. The hidden return and
  back are inferred. Check the passenger seat as well as the pilot's seat.
* The cover carries the stationary aircraft outline. A ray traverses
  1.35 mm of transparent material of index 1.49 and a 2 mm air space
  to sample the rotating scale. The bezel masks that ray. The side sheet
  has a broad anisotropic highlight. The rotor can shadow it. Bounced
  light on the face and the overhead reflection change with attitude.
  [Chen et al., SIGGRAPH 2026](https://github.com/tuzhong007/quadratic-stroke-sdf)
  describe local GPU distance evaluation for vector marks. This small
  alphabet uses explicit line and arc distances with a pixel footprint.
  [Kneiphof et al., 2025](https://doi.org/10.1111/cgf.70175) discuss
  filtering reflected light over finite lobes. This implementation keeps
  the existing finite solar reflection model for the turned wire and an
  analytic broad lobe for the sheet. It needs no new texture or pass.

## Measuring motion

Run the following on the native 1080p30 BT.709 recording from the project root.

```sh
git show 4ccca86:assets/kerrville.track > .cache/compass.track
python -m research.traveler.compass "$PILOT" --track .cache/compass.track --depth 4.14
```

[compass.py](compass.py) projects the card and reads two bands in polar
coordinates. The twelfth angular harmonic of the numbers resolves the
ambiguity in the 36th harmonic of the long ticks. It rejects weak or
inconsistent readings and ignores clipped sectors. Only the diagnostic
samples the movie. The game projects a single effective field vector onto
the rotor plane using the live airframe axes. The heading gyro is independent.

A first fit on 636 usable RGB crops gave a level runway reading of 125.58°
and an effective dip of 46.05°. [KERV runway 12](https://www.aopa.org/destinations/airports/KERV)
is listed at 125° magnetic. The dip here includes installation and calibration
effects. It should not be used as a geographic field measurement. Adding a
fitted 0.2 s response reduced held-out error by just 0.06°, so the simulation
uses instantaneous magnetic equilibrium. Fast manoeuvres, pivot friction
and magnetic disturbances remain unmodelled.

Rechecking the final geometry on source luma gave 727 readings and refitted
values of 125.58° and 46.94°. The 1st and 99th percentiles were 112.6° and
132.5°. Using the original fit, mean absolute error fell from
4.034° with the old 129.26° plus yaw model to 1.443°. The 239 readings in
seconds held out from fitting improved from 4.084° to 1.813°. Reading the
rendered card back on 729 common RGB pairs gave 1.415° mean error against
the recording, and 0.144° against the magnetic model itself.

## Native image and GPU checks

I compared `4ccca86` and `70223e1` before movie encoding against 930
decoded pilot frames at 118–149 s. Both runs used 1920×1080 at 30 Hz
and the same four windows starting at frames 0, 232, 464 and 696, with
18 preceding exposures where available. The [old label map](gaps.cpp)
defines both supports. Label 11 modulo 20 covers each 4×4 block belonging
to the compass. A 16 px dilation also includes the thin metal returns and
adjacent background. All errors are in 8-bit codes at native coordinates,
with the [standard graphic exclusions](compare.py). Temporal error is the
mean absolute difference of successive Y′ residuals at corresponding
pixels in adjacent crops.

| Support | RGB MAE before → after | RGB RMS before → after | Temporal Y′ before → after |
|---|---:|---:|---:|
| Compass, 50.38 million pixels | 15.01 → 10.47 | 24.78 → 18.11 | 9.19 → 7.77 |
| With 16 px margin | 16.06 → 11.81 | 27.01 → 20.69 | 9.89 → 8.41 |
| Compass, seconds 1, 4, 7, …, 28 held out of numerical fitting | 15.11 → 10.76 | 24.98 → 18.61 | 9.43 → 8.02 |

The supplied closeup at 13 s was visible during development. Excluding
seconds 10, 13 and 28 from the holdout leaves 210 frames and MAE
15.60 → 10.83. Of 884 frames showing the compass, 881 improved. The
render still has cleaner edges and a steadier reflection than the recording.

Native game captures using `--airfield --start 13` and `--start 24` gave
compass MAE 15.27 / 18.92 on `56196c0`, 15.28 / 18.93 on `118a3ce`
and 9.83 / 10.00 on `70223e1`. Those historical comparisons include other
changes to the scene and camera.

On the Radeon 780M I alternated the old and new cabin mesh and shaders
in one process, matching 192 frame pairs per mode after 64 warmups. The
trajectory used frames 273–368 twice. Median cabin times were 0.347 →
0.339 ms with glasses and 0.370 → 0.361 ms unaided. This small difference
is within normal timing variation. The full cabin gained 813 vertices and
lost 224 triangles, adding 37,680 bytes. The survey header test and
off-axis front, starboard and rear views passed.

## Looking through the rolled lip

The illuminated opening in `8f30ae4` looked broad above and below
the graduations. On 106 even-second views with over 93% of the tick
band visible, sample the card every 2° and 0.25 mm. Compute the median
strength of the 36th angular harmonic at each radius. Its centroid
between 27.5 and 36 mm was 31.64 mm on the recording and 31.34 mm in
the game. The game had a pronounced dip at the intermediate spots.
The bright border was mostly an illumination error. Compare the
upper sector of the dial in the native 131 s frame.

Reduce the clear radius from 36.3 to 35.7 mm while keeping the outer
bevel at 37.5 mm. A lateral phase difference of about half a millimetre
is consistent with a little more air behind the cover. Use 2.5 mm
and remeasure the projection at 4.64 mm effective depth. The magnetic
field, gears and fixed index are unchanged. The smaller five-degree
spots and slightly wider major strokes remain legible on a close look.

As in [Gao et al., SIGGRAPH Asia 2025](https://doi.org/10.1145/3757377.3763865),
integrate light over the opening analytically. A circular stop admits
a simple [disk view factor](https://ntrs.nasa.gov/api/citations/19690007459/downloads/19690007459.pdf#page=176).
For radius R, apparent separation h and radial distance r, set
K = R² − h² − r². The fraction of diffuse light admitted at that
point is ½ (1 + K / √(K² + 4h²R²)). Midpoint quadrature with
1,024 radial and 2,048 angular samples agreed to within 0.000005
at radii 0, 12, 23, 31.96, 34 and 35.7 mm. The same function estimates
how much of the cabin remains in reflection near the lip. The two
bright vertical returns feed scattered light into the cover. Their
effective spread and the rear window illumination are approximate.

Compare `dbc968f` and `b79125b` in the same four native windows as
above. Of 930 frames, 882 include the `8f30ae4` compass label above
row 552. Measure the disk and annuli separately by projecting their
radii on the cover plane, 1.35 mm behind the face.

| Support | Pixels | RGB MAE | RGB RMS | Temporal Y′ MAE |
|---|---:|---:|---:|---:|
| Compass | 50,469,584 | 10.33 → 9.81 | 18.11 → 17.76 | 7.72 → 7.48 |
| With 16 px margin | 64,659,408 | 11.55 → 11.14 | 20.60 → 20.36 | 8.37 → 8.19 |
| Disk through 38 mm | 15,626,197 | 7.77 → 6.47 | 10.33 → 8.69 | 5.96 → 5.26 |
| Disk, odd seconds | 7,532,343 | 7.82 → 6.57 | 10.40 → 8.80 | 5.92 → 5.24 |
| Graduations, 27–34 mm | 4,497,720 | 10.27 → 8.00 | 12.95 → 10.24 | 8.10 → 6.68 |
| Rim, 34–38 mm | 2,953,915 | 8.39 → 6.49 | 10.48 → 8.44 | 5.13 → 4.28 |

The rim still averages 2.62 Y′ codes dark. On 726 matched RGB readings
the mean absolute bearing error against the pilot stayed at 1.44°.
Against the magnetic model it rose from 0.139° to 0.152°. Run
`python -m research.traveler.compass "$PILOT"` for the updated source
luma check, 741 readings with 1.446° mean error.

With the updated mask the same single game captures at 13 / 24 s gave
compass MAE 15.69 / 18.94 on `56196c0`, 15.70 / 18.96 on `118a3ce`
and 10.15 / 8.80 on `b79125b`. The updated compass keeps the same
topology. Repeating the 192-pair 780M test against `8f30ae4`, including
the [receiver](receiver.md), added a paired median 0.006 ms to the cabin
pass in both modes. The full frame added 0.031 ms recorded and 0.011 ms
unaided. Timings varied, with cabin p95 of 0.58 → 0.68 ms recorded and
0.72 → 0.73 ms unaided. Inspect from the other seat for the recessed
cover, shifted scale and steady index.
