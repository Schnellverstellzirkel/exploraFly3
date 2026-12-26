"""Numerical comparison of snow in the reference, pre-lighting coverage and satellite dates.

The local JPEG is read only for sample statistics. No output image is produced.
"""
from pathlib import Path
import subprocess
import numpy as np
from PIL import Image
from scipy import ndimage
from marks import SKYLINE
from seasonal import SCENES, sample
from verify import terrain_hits
from horizon import CACHE


def photo():
    source, = Path(".codex-attachments").glob("*/*/1000154368.jpg")
    with Image.open(source) as image:
        return np.asarray(image).astype(float)


def white(rgb):
    return (np.min(rgb, axis=-1) > 187) & (np.ptp(rgb, axis=-1) < 42)


def union_score(a, b):
    return np.count_nonzero(a & b) / max(1, np.count_nonzero(a | b))


def smooth(x):
    t = np.clip(x, 0, 1)
    return t*t*(3 - 2*t)


class Samples:
    def __init__(self, path=CACHE / "current.depth"):
        # Approximate contour of the cockpit, mirror and frame in the photograph.
        edge = np.array([(0, 850), (85, 812), (145, 785), (227, 723), (290, 706),
                         (292, 698), (340, 701), (389, 749), (428, 804), (489, 884),
                         (551, 981), (573, 972), (619, 989), (621, 1060), (719, 1180)])
        y, x = np.indices((1280, 719))
        depth, east, north, altitude, distance = terrain_hits(path)
        # Exclude the sky, airframe, yaw string, strong gauge reflection and
        # extreme foreground. This is a measurement mask on the native pixels.
        mask = ((depth > 0) & (y < np.interp(x, *edge.T) - 7) &
                (y > np.interp(x, *SKYLINE.T) + 6) & (distance < 9500) &
                (north < 6899900) & (east > 410300))
        mask &= ~((x > 642) & (y < 586))
        mask &= ~((x > 274) & (x < 330) & (y < 663))
        self.pixel = np.nonzero(mask)
        self.y, self.x = self.pixel
        self.east, self.north = east[mask], north[mask]
        self.h, self.d = altitude[mask], distance[mask]
        self.rgb = photo()[mask]
        self.white = white(self.rgb)
        data = np.frombuffer(subprocess.check_output(["zstd", "-dc", "assets/tafjord.veg"]),
                             dtype="<u2").reshape(4096, 4096)
        self.cells = ((self.north - 6874520)*.1 - .5, (self.east - 399960)*.1 - .5)
        self.cover = self.interpolate(((data >> 8) & 15).astype("f")) / 15
        self.green = self.interpolate(((data >> 4) & 15).astype("f")) / 15
        self.bright = self.interpolate((data & 15).astype("f")) / 15

    def interpolate(self, a):
        return ndimage.map_coordinates(a, self.cells, order=1, output=float)

    def zones(self):
        def patch(x, y, w, h):
            return ((self.x >= x) & (self.x < x+w) & (self.y >= y) & (self.y < y+h))
        return {"A16": patch(421, 540, 248, 172), "A17": patch(552, 724, 167, 210),
                "A20": patch(445, 697, 132, 147), "Close": patch(590, 850, 102, 128),
                "Nibba": self.d < 1000, "Crest": (self.d >= 1000) & (self.d < 2710),
                "Middle": (self.d > 4100) & (self.d < 9000), "All": self.d < 9500}

    def season(self, scene):
        # Same pilot index and brightness gate as research/geology. The Earth
        # Search COGs here report that the additive BOA offset is already applied.
        g, swir, label = (sample(scene, name, self.east, self.north)
                          for name in ("B03", "B11", "SCL"))
        if not np.isfinite(g+swir+label).all():
            raise ValueError("Bounds invalid for spectral tile")
        ndsi = (g-swir) / np.maximum(g+swir, 1.)
        fsc = (.5 + .5*np.tanh(2.65*ndsi - 1.42)) * np.clip((g-650.) / 850., 0, 1)
        return fsc, label, g, swir


def report(s):
    zones = s.zones()

    def row(name, values, function=np.mean):
        print("%-14s" % name, " ".join("%7.3f" % function(values[m]) for m in zones.values()))

    def scores(name, prediction):
        row(name, prediction)
        print("%-14s" % "  IoU", " ".join("%7.3f" % union_score(prediction[m], s.white[m])
                                           for m in zones.values()))

    print(" "*14, " ".join("%7s" % name for name in zones))
    print("Pixels        ", " ".join("%7d" % np.count_nonzero(m) for m in zones.values()))
    row("Reference", s.white)
    row("Mean cover", s.cover)
    scores("Baked > 0.5", s.cover > .5)
    scores("Material", smooth((s.cover-.13)/.61) > .5)
    for scene in SCENES:
        f, label, green, swir = s.season(scene)
        scores(scene.split("_")[2], f > .5)
        row("  SCL cloud", np.isin(label, [3, 8, 9, 10]))
        row("  SCL snow", label == 11)


if __name__ == "__main__":
    report(Samples())
