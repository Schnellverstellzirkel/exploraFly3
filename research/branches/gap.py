"""Extract solar gap data and simple observed area bounds from Kuusk et al.

Requires .cache/botanics/jarvselja.pdf. Nadir gap is averaged over 0-5
degrees. The area divided by summed crown area is a lower bound. If crowns
overlap, the mean silhouette area has to be larger.
"""
import numpy as np
import pymupdf

pdf = pymupdf.open(".cache/botanics/jarvselja.pdf")
for name, page, closure, canopy in [("spruce", 45, 1.25, .90), ("pine", 39, .79, .74), ("birch", 30, 1.09, .80)]:
    plot = pdf[page-1].get_drawings()
    border = plot[-1]["rect"]
    segments = [seg[1] for curve in plot[-8:-1] for seg in curve["items"] if seg[0] == "l"]
    angle, gap = np.array(segments).T
    angle = 90 * (angle - border.x0) / border.width
    gap = .5 * (border.y1 - gap) / border.height
    ok = np.abs(np.diff(angle, prepend=-1)) < .5
    angle, gap = angle[ok], gap[ok]
    values = [gap[abs(angle-a) <= 5].mean() for a in range(0, 90, 10)]
    # Optional estimate, assuming single or double overlap and equal,
    # independent coverage at each point inside the crown disc.
    overlap = closure - canopy
    estimated = (closure - np.sqrt(closure**2 - 4*overlap*(1-values[0]))) / (2*overlap)
    print(name, "gap 0-80°", np.round(values, 3), "minimum area ratio",
          round((1.-values[0])/closure, 3), "overlap model", round(estimated, 3))
