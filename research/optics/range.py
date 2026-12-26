"""Numerical comparison of dynamic range controls against native source samples."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image
from chroma import transform
from photometry import input_data, weights, areas
from response import grey, srgb

diffuse = np.pi*12.5/250
white = grey*.9/diffuse
limit = np.log2(.9/diffuse)
span = np.log2(.9/.02)


def scale(rgb, k, profile='power'):
    y = np.maximum(white/256,(rgb@weights)[...,None])
    if profile=='power':
        return (white/y)**k
    if profile=='plateau':
        return (white/np.minimum(white,y))**k
    if profile=='soft':
        # Two-stop shoulder toward a constant gain.
        return (white/y + .5)**k / (1.5**k)
    raise ValueError(profile)


def develop(rgb, k=0, profile='power'):
    return 255*srgb(transform(rgb*scale(rgb,k,profile),'top80'))


def moments(rgb):
    yy = np.sort(np.log2(np.maximum(1e-8,rgb@weights)/grey),axis=None)
    def mean(a,b):
        return np.mean(yy[int(len(yy)*a):int(len(yy)*b)])
    return np.array([mean(.005,.04),mean(.10,.90),mean(.96,.995)])


def controls(rgb):
    d,m,b = moments(rgb)
    key = 1.-min(1.,limit/max(.01,b-m))
    dynamic = 1.-min(1.,span/max(.01,b-d))
    return key,dynamic,max(key,dynamic)


def compare(base):
    view = Path(base).name.split('-')[0]
    raw, gain, _ = input_data(base)
    x = raw[::4,::4].astype(float)*gain
    key,dynamic,k = controls(x)
    print(view, 'levels',np.round(moments(x),3),'compression',np.round([key,dynamic,k],3))
    filename = {'olden':'1000154371.jpg','vatn':'1000154367.jpg','bank':'1000154368.jpg',
                'tafjord':'1000154368.jpg'}.get(view)
    rois = []
    if filename:
        photo = np.array(Image.open(next(Path('.codex-attachments').glob('**/'+filename))))[:,:,:3]
        for n,(_,tag,a,b,w,h) in enumerate(areas):
            if tag!=('bank' if view=='tafjord' else view) or tag=='olden' and n>=16:
                continue
            rgb = raw[b:b+h:4,a:a+w:4].astype(float)*gain
            ref = photo[b:b+h:4,a:a+w:4].mean(axis=(0,1))
            rois.append((n,rgb,ref))
    for label, amount, mode in [('init',0,'power'),('key',key,'power'),('dyn',dynamic,'power'),
                                ('full',k,'power'),('soft',k,'soft'),('flat',k,'plateau')]:
        y = 16+219/255*(develop(x,amount,mode)@weights)
        summary = np.percentile(y,[1,5,50,95,99])
        err = [np.abs(develop(rgb,amount,mode).mean((0,1))-ref) for n,rgb,ref in rois]
        print(f'{label:5} Y′', summary.round(1), f'MAE {np.mean(err):.1f}' if err else '')
    if view=='level':
        for name,a,b,w,h in [('sky',526,100,150,78),('gauge',572,556,123,73),
                             ('shroud',556,496,161,53),('post',297,154,40,59)]:
            x = raw[b:b+h,a:a+w].astype(float)*gain
            print(name, *(develop(x,v).mean((0,1)).round(1) for v in (0,k)))


if __name__ == '__main__':
    for name in sys.argv[1:]:
        compare(name)
