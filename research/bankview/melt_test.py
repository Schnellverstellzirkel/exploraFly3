"""Independent 10.24 km Tafjord transfer check for the pooled geology snow estimator."""
import subprocess
import numpy as np
from scipy.special import expit
from horizon import CACHE
from seasonal import SCENES, load


def window(scene):
    # Replicate the 20 m samples in this check to follow research/geology/melt.py.
    # This differs from the native projected photo probe's bilinear interpolation.
    fields = []
    for band in ("B03", "B11", "SCL"):
        data, pitch, west = load(scene, band)
        m = 10240//pitch
        x = (420440 - west)//pitch
        v = data[m:2*m, x:x+m][::-1].astype("f")
        fields.append(v if pitch == 10 else v.repeat(2, 0).repeat(2, 1))
    return fields


def main():
    raw = np.memmap(CACHE / "relief.f32", "<f4", mode="r", shape=(4096, 4096))
    dem = raw[500:1525, 2048:3073] - 2.5
    packed = subprocess.check_output(["zstd", "-qcd", "assets/tafjord.veg"])
    values = np.frombuffer(packed, "<u2").reshape(4096, 4096)[500:1524, 2048:3072]
    june, green, bright = [((values >> k) & 15).astype("f")/15 for k in (8, 4, 0)]
    a, b, c, d = dem[:-1, :-1], dem[:-1, 1:], dem[1:, :-1], dem[1:, 1:]
    h = (a + b + c + d)*.25
    dx = (b + d - a - c)*.05
    dy = (c + d - a - b)*.05
    nz = 1/np.sqrt(1 + dx*dx + dy*dy)
    g, swir, scl = window(SCENES[1])
    index = (g - swir)/np.maximum(g + swir, 1)
    correction = (.776*nz + .4)/(np.maximum(0., (.776 - .12*dx + .62*dy)*nz) + .4)
    t = np.clip((g*correction - 900)/900, 0, 1)
    target = (.5 + .5*np.tanh(2.65*index - 1.42))*t*t*(3 - 2*t)
    score = (-1.72 + .00106*(np.clip(h, 650, 1600) - 1100)
             + 4.71*(june - .5) - 4.08*green + 4.68*(bright - .5))
    prediction = june*expit(score)
    valid = np.isin(scl, [4, 5, 11]) & (h > 400) & (june > .02)
    for label, good in (("Tafjord", valid), ("High areas", valid & (h > 1500))):
        print(label, np.count_nonzero(good), "target", round(float(target[good].mean()), 4))
        for mode, value in (("June", june), ("Pooled forecast", prediction)):
            error = value[good] - target[good]
            overlap = np.sum((value[good] >= .5) & (target[good] >= .5))
            union = np.sum((value[good] >= .5) | (target[good] >= .5))
            print("%-15s mean %.4f, MAE %.4f, RMS %.4f, IoU %.4f" %
                  (mode, value[good].mean(), abs(error).mean(),
                   np.sqrt(np.mean(error**2)), overlap/union))


if __name__ == "__main__":
    main()
