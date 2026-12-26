"""One-parameter luminance detail preservation vs gains and white balance."""
import numpy as np
from adapt import track
from white import changes,observe
from invert import invert
from chroma import sensor
from photometry import weights


def run(begin,end,rect):
    t,rgb = track(begin,end,rect,observe)
    good=(rgb.min((0,2))>15/255)&(rgb.max((0,2))<240/255)
    raw=rgb[:,good]
    y=raw@weights
    base=np.median(raw[:5],axis=0)
    yr=base@weights
    u0=(base[:,2]-yr)/1.8556
    v0=(base[:,0]-yr)/1.5748
    db=base-yr[:,None]
    u=(raw[:,:,2]-y)/1.8556
    v=(raw[:,:,0]-y)/1.5748
    print('Cb Cr median change',np.median(np.stack([u-u0,v-v0],axis=2)[-6:],axis=(0,1))*224)
    obs=changes(invert(raw)[0]@sensor.T)
    print('camera Δ R/G and B/G',np.median(np.median(obs[-6:],axis=0),axis=0).round(3))
    for k in (0.,.25,.5,.75,1.):
        pred=np.clip(y[...,None]+db*(y/yr)[...,None]**k,.001,.999)
        sim=changes(invert(pred)[0]@sensor.T)
        resid=np.median(obs[-6:]-sim[-6:],axis=0)
        er=(raw-pred)*255
        print(f'{k:.2f} Δpred',np.median(np.median(sim[-6:],axis=0),axis=0).round(3),
            'Δresid',np.median(resid,axis=0).round(3),'RMS',np.mean(er**2)**.5,
            'MAE',np.mean(np.abs(er)),'median',np.median(np.abs(er)))
    for lo,hi in [(15,55),(55,75),(75,105),(105,145),(145,240)]:
        use=((yr*255)>lo)&((yr*255)<=hi)
        if use.sum()<3:continue
        print(f'{lo:3}–{hi:3}',use.sum(), 'median Δ Y', 255*np.median((y-yr)[-6:,use]),
              'sensor Δ',np.median(np.median(obs[-6:,use],axis=0),axis=0).round(3))
if __name__ == "__main__":
    for v in [(72.4,74,(560,425,1200,634)),(72.9,74,(560,350,1180,634)),(73.23,74,(180,120,1050,610))]:
        run(*v)
