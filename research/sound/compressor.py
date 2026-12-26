"""Check historical compressor blade pitch against a second source.

A pinhole projection of equal angular steps. Requires NumPy and SciPy.
Input points trace the outer corner of each visible blade tip at the
bottom of NACA RM E50K24, figure 2. Reproduce the inspection rectangle with

    pdftoppm -f 23 -l 23 -singlefile -scale-to 3200 -x 640 -y 1900 \
      -W 1200 -H 920 -png 19930086451.pdf stage1

The source scan is available from
https://ntrs.nasa.gov/api/citations/19930086451/downloads/19930086451.pdf
"""
import numpy as np
from scipy.optimize import least_squares


tips = np.array([
    [54, 634], [78, 686], [113, 733], [179, 783], [245, 824], [331, 854],
    [424, 876], [523, 888], [624, 890], [722, 880], [814, 859], [892, 828],
    [966, 790], [1010, 746], [1046, 692], [1068, 636]
])


def residual(camera, blades):
    x, y, a, b, offset, perspective, slant = camera
    t = 2*np.pi*(np.arange(len(tips)) - 7.5) / blades + offset
    u, v = np.sin(t), np.cos(t)
    z = 1 - perspective * v
    prediction = np.stack([x + a*u/z, y + (b*v + slant*u)/z], axis=-1)
    return (tips - prediction).ravel()


if __name__ == "__main__":
    for n in (33, 36, 39):
        fit = least_squares(residual, [560, 600, 490, 250, 0, .1, 0], args=(n,),
                            bounds=([535, 475, 480, 180, -.1, 0, -12],
                                    [590, 720, 530, 360, .1, .24, 12]))
        print(n, "blades, RMS per coordinate", np.sqrt(np.mean(fit.fun**2)), "px")
