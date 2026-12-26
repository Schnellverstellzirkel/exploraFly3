"""Multiscale numerical comparison of unchanged photo and engine pixels.
No image outputs. Luma uses Rec. 709 weights on the display values.
"""
from pathlib import Path
import numpy as np
from PIL import Image
from scipy import ndimage
import json
import sys

def statistics(image):
    rgb=image[:,:,:3].astype(float)
    y=rgb@np.array([.2126,.7152,.0722])
    last=y
    bands=[]
    for radius in (1,2,4,8,16,32):
        low=ndimage.gaussian_filter(y,radius)
        bands.append(np.sqrt(np.mean((last-low)**2)))
        last=low
    return rgb.mean((0,1)),y.std(),np.array(bands)

def compare(area,path=None):
    spec=json.loads(Path('research/matching/areas.json').read_text())
    name,region,x,y,w,h=spec[area]
    ref={'olden':'1000154371.jpg','vatn':'1000154367.jpg','tafjord':'1000154368.jpg'}[region]
    photo=next(Path('.codex-attachments').glob('**/'+ref),Path('work')/ref)
    render=path or 'work/frames/'+region+'.png'
    print(name, w,h, 'at',x,y)
    print('RGB mean • luma std • residual RMS at 1, 2, 4, 8, 16, 32 pixels')
    for f in (photo,'work/frames/'+region+'-initial.png',render):
        im=np.asarray(Image.open(f))
        mu,s,v=statistics(im[y:y+h,x:x+w])
        print('%s • %.2f • %s   %s'%(mu.round(1),s,v.round(2),Path(f).name))

if __name__=='__main__':compare(int(sys.argv[1]),sys.argv[2] if len(sys.argv)>2 else None)
