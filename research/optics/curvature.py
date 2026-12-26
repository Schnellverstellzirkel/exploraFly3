"""Fit horizon curvature on a low pass and on the high formation shot."""
import numpy as np
from scipy import ndimage, optimize
from footage import frames


def fit(x, y, weights):
    x = (x - 511.5) / 512
    a = np.stack((np.ones_like(x), x, x*x), axis=-1)
    w = np.minimum(weights / 20, 1.)
    def error(p):
        return (a @ p - y) * w
    initial = np.median(y), 0, 0
    p = optimize.least_squares(error, initial, loss='soft_l1', f_scale=3).x
    good = w > .3
    return (*p, np.median(np.abs(error(p)[good])) if np.any(good) else np.inf, np.mean(good))


def landing(frame,cb,cr):
    # Vertical contrast between the bright sky and the dark horizon.
    f = frame[287:465, 40:984].astype(float)
    smooth = ndimage.uniform_filter(f, size=(5, 9))
    edge = smooth[:-5] - smooth[5:]
    x = np.arange(0, edge.shape[1], 6)
    y = edge[:, x].argmax(axis=0)
    return fit(x + 40, y + 289.5, edge[y, x])


def formation(frame,cb,cr):
    # First crossing through the light haze band. Avoid the other aircraft.
    smooth = ndimage.uniform_filter(frame.astype(float), size=(9, 15))[::2,::2]
    c = ndimage.uniform_filter(cb.astype(float),size=(5,8))
    x = np.r_[8:222:3, 455:505:3]
    crossing = (smooth[60:239,x] > 170) & (c[60:239,x] < 147)
    y = crossing.argmax(axis=0)
    return fit(2*x,2*(60+y),np.where(y==0,0.,20.))


def measure(fn, start, stop):
    data = np.array([(sec, *fn(y,b,r)) for sec, y, b, r in frames(743229,start,stop)])
    print(fn.__name__, 'seconds horizon_px roll_slope_px curvature_px MAD valid_fraction')
    print(data[::6].round(2))
    t, height, _, bend, mad, valid = data.T
    mask = (mad < 4.) & (valid > .60)
    if mask.sum() < 4:
        return
    print('retained',mask.sum(),'of',len(t))
    for lag in (1, 2, 4):
        ok = mask[lag:] & mask[:-lag]
        dy, dc = height[lag:] - height[:-lag], bend[lag:] - bend[:-lag]
        ok &= np.abs(dy) > 3
        if ok.sum() > 2:
            slope = optimize.least_squares(lambda p: p[0]*dy[ok]-dc[ok],[0],loss='soft_l1').x[0]
            print('lag',lag,'samples',ok.sum(),'curvature derivative',round(slope,3),
                  'median absolute residual',round(np.median(np.abs(slope * dy[ok]-dc[ok])),2))
    x = height[mask] - 287.5
    k = optimize.least_squares(lambda p: p[0] * x + p[1] - bend[mask], [0,0], loss='soft_l1').x
    print('slope/intercept',k.round(3), 'curvature p10 p50 p90',
          np.percentile(bend[mask], [10,50,90]).round(2))


if __name__ == '__main__':
    measure(landing, 69, 84)
    measure(formation, 44, 64)
