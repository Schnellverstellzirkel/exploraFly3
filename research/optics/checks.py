"""Summarize untouched reference and renderer outputs, plus analytical baselines."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from response import srgb
from photometry import survey_size, input_data, areas, resolve, weights, names, compression
from chroma import transform, toe, adaptive


def percentiles(y):
    return ' '.join(f'{v:5.1f}' for v in np.percentile(y,[1,5,50,95,99]))


def report(base):
    view = Path(base).name.split('-')[0]
    filename = names.get(view)
    strength = compression(base)
    raw, gain, incident = input_data(base)
    output = np.asarray(Image.open(base+'.png'))[:,:,:3]
    display = output@weights
    print(f'{view} gain {gain:.5f} Y′', percentiles(16+219/255*display))
    if not filename: return
    photo = np.asarray(Image.open(next(Path('.codex-attachments').glob('**/'+filename))))[:,:,:3]
    print('Reference Y′',percentiles(16+219/255*(photo@weights)))
    print('id photo       old12       oldAE       new12       newAE       adaptive    actual      luma std photo, oldAE, actual')
    errors = []
    for n,(_,tag,x,y,w,h) in enumerate(areas):
        if tag != view: continue
        rgb = raw[y:y+h, x:x+w].astype(float)
        ref = photo[y:y+h,x:x+w]
        actual = output[y:y+h,x:x+w]
        old = lambda gain: 255*srgb(resolve(rgb*gain,toe,'old'))
        new = lambda gain: 255*srgb(transform(rgb*gain,'top80'))
        digital = 255*srgb(adaptive(rgb*gain,strength))
        shots = [ref, old(12), old(gain), new(12), new(gain), digital, actual]
        means = np.array([v.mean((0,1)) for v in shots])
        show = lambda v: ' '.join(f'{u:>3.0f}' for u in v)
        print(f'{n:2d}',*(show(v) for v in means),
              *(f'{(shots[k]@weights).std():5.1f}' for k in [0,2,-1]))
        if n>=survey_size and tag=='olden':
            print('   mean raw * 1000', (rgb.mean((0,1))*1000).round(3))
        else:
            errors.append(np.abs(means[1:]-means[0]))
    print('Mean absolute RGB error of regional means', np.mean(errors,axis=(0,2)).round(2))


if __name__ == '__main__':
    for name in sys.argv[1:]:
        report(name)
