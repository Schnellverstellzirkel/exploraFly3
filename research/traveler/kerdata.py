"""Common surveyed UTM coordinates for the offline KERV tools."""

import numpy as np
import tifffile
from scipy import ndimage

start = np.array([491134.85179301, 3316407.20323154])
along = np.array([492523.8735687, 3315217.2100701]) - start
along /= np.linalg.norm(along)
across = along[::-1] * [1, -1]


def sample(tile, x, y, order=1):
    with tifffile.TiffFile(tile) as f:
        tags = f.pages[0].geotiff_tags
        offset = np.array(tags["ModelTiepoint"][-3:-1])
        pixel = np.array(tags["ModelPixelScale"][:2]) * [1, -1]
        a = f.asarray()
    xy = (
        start + np.asarray(x)[..., None] * across + np.asarray(y)[..., None] * along - offset
    ) / pixel - 0.5
    i, j = xy[..., 1], xy[..., 0]
    if a.ndim == 2:
        return ndimage.map_coordinates(a, (i, j), order=order, cval=float("nan"))
    return np.stack(
        [ndimage.map_coordinates(c, (i, j), order=order) for c in np.moveaxis(a, -1, 0)], axis=-1
    )
