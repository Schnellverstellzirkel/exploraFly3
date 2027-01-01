# Which face does the rock belong to?

At the end of the [telephoto](telephoto.md) test a narrow wall returned
toward the camera. The depth was correct. Pigment and bumps stretched
into long stripes down its inside face. Even a perfect texture filter
cannot recover a dimension that the chosen projection has collapsed.

Displacement applies two successive horizontal slips. The resulting
surface can lie over another part of the survey. Previously the fragment
found a 2.5 m host at its **displaced** position, inverted the slips and
substituted the smoother 10 m normal there. This lost the ledge precisely
where we needed its dip.

[Surface gradient bump mapping](https://jcgt.org/published/0009/03/04/)
suggests composing perturbations in a common tangent space. Here the
space itself needs reconstruction before applying any material.

1. Invert the second slip and then the first. Keep both rows of the
   local inverse differential. Evaluate the continuous measured host
   **once** at the recovered chart coordinates. Outside the displaced
   span pass the original coordinates and skip the inverse.
2. Transport the host normal by the transpose of that inverse differential.
   The smooth result and the finite triangles can diverge on a slip edge.
   Compare it with the one-sided plane inferred from visible depth.
3. For unit plane normal G and transported normal T, let c = dot(G,T)
   and t = T − cG. Normalized interpolation with fraction b gives the
   direction G + t b/(1 − b + bc) while that denominator is positive.
   Limit the transverse displacement to tan(π/8), using the cone boundary
   for a backward candidate. Retire this constraint with displacement
   weight. The code also reduces trust near silhouettes.

An orthogonal triplanar frame always has a dominant absolute cosine of
at least 1/√3. At full weight, adding at most 22.5° to acos(1/√3)
keeps the dominant axis within 77.24° of the visible plane, i.e. at
least 0.22 projected area per unit surface. This bound is local to the
estimated plane. It does not cover secondary taps, faded transitions,
UV distortion or a wrong depth neighbour.

## Static test

Build each revision normally. Use the same non-rolled sight throughout.
The report reads unfiltered floating-point channels before optics.

```sh
make -j2 -f Makefile -f research/color/lab.mk build/color-probe
export EF3_OUTCROP=8
tools/validate build/color-probe vatn /tmp/return --material --stride 3 \
    --look 290.91720 -18738.34364 25.61336 47.71912 9.41393 0 \
    193.1 51.4 1.50 3840 168 9.35 2160
python3 research/outcrop/transport.py /tmp/return.f32
```

[transport.py](transport.py) builds a separate three-pixel finite
difference of unit sightlines and range. It rejects discontinuities and
checks the selected axis in the survey bedding frame. Numbers below
refer to the original material frame and the 4K geometry from
`919eb10`, then the inverse-chart host and finally the constrained
transport. Keep the script's basis fixed for this comparison.

| Field | Valid | Error over 45° | Projected area below ¼ |
|---|---:|---:|---:|
| Wall, original | 896532 | 1.0190% | 0.4214% |
| Recovered chart | 896537 | 0.1572% | 0.0858% |
| Constrained | 896537 | 0.0193% | 0.0144% |
| Inside return, original | 406 | 86.45% | 78.08% |
| Recovered chart | 406 | 10.59% | 8.62% |
| Constrained | 406 | 0.49% | 0.74% |

## Motion and cost

```sh
make -j2 -f Makefile -f research/uplands/probe.mk build/uplands-probe
build/uplands-probe /tmp/hv olden 6770.939783989161 18286.873131365515 997.0 \
    178.93207964426867 -1.3440550905592459 254.52186354686972 33.67107561296735 1088 13 91 2 --cross 2.38
python3 research/uplands/bands.py 228 122 587 342 $(ls -v /tmp/hv/*.png)
build/uplands-probe /tmp/dz fjord 290.91720 -18738.34364 25.61336 \
    47.71912 9.41393 193.1 51.4 1216 13 86 2 --cross 1.52
python3 research/uplands/bands.py 255 136 656 383 $(ls -v /tmp/dz/*.png)
build/uplands-probe /tmp/pass fjord 4207.73422 -15176.70262 903.35669 \
    47.71912 9.41393 193.10000 51.40000 1088 13 38 2 --cross 41
python3 research/uplands/bands.py 228 122 587 342 $(ls -v /tmp/pass/*.png)
build/uplands-probe /tmp/close fjord 4339.11470 -15057.23569 932.79854 \
    47.71912 9.41393 193.10000 51.40000 1088 13 4 2 --cross 41
python3 research/uplands/bands.py 228 122 587 342 $(ls -v /tmp/close/*.png)
```

The camera moves across the wall at 120 Hz. Track every second frame
in both directions with the existing [optical flow check](../uplands/bands.py).
The mean of six luma RMS errors, in 8-bit levels, moved from 3.19 to
3.27 at Hoven, 3.01 to 2.97 in the narrow crag view, 3.36 to 3.29
at 200 m and 2.44 to 2.40 at 20 m. This fixes a spatial error.
The small changes in motion are mixed.

On a shared Radeon 780M, two interleaved 46-frame wall passes per
version at 1080p increased median land time by 0.09–0.36 ms across
five ranges. Other passes also slowed. The terrain kernel used 128
allocated vector registers both times and the compiler reported ten
extra instructions with one fewer vector memory instruction. There
are no extra images or passes. Recheck on an idle target GPU before
deciding whether the cost is acceptable.
