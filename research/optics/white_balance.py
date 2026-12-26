"""Numerical comparison of ambient-aware white balance candidates."""
from pathlib import Path
import numpy as np
from PIL import Image
from chroma import adaptive,sensor,grey
from response import srgb
from photometry import survey_size, input_data, weights, areas, names, compression


def source(base):
    meta = {}
    for line in Path(base+'.log').read_text().splitlines():
        bits = line.split()
        if bits[0] in ('sun','ambient','direct'):
            meta[bits[0]] = np.array(bits[1:4],dtype=float)
    return np.pi*meta['ambient'],meta['direct']*max(0,meta['sun'][2])


def normalize(x):
    return x/(x@weights)


def ratios(x):
    return np.log2(x[[0,2]]/x[1])


def adaptation(s,b,gain):
    d=s+b
    response = grey*20/gain
    theta = np.clip((response-s@weights)/max(1.e-6,b@weights),0,1)
    w=s+theta*b
    return normalize(d)/normalize(w), (sensor@normalize(d))/(sensor@normalize(w)),theta


def report(base):
    view = Path(base).name.split('-')[0]
    k = compression(base)
    raw, gain, _ = input_data(base)
    s,b = source(base)
    c,cc,t = adaptation(s,b,gain)
    print(f'{view:<11}', 'comp', round(k,3),'theta',round(t,3), 'incident',normalize(s+b).round(2),
          'sky',normalize(s).round(2),'W corr',ratios(c).round(3),'sensor',ratios(cc).round(3))
    def stats(x, y, w, h):
        r = raw[y:y+h,x:x+w].astype(float)*gain
        result=[]
        for measured in (r,r*c,r*c**(k*.5),r*c**k,(r@sensor.T*cc**(k*.5))@np.linalg.inv(sensor).T):
            out = 255*srgb(adaptive(measured,k))
            result.append(out.mean((0,1)))
        return np.array(result)
    if view in ('eyelevel','eyelowsun','eyesun'):
        rois = [('sky',638,103,198,54),('coaming',657,456,175,67),('compass',661,534,152,91),('land',1035,373,157,87)]
    elif view in ('eyepanel','eyeshade'):
        rois = [('flight',549,182,363,235),('face',682,193,96,81),('sunlit',955,283,150,117),('footwell',565,467,131,192)]
    else:
        rois = []
    for label,*reg in rois:
        print(f'{label:<9}',*stats(*reg).round().astype(int))
    if view in names:
        ref=np.asarray(Image.open(next(Path('.codex-attachments').glob('**/'+names[view]))))[:,:,:3]
        dif=[]
        for i,(_,tag,x,y,w,h) in enumerate(areas[:survey_size]):
            if tag!=view:continue
            dif.append(stats(x,y,w,h)-ref[y:y+h,x:x+w].mean((0,1)))
        print('photo MAE',np.abs(dif).mean((0,2)).round(2))


if __name__ == '__main__':
    import sys
    for v in sys.argv[1:]: report(v)
