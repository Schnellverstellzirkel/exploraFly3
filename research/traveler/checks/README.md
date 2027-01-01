# Independent ground observations

The [Kerrville glasses clip](https://youtu.be/SvJ_o_QdmI0?t=118) starts at
118 s for these measurements. Frame numbers are zero based at 30 Hz.
Coordinates are in metres in the runway frame and pixels in the original
1920×1080 display. The first pixel centre is (0.5, 0.5).

* [Shelter](shelter.csv) holds 35 manually identified corners of the
  small roof beside the boundary fence. Measurements from a 3× crop are
  reliable to roughly two pixels at the rear left and three at the
  apparent front right. The roof model and its overhang are estimates.
* [Localizer](localizer.csv) holds 37 manually identified highlights
  on the eight elements facing the approach. Spacing comes from a fit
  to the [3DEP returns](../canopy.md). Uncertainty is roughly two pixels
  across and four vertically. A glint can fall off the cover centre.

Use these observations as a check on the reconstructed camera and survey.
The multi-view solve excludes tracks near these features. Its independent
point positions and bearing estimates receive no target from either file.
