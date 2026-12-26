"""Measure chroma and time response to contrast changes on independent spectra."""
from pathlib import Path
import numpy as np
from PIL import Image
from chroma import adaptive,sensor,grey,gain,transform
from response import srgb
from photometry import survey_size, input_data, weights, areas, names, compression
from charts import patches,lab,errors

chrome=['base','derivative','rational','after','flat']
def saturation(x,k,mode):
    y=np.maximum(0,(x@weights))[...,None]
    g=gain(y,k)
    yy=(y/grey)**2
    P=18/np.pi
    floor=2**-18
    c=1-k*yy/(yy+floor)*(P/(yy+floor+P))
    if mode=='flat':
        c=1-k
    t=c**.8552
    s=3.3892*t/(1+2.3892*t)
    if mode=='rational':
        s=c*(2.3892+1/.8552)/(c*(2.3892+1/.8552-1)+1)
    if mode=='base':
        s=1.
    if mode=='after':
        v=transform(g*x,'top80')
        return v*s+(1-s)*(v@weights)[...,None]
    return transform(g*(x*s+(1-s)*y),'top80')


def report(base):
    view = Path(base).name.split('-')[0]
    k = compression(base)
    raw, sensitivity, _ = input_data(base)
    print(f'{view:<11}', 'comp', round(k,3))
    def stats(x, y, w, h):
        r = raw[y:y+h,x:x+w].astype(float)*sensitivity
        return np.array([(255*srgb(saturation(r,k,m))).mean((0,1)) for m in chrome])
    if view in ('eyelevel','eyelowsun','eyesun'):
        rois = [('sky',638,103,198,54),('coaming',657,456,175,67),('compass',661,534,152,91),('land',1035,373,157,87)]
    elif view in ('eyepanel','eyeshade'):
        rois = [('flight',549,182,363,235),('face',682,193,96,81),('sunlit',955,283,150,117),('footwell',565,467,131,192),('red knob',727,111,19,19)]
    else:
        rois = []
    for label,*reg in rois:
        print(f'{label:<9}',*stats(*reg).round().astype(int))
    if view in names:
        ref=np.asarray(Image.open(next(Path('.codex-attachments').glob('**/'+names[view]))))[:,:,:3]
        dif=[]
        for i,(_,tag,x,y,w,h) in enumerate(areas[:survey_size]):
            if tag!=view:continue
            got=stats(x,y,w,h)
            dif.append(got-ref[y:y+h,x:x+w].mean((0,1)))
        print('photo MAE',np.abs(dif).mean((0,2)).round(2))


def calibrate():
    charts=np.concatenate([q[:18] for _,q in patches()])
    base=charts*grey/(np.pi*12.5/250)
    for k in (0.,.079,.25,.5,2/3):
        print('strength',k)
        for inc in (.005,.01,.05,.1,.25,.5,1.,2.,4.):
            active=base*inc
            ref=lab(charts)[...,1:]
            ds=[]
            for mode in chrome:
                rgb=saturation(active,k,mode)
                ab=lab(rgb)[...,1:]
                ratio=np.linalg.norm(ab,axis=-1).sum()/np.linalg.norm(ref,axis=-1).sum()
                ds.append(f'{100*ratio:5.1f}/{np.linalg.norm(ab-ref,axis=-1).mean():4.1f}')
            print(f'{inc:5.3f}', *ds)


def monotonic():
    sector=np.arange(360)[:,None]/60.
    h=np.clip(np.abs(np.mod(sector+np.array([0,4,2]),6)-3)-1,0,1)
    x=h*grey*2**np.arange(-12.,10.,.0625)[:,None,None]
    for k in (.5,2/3):
        for mode in chrome:
            f=saturation(x,k,mode)
            delta=np.maximum(0,-np.diff(f,axis=0))
            peak=255*np.maximum.accumulate(srgb(f),axis=0)-255*srgb(f)
            print(k,mode,'drop',round(delta.max(),6),'accumulated',round(peak.max(),3))


if __name__ == '__main__':
    import sys
    for v in sys.argv[1:]: report(v)
    calibrate()
    monotonic()
