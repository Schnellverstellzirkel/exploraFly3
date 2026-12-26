"""Equivalent linear radiance of each photo crop under the virtual camera."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from chroma import sensor, adaptive, grey, toe, gain
from photometry import input_data, areas, names, compression, weights
from response import response, linear


def invert(encoded, strength=0):
    rgb = linear(encoded)
    sensor_rgb = rgb @ sensor.T
    low = np.min(sensor_rgb,axis=-1,keepdims=True)
    high = np.max(sensor_rgb,axis=-1,keepdims=True)
    # A finite inverse exists only for unsaturated, strictly in-gamut colours.
    valid = np.all((rgb > 0) & (rgb < 1),axis=-1)
    target = np.minimum(high,1-1.e-6)
    b = grey + toe
    hi = np.sqrt(.25*toe*toe + b * target/(1-target))-.5*toe
    ratio = (hi+toe)/(hi*(hi+toe)+b)
    left, right = np.zeros_like(hi), hi
    for _ in range(32):
        m = .5*(left+right)
        sensor_low = response(m,toe)
        measured = sensor_low+.8*np.maximum(0,ratio*m-sensor_low)
        left = np.where(measured < low,m,left)
        right = np.where(measured < low,right,m)
    lo = right
    slope = b*(hi+lo+toe)/((hi*(hi+toe)+b)*(lo*(lo+toe)+b))
    slope += .8*np.minimum(0,ratio-slope)
    x = hi+(rgb-high)/slope
    if strength:
        # y times the digital gain is strictly increasing on [0,infinity).
        # Bisection therefore gives a unique inverse even in deep shadow.
        upper = np.maximum(0,x@weights)
        left, right = np.zeros_like(upper), upper
        for _ in range(40):
            m = .5*(left+right)
            smaller = m*gain(m,strength) < upper
            left = np.where(smaller,m,left)
            right = np.where(smaller,right,m)
        x /= gain(right,strength)[...,None]
    out = adaptive(x,strength)
    assert np.abs(out[valid]-rgb[valid]).max(initial=0)<1.e-8
    return x,valid


def report(base):
    view = Path(base).name.split('-')[0]
    filename = names[view]
    strength = compression(base)
    raw, gain, _ = input_data(base)
    photo = np.asarray(Image.open(next(Path('.codex-attachments').glob('**/'+filename))))[:,:,:3]
    print(view, 'gain',round(gain,4),'linear x1000. Virtual camera equivalents, actual, residual')
    for n,(_,tag,x,y,w,h) in enumerate(areas):
        if tag != view: continue
        rgb = raw[y:y+h, x:x+w].astype(float)
        encoded = photo[y:y+h,x:x+w]/255.
        target, valid = invert(encoded,strength)
        want = 1000*target[valid].mean(axis=0)/gain
        have = 1000*rgb[valid].mean(axis=0)
        print(f'{n:2d} valid {100*valid.mean():5.1f}%', *(v.round(3) for v in (want,have,have-want)))


if __name__ == '__main__':
    for name in sys.argv[1:]:
        report(name)
