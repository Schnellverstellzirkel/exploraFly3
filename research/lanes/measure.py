#!/usr/bin/env python3
"""Check manual bearing marks against the mapped lines. No pose refitting."""
from pathlib import Path
import sys
import numpy as np
from scipy import ndimage

sys.path.append(str(Path(__file__).parents[1] / 'matching'))
from olden import axes


BASE = Path('.cache/lanes')
# Sparse marks in the native untouched photo coordinates, acquired by eye.
# The furthest bank has a separate line on each of its upper and lower ledges.
PASTURE = [(246,734),(273,725),(301,719),(333,724),(353,733),(380,744),(403,751)]
DRIVE = [(11,783),(60,769),(134,752),(176,741),(208,736),(234,730),(255,722),
         (265,704),(277,687),(295,674),(308,663),(324,651),(336,640),(346,628),(349,620)]
UPPER = [(59,561),(183,589),(223,599),(254,611)]
MIDDLE = [(10,668),(70,683),(119,686),(168,695),(221,702),(266,705),(301,705)]
LOWER = [(70,840),(124,851),(190,866),(232,866),(261,861),(297,851),(339,848)]


class Camera:
    def __init__(self, island):
        self.field = np.memmap(f'.cache/geology/{island}.r16', dtype='<u2', mode='r',
                               shape=(4096,4096))
        if island == 'olden':
            self.eye = np.array([5009.4529,5600.4988,985.7964])
            self.axes = axes(184.782,-12.6264,-1.8058)
            self.centre = np.array([640,393])
            fov = 47.392755
        else:
            self.eye = np.array([-6975.78,-5372.67,1597.65])
            self.axes = axes(-2.38783,-33.61715,3.768566)
            self.centre = np.array([359,640])
            fov = 60.87043
        self.f = self.centre[1]/np.tan(np.radians(fov)*.5)

    def project(self, xy):
        dem = ndimage.map_coordinates(self.field, (xy[:,1]*.1+2048, xy[:,0]*.1+2048),
                                      order=1, output=np.float64)/16.-128.
        r = xy-self.eye[:2]
        drop = (r*r).sum(1)/12742000.
        points = np.column_stack([r,dem-self.eye[2]-drop]) @ self.axes
        return (points[:,[0,2]]*np.array([self.f,-self.f])/points[:,[1]]+self.centre,
                points[:,1])


def projected(island, edition, kinds):
    camera = Camera(island)
    data = np.loadtxt(BASE / f'{island}-{edition}.tsv', dtype=str)
    data = data[np.isin(data[:,5], kinds)]
    xy = data[:,:4].astype(float)
    uv, depth = camera.project(xy[:,:2])
    visible = ((depth>40.) & (depth<4500.) &
               np.all((uv>-20)&(uv<2*camera.centre+20), axis=1))
    xy = xy[visible]
    if not len(xy):
        return None
    # Subdivide before projection to follow the same bilinear 10 m terrain.
    parts = np.maximum(1, np.ceil(np.linalg.norm(xy[:,2:]-xy[:,:2], axis=1)/2.).astype(int))
    rows = np.repeat(xy,parts,axis=0)
    den = np.repeat(parts,parts)
    offset = np.repeat(parts.cumsum()-parts,parts)
    t = (np.arange(len(rows))-offset)/den
    v = rows[:,2:] - rows[:,:2]
    a = rows[:,:2] + t[:,None]*v
    b = a + v/den[:,None]
    p, _ = camera.project(a)
    q, _ = camera.project(b)
    v = q-p
    print(island,edition,kinds,'pixel extent',
          np.round(p.min(axis=0)).astype(int),np.round(p.max(axis=0)).astype(int))

    def measure(name, marks):
        residuals = []
        for mark in marks:
            d2 = np.maximum((v*v).sum(1),1e-12)
            u = np.clip(((mark-p)*v).sum(1)/d2,0.,1.)
            foot = p+v*u[:,None]
            err = np.linalg.norm(mark-foot,axis=1)
            residuals.append(err.min())
        print(name,len(marks),'p50 p90 max',
              np.round(np.percentile(residuals,[50,90,100]),2),'pixels',
              np.round(residuals,2))
    return measure


if __name__ == '__main__':
    check = projected('olden','bridge',['highway','paved'])
    check('pasture',PASTURE)
    check('drive',DRIVE[:6])
    check = projected('olden','bridge',['gravel'])
    check('drive',DRIVE[6:])
    projected('fjord','metric',['trail','track'])
    for edition in ('initial','runoff'):
        water = projected('fjord',edition,['stream','creek'])
        for group, marks in [('upper',UPPER),('middle',MIDDLE),('lower',LOWER)]:
            water(group,marks)
