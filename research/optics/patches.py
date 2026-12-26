"""Signal-only statistics on the Grumman source, using native Y′CbCr samples."""
import numpy as np
from footage import frames
from glasses import clip, source

# Coordinates expressed in the 1024 × 576 review viewport.
areas = {
    19.2: [('sky',840,64,144,70), ('horizon',868,252,100,52),
           ('land',290,412,120,90), ('white cowl',616,447,62,30),
           ('coaming',593,522,79,27), ('seal',175,401,12,25)],
    73+22/30: [('footwell',657,363,116,94),('instrument',331,50,80,75),
                ('instrument',227,206,74,75),('metal',347,421,22,17),
                ('red knob',577,411,16,12),('panel',170,130,258,155)],
    110.1: [('sky',785,30,146,69),('horizon',688,145,204,27),
            ('forest',295,386,162,140),('white cowl',776,406,105,19),
            ('coaming',702,485,53,20),('seal',226,458,22,93),
            ('canopy',93,420,112,81),('sun haze',36,79,90,82)],
}


def statistics(clip,t,regs):
    for timestamp,y,cb,cr in frames(clip,t,t+1/30,1):
        print(f'{clip} {timestamp:.4f}s, mean R′G′B′, mean Y′, 10/50/90%, sigma, RMS horizontal delta')
        for label,x,z,w,h in regs:
            # Align to complete native 2 × 2 chroma footprints.
            xa,za,xb,zb = (np.array([x,z,x+w,z+h])*(y.shape[1]/2048)).round().astype(int)
            Y = y[za*2:zb*2,xa*2:xb*2].astype(float)
            U = cb[za:zb,xa:xb].astype(float)-128
            V = cr[za:zb,xa:xb].astype(float)-128
            h,w = U.shape
            y0 = (Y.reshape(h,2,w,2).transpose(0,2,1,3)-16)/219
            offset = np.stack([1.5748*V,-.187324*U-.468124*V,1.8556*U],axis=2)/224.
            rgb = 255*np.clip(y0[...,None]+offset[:,:,None,None,:],0,1).mean((0,1,2,3))
            rms = np.sqrt(np.mean(np.diff(Y,axis=1)**2))
            print(f'{label:12}',rgb.round(1),f'{Y.mean():5.1f}',np.percentile(Y,[10,50,90]).round(1),
                  f'{Y.std():5.1f} {rms:5.1f}')


if __name__ == '__main__':
    for t,regs in areas.items():
        statistics(clip,t,regs)
        if t<56:
            statistics(source,t,regs)
