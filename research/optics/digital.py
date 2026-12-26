"""Measure optical and display trade-offs of causal global shadow gains."""
from pathlib import Path
import numpy as np
from PIL import Image
from chroma import transform
from photometry import input_data, weights, areas
from response import grey, srgb
from range import moments, limit, diffuse


def gain(rgb, strength, pivot, soft=2., stop=9.):
    y = (rgb@weights)/grey
    ratio = (2**pivot/np.maximum(y,2.**(-stop)))[...,None]
    return np.maximum(1,ratio)**strength if not soft else (1+ratio**soft)**(strength/soft)


def controls(levels, pivot, middle=-2/3, black=.02):
    d,m,b = levels
    # Limit how far the broad shadows may fall, and how much the central
    # body of the histogram may be biased by competing highlights.
    ceiling = min(0,b-limit)
    target = np.log2(black/diffuse)
    darkest = (target - d) / max(pivot-d,.01)
    key = (middle - m) / max(pivot-m,.01)
    return np.clip(max(darkest,key),0.,2./3.)


def render(rgb, k, pivot, soft=2):
    return 255*srgb(transform(rgb*gain(rgb,k,pivot,soft),'top80'))


def report(base):
    view = Path(base).name.split('-')[0]
    raw, g, _ = input_data(base)
    x = raw[::7,::7].astype(float)*g
    l = moments(x)
    filename = {'olden':'1000154371.jpg','vatn':'1000154367.jpg','bank':'1000154368.jpg',
                'tafjord':'1000154368.jpg'}.get(view)
    rois = []
    levels = []
    if filename:
        photo = np.array(Image.open(next(Path('.codex-attachments').glob('**/'+filename))))[:,:,:3]
        for n,(_,tag,a,b,w,h) in enumerate(areas):
            if tag!=('bank' if view=='tafjord' else view) or tag=='olden' and n>=16:
                continue
            rgb = raw[b:b+h:5,a:a+w:5].astype(float)*g
            ref = photo[b:b+h:5,a:a+w:5].mean(axis=(0,1))
            rois.append((n,rgb,ref))
    if view=='level':
        for name,a,b,w,h in [('sky',526,100,150,78),('gauge',572,556,123,73),
                             ('shroud',556,496,161,53),('post',297,154,40,59)]:
            levels.append(raw[b:b+h:2,a:a+w:2].astype(float)*g)
    print(view, 'levels',np.round(l,3))
    for pivot in [None,0.,.5,1.,limit/2,1.5,2.,limit]:
        if pivot is None:
            pivot,k = -1.,0
        else:
            k = controls(l,pivot)
        y = 16+219/255*(render(x,k,pivot)@weights)
        summary = np.percentile(y,[1,5,50,95,99])
        err = [np.abs(render(rgb,k,pivot).mean((0,1))-ref) for n,rgb,ref in rois]
        print(f'{pivot:6.3f} {k:.3f}', summary.round(1), f'MAE {np.mean(err):.1f}' if err else '',
              *(render(r,k,pivot).mean((0,1)).round().astype(int) for r in levels))


if __name__ == '__main__':
    import sys
    for name in sys.argv[1:]:
        report(name)
