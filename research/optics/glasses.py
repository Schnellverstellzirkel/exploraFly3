"""Signal statistics of the supplied Grumman source. No media output."""
import numpy as np
from footage import frames

clip = 'youtube/glasses-720'
source = 'youtube/glasses-first'


def mask(width, height):
    y,x = np.ogrid[:height,:width]
    # Exclude both overlaid logos, with a conservative margin.
    return ~(((x < width*.31) & (y < height*.14)) |
             ((x > width*.74) & (y > height*.89)))


def stats(y,cb,cr,keep):
    hist = np.cumsum(np.bincount(y[keep], minlength=256))
    hist = hist/hist[-1]
    levels = np.searchsorted(hist, [.001,.01,.05,.50,.95,.99,.999])
    valid = keep[::2,::2]
    # Summaries of 4:2:0 chroma, excluding boundaries of mixed blocks.
    h = np.minimum(np.minimum(y[::2,::2],y[1::2,::2]),np.minimum(y[::2,1::2],y[1::2,1::2]))
    saturation = np.hypot(cb.astype(np.float32)-128,cr.astype(np.float32)-128)
    sat = np.sqrt((saturation[valid]**2).mean())
    high = saturation[valid & (h >= levels[-2]-4)]
    return [*levels, 100*hist[16], 100*(1-hist[234]),sat,
            np.sqrt((high**2).mean()) if high.size else 0]


def show(start,end,data):
    block = data[(data[:,0]>=start)&(data[:,0]<end),1:]
    print(f'{start:6.1f} {end:6.1f} {len(block):4}', *(f'{x:6.2f}' for x in block.mean(axis=0)))


def overview():
    keep = mask(1280,720)
    measured = []
    for t,y,cb,cr in frames(clip,0,194,15):
        measured.append([t,*stats(y,cb,cr,keep)])
    data = np.array(measured)
    print('  from     to    n  Yp.1     p1     p5    p50    p95    p99  p99.9    lo%    hi%   Crms   Ctop')
    for start,end in [(0,5),(16,25),(33,42),(52,59),(66,72),(72,74),(74,77),(78,88),
                      (90,96),(108,116),(122,134),(144,153),(160,169),(181,189)]:
        show(start,end,data)


if __name__ == '__main__':
    overview()
