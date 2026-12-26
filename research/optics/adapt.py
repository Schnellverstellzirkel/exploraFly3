"""Measure brightness on persistent aircraft features while the camera turns."""
import cv2 as cv
import numpy as np
from footage import frames
from glasses import mask, clip
from response import linear, grey
from chroma import toe

cv.setNumThreads(1)
cv.setRNGSeed(20261226)
cv.ocl.setUseOpenCL(False)


def sample(y, points):
    # Median of the same small footprint about the observed point.
    xy = np.rint(points).astype(int)
    x, z = xy[:,0],xy[:,1]
    area = y[np.clip(z[:,None,None]+np.arange(-5,6)[:,None],0,y.shape[0]-1),
             np.clip(x[:,None,None]+np.arange(-5,6),0,y.shape[1]-1)]
    return np.median(area,axis=(1,2))


def track(begin, end, rect, observe=None):
    valid = mask(1280,720)
    x0,y0,x1,y1 = rect
    acceptance = np.zeros_like(valid,dtype=np.uint8)
    acceptance[y0:y1,x0:x1] = valid[y0:y1,x0:x1]
    previous = None
    samples, coords, clocks = [], [], []
    params = dict(winSize=(21,21),maxLevel=4,
                  criteria=(cv.TERM_CRITERIA_EPS|cv.TERM_CRITERIA_COUNT,15,.01))
    for t,y,cb,cr in frames(clip,begin,end,1):
        if previous is None:
            pts = cv.goodFeaturesToTrack(y,600,.003,7,mask=acceptance,blockSize=9).reshape(-1,2)
            alive = np.ones(len(pts),bool)
            reference = pts.copy()
        else:
            pos,found,_ = cv.calcOpticalFlowPyrLK(previous,y,pts,None,**params)
            reverse,back,_ = cv.calcOpticalFlowPyrLK(y,previous,pos,None,**params)
            good = found[:,0].astype(bool) & back[:,0].astype(bool)
            good &= np.linalg.norm(reverse-pts,axis=1)<.8
            good &= ((pos[:,0]>=6)&(pos[:,1]>=6)&(pos[:,0]<1274)&(pos[:,1]<714))
            if (alive & good).sum()<6:
                raise ValueError(f'Tracks lost at {t:.4f} s')
            pts = pos
            alive &= good
        alive &= valid[np.clip(pts[:,1].astype(int),0,719),np.clip(pts[:,0].astype(int),0,1279)]
        coords.append(pts.copy())
        samples.append(sample(y,pts) if observe is None else observe(y,cb,cr,pts))
        clocks.append(t)
        previous = y
    # Reject moving objects, reflections and points far outside a common plane.
    H, keep = cv.findHomography(reference[alive],coords[-1][alive],cv.RANSAC,4.)
    alive[np.where(alive)[0]] &= keep[:,0]>0
    predicted = cv.perspectiveTransform(reference[alive,None],H).reshape(-1,2)
    err = np.linalg.norm(predicted-coords[-1][alive],axis=1)
    print(f'{begin:.3f}…{clocks[-1]:.3f}s tracks {len(pts)} retained {alive.sum()}',
          f'homography p50/p95 errors {np.percentile(err,[50,95]).round(2)}')
    return np.array(clocks),np.array(samples)[:,alive]


def analyze(begin,end,rect):
    t,codes = track(begin,end,rect)
    # F^{-1} after sRGB is a relative exposure proxy. Track pixel medians
    # only in the common valid interval. Report an alternate power law.
    u = np.clip((codes-16)/219,1.e-4,.9999)
    q = linear(u)
    light = np.sqrt(.25*toe*toe + (grey+toe)*q/(1-q))-.5*toe
    keep = (codes.min(axis=0)>=24) & (codes.max(axis=0)<224)
    log = np.log2(light[:,keep])
    pure = np.log2(u[:,keep])*2.2
    gain = log-np.median(log[:5],axis=0)
    alt = pure-np.median(pure[:5],axis=0)
    p = np.percentile(gain,[10,50,90],axis=1)
    print('non-clipped',keep.sum(), 'Y′, inferred EV p10/50/90 and pure-gamma median EV')
    for i in range(len(t)):
        print(f'{t[i]:8.4f}',f'{np.median(codes[i,keep]):5.1f}',
              *(f'{x:+6.3f}' for x in [*p[:,i],np.median(alt[i])]))
    if begin<73.:
        light = p[1]
        tail = np.median(light[-8:])
        times = [t[(t>=73.) & (light>tail*q)][0] for q in [.1,.5,.9]]
        print('10/50/90%', np.round(times,3), 'last eight', round(tail,3))


if __name__ == '__main__':
    analyze(72.4,74,(560,425,1200,634))
    analyze(72.9,74,(560,350,1180,634))
    analyze(73.23,74,(180,120,1050,610))
