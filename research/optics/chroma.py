"""Evaluate output colour handling without producing or modifying images."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from response import grey, response, srgb
from photometry import input_data, areas, resolve, weights

# Inverse of the daylight profile from the public GoPro GPR SDK.
sensor = np.array([[.6787649647203687,.17227515517918726,.148959880100444],
                   [.13815996874275235,.6914825814910407,.17035744976620698],
                   [.06171542550135721,.23290160256551573,.7053829719331272]])
screen = np.linalg.inv(sensor)
toe = .0335
modes = ['per','ends','gpr','secant','secant-flat','secant-clip','blend80','top80']


def gain(y, strength):
    return (1 + (18/np.pi)/((np.maximum(y,0)/grey)**2+1./512**2))**(.5*strength)


def adaptive(rgb, strength):
    if strength:
        rgb = rgb*gain(rgb@weights,strength)[...,None]
    return transform(rgb,'top80')


def transform(rgb, mode):
    if mode in ('per','old','ends','slope'):
        return resolve(rgb, toe, mode)
    raw = rgb@sensor.T
    if mode=='gpr':
        out = response(np.maximum(raw,0),toe)@screen.T
    else:
        lo = raw.min(-1, keepdims=True)
        a = np.maximum(0,lo)
        b = np.maximum(0,raw.max(-1, keepdims=True))
        c = grey+toe
        y = a*(a+toe)
        slope = c*(a+b+toe)/((y+c)*(b*(b+toe)+c))
        slope *= b / np.maximum(b+np.maximum(0,-lo),1e-14)
        out = y/(y+c) + (rgb-lo)*slope
        if mode.startswith(('blend','gain','top','mix')):
            pivot = (rgb @ weights)[..., None]
            if mode.startswith('top'):
                pivot = b
            elif mode.startswith('mix'):
                pivot = .5*(a+b)
            avg = y/(y+c) + (pivot-lo)*slope
            neutral = avg / np.maximum(pivot,1e-12)
            if mode.startswith('gain'):
                limit = neutral*float(mode[4:])/100
            else:
                alpha = float(mode[5:] if mode.startswith('blend') else mode[3:])/100
                limit = slope+alpha*(neutral-slope)
            slope = np.clip(limit,0,slope)
            out = avg + (rgb-pivot)*slope
    if mode=='secant-clip':
        return np.clip(out,0,1)
    foot = np.minimum(out.min(-1, keepdims=True),0)
    peak = np.maximum(out.max(-1, keepdims=True),1)
    if mode=='secant-flat':
        # Intersect the ray from its neutral mean with the display cube.
        avg = np.clip(out.mean(-1,keepdims=True),1e-12,1-1e-12)
        scale = np.minimum(avg/(avg-foot),(1-avg)/(peak-avg))
        return avg + scale*(out-avg)
    return (out-foot)/(peak-foot)


def probe():
    hue = np.arange(360)
    sector = (hue/60)[:,None]
    pure = np.clip(np.abs(np.mod(sector+np.array([0,4,2]),6)-3)-1,0,1)
    stops = 2.**np.arange(-6., 11., .0625)[:,None,None]
    samples = np.vstack([pure,pure*.5+.5,pure*.1+.9])
    x = samples * grey * stops
    def opponent(rgb):
        return 2*rgb[...,0]-rgb[...,1]-rgb[...,2]+(rgb[...,1]-rgb[...,2])*(3**.5)*1j
    initial = opponent(x)
    for mode in modes:
        out = transform(x, mode)
        mapped = opponent(out)
        direction = np.abs(np.angle(mapped/initial,deg=True))[np.abs(mapped)>.02]
        minimum = out.min()
        maximum = out.max()
        last = out[-1,:360].min()
        drop = np.max(np.maximum(0,-np.diff(out,axis=0)))
        print(mode, 'hue abs p50/p95/max', np.percentile(direction,[50,95,100]).round(4),
              'range',round(minimum,6),round(maximum,6),
              'white min',round(last,6),'max step down', round(drop,6))


def correction(middle, bright):
    """Solve the robust metering objective by bisection, in stops."""
    white = bright-np.log2(.90*250/(np.pi*12.5))
    readings = np.array([0,middle,white])
    lo, hi = readings.min(), readings.max()
    for _ in range(64):
        x = .5*(lo+hi)
        if np.clip(x-readings,-1,1).sum() < 0:
            lo = x
        else:
            hi = x
    return np.clip(.5*(lo+hi),min(0.,middle),max(0.,middle))


def analyze(base):
    view = Path(base).name.split('-')[0]
    raw, gain, illuminant = input_data(base)
    meta = Path(base+'.log').read_text().splitlines()
    initial = float(next(line for line in meta if line.startswith('frame 0 ')).split()[3])
    source = raw[::3,::3].astype(float)
    scene = np.sort(np.log2(np.maximum(1e-7,(source@weights)*initial/grey)),axis=None)
    middle = np.mean(scene[int(.1*len(scene)):int(.90*len(scene))])
    bright = np.mean(scene[int(.96*len(scene)):int(.995*len(scene))])
    limit = bright - np.log2(.8*9.6)
    print(view, 'prior, settled, middle EV, bright EV, guard EV',
          np.round([initial,gain,middle,bright,limit],3))
    filename = {'olden':'1000154371.jpg','vatn':'1000154367.jpg'}.get(view)
    rois = []
    if filename:
        photo = np.asarray(Image.open(next(Path('.codex-attachments').glob('**/'+filename))))[:,:,:3]
        for n,(_,tag,x,y,w,h) in enumerate(areas):
            if tag != view: continue
            rgb = raw[y:y+h:3, x:x+w:3].astype(float)
            ref = photo[y:y+h:3,x:x+w:3].mean(axis=(0,1))
            rois.append((n,rgb,ref))
    modes_ae = {'initial':0, 'captured':0, 'oldctrl':middle/3, 'two':middle*2/3,
                'full':middle, 'robust':correction(middle,bright)}
    for control, shift in modes_ae.items():
        factor = initial*2**(-np.clip(max(shift,limit),-3,2))
        if control=='initial': factor = initial
        if control=='oldctrl': factor = initial*2**(-np.clip(max(shift,limit),-2,2))
        if control=='captured': factor = gain
        y = 16+219*(srgb(transform(source*factor,'top80'))@weights)
        p = np.percentile(y,[1,5,50,95,99])
        errors = []
        if rois:
            for mode in modes:
                stats = [255*srgb(transform(rgb*factor,mode)).mean((0,1))-ref
                         for n,rgb,ref in rois if n<16]
                errors.append(np.mean(np.abs(stats)))
        print(f'{control:9} gain {factor:5.2f}', 'Y', np.round(p,1), 'MAE', np.round(errors,1))
    if rois:
        print('Samples at current gain')
        for n,rgb,ref in rois:
            outputs = [255*srgb(transform(rgb*gain,mode)).mean((0,1))
                       for mode in ('gpr','secant','blend80','top80')]
            print(n,*(' '.join(f'{v:3.0f}' for v in m) for m in [ref,*outputs]))


if __name__ == '__main__':
    probe()
    print('Modes',modes)
    for base in sys.argv[1:]:
        analyze(base)
