"""Numerical comparison of scene radiance, source crops and candidate DRTs."""
import json
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from response import srgb, response, grey

weights = np.array([.2126,.7152,.0722])
areas = json.loads(Path('research/matching/areas.json').read_text())
survey_size = len(areas)
areas.extend([['Pasture A','olden',323,682,55,30], ['Pasture B','olden',296,624,34,15]])
areas.extend([['Clear sky','bank',598,163,70,50], ['Overhead cloud','bank',17,280,109,144],
              ['Clouds and blue sky','bank',241,446,216,133]])
names = {'olden':'1000154371.jpg','vatn':'1000154367.jpg',
         'bank':'1000154368.jpg','tafjord':'1000154368.jpg'}


def compression(base):
    rows = Path(base+'.log').read_text().splitlines()
    last = next(row for row in reversed(rows) if row.startswith('frame '))
    return float(last.split()[-1]) if 'compression' in last else 0


def input_data(base):
    meta = {}
    for line in Path(base+'.log').read_text().splitlines():
        bits = line.split()
        if not bits:
            continue
        if bits[0] == 'width':
            w,h = int(bits[1]), int(bits[3])
        if bits[0] in ('sun','ambient','direct'):
            meta[bits[0]] = np.array(bits[1:4],dtype=float)
        if bits[0] == 'frame':
            gain = float(bits[3])
    if len(meta) != 3:
        raise ValueError(f'Incomplete photometry output for {base}')
    raw = np.memmap(base+'.f32', np.float32, 'r', shape=(h,w,4))
    incident = np.pi*meta['ambient']+meta['direct']*max(0,meta['sun'][2])
    return raw[...,:3], gain, incident/(incident@weights)


def resolve(v, toe, mode):
    if mode=='old':
        x = np.maximum(0,v)
        return x/(1+x)
    if mode=='per':
        return response(np.maximum(0,v),toe)
    l0 = v.min(axis=-1,keepdims=True)
    l = np.maximum(l0,0)
    h = np.maximum(v.max(axis=-1,keepdims=True),0)
    if mode=='ends':
        d = (h-l)/np.maximum(h-l0,1e-14)
        k = (grey+toe)*(l+h+toe)/((l*(l+toe)+grey+toe)*(h*(h+toe)+grey+toe))
        return response(l,toe)+(v-l0)*k*d
    y = np.maximum(0, (v@weights)[...,None])
    result = response(y,toe)
    delta = v-y
    slope = (grey+toe)*(2*y+toe)/(y*(y+toe)+grey+toe)**2
    if mode=='slope':
        scale = np.minimum(slope, np.minimum(result/np.maximum(y-l0,1e-12),(1-result)/np.maximum(h-y,1e-12)))
    elif mode=='limits':
        def secant(t):
            return (grey+toe)*(y+t+toe)/((y*(y+toe)+grey+toe)*(t*(t+toe)+grey+toe))
        low = secant(l)*np.where(l0<0, y/np.maximum(y-l0,1e-12),1)
        scale = np.minimum(low,secant(h))
    else:
        raise ValueError(mode)
    return result+delta*scale


def report(view, base, toe):
    filename = {'olden':'1000154371.jpg','vatn':'1000154367.jpg'}.get(view)
    raw, gain, illuminant = input_data(base)
    print(f'{view} auto gain {gain:.3f}, incident RGB {illuminant.round(3)}')
    if filename:
        photo = np.asarray(Image.open(next(Path('.codex-attachments').glob('**/'+filename))))[:,:,:3]
        errors = []
        print('id photo       old12       oldAE       per12       ends12      endsAE      slopeAE     limitsAE    endAWB')
        for n,(_,tag,x,y,w,h) in enumerate(areas):
            if tag != view: continue
            rgb = raw[y:y+h, x:x+w].astype(float)
            ref = photo[y:y+h,x:x+w].mean(axis=(0,1))
            candidates = [('old',12),('old',gain),('per',12),('ends',12),('ends',gain),('slope',gain),('limits',gain),('ends',gain/illuminant)]
            means = np.array([255*srgb(resolve(rgb*exp,toe,mode)).mean((0,1)) for mode,exp in candidates])
            show = lambda v: ' '.join(f'{u:>3.0f}' for u in v)
            print(f'{n:2d}',show(ref),*(show(v) for v in means))
            if n>=16:
                print('   mean raw * 1000', (rgb.mean((0,1))*1000).round(3))
            else:
                errors.append(np.abs(means-ref))
        print('RGB mean abs error', np.mean(errors,axis=(0,2)).round(2))
    print('Global code       p1    p5  p50  p95  p99  low% high%')
    for mode in ('old','per','ends','slope','limits'):
        source = raw[::2,::2].astype(float)*gain
        out = srgb(resolve(source,toe,mode))
        y = 16 + 219*(out@weights)
        print(f'{mode:9s}',*(f'{q:5.1f}' for q in np.percentile(y,[1,5,50,95,99])),f'{np.mean(y<16.5)*100:.2f} {np.mean(y>234.5)*100:.2f}')


if __name__ == '__main__':
    toe = float(sys.argv[1])
    for name in sys.argv[2:]:
        report(Path(name).name.split('-')[0],name,toe)
