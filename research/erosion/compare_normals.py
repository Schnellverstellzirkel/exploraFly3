"""Read-only numerical comparison of offscreen terrain-normal experiments."""
from pathlib import Path
import json
import sys

import numpy as np
from PIL import Image

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"matching"))
from texture import statistics


def compare(folder,name):
    modes = ("base","direct","local")
    paths = [folder / f"{name}-{mode}.png" for mode in modes]
    if not all(p.is_file() for p in paths):
        return
    frames=[np.asarray(Image.open(p))[...,:3] for p in paths]
    def y(image):
        return np.dot(image,[.2126,.7152,.0722])

    a,b,c = map(y,frames)
    print(name)
    for label,q in (("base to direct",a-b),("direct to cache",b-c),("base to cache",a-c)):
        print(f"{label:15s} changed {np.count_nonzero(q):7d} luma RMS {np.sqrt(np.mean(q*q)):.3f}",
              "p50/95/99/100", np.percentile(abs(q),[50,95,99,100]).round(2))
    print("luma deviation",*[round(float(q.std()),3) for q in (a,b,c)])
    if name not in ("vatn","olden"):
        return
    masks=[np.asarray(Image.open(folder/f"{name}-{mode}-mask.png")) for mode in modes]
    print("class changes",*[np.count_nonzero(np.any(masks[0]!=q,axis=2)) for q in masks[1:]])
    ref = "1000154367.jpg" if name=="vatn" else "1000154371.jpg"
    photo = np.asarray(Image.open(next(Path(".codex-attachments").glob("**/"+ref))))
    assert photo.shape[:2]==a.shape
    print("Registered luma standard deviation / band RMS at 1 px · photo, base, direct, cache")
    for title,region,x,y0,w,h in json.loads(Path("research/matching/areas.json").read_text()):
        if region!=name:
            continue
        area=np.s_[y0:y0+h,x:x+w]
        vals=[]
        for image in (photo,*frames):
            _,s,q=statistics(image[area])
            vals.append(f"{s:5.2f}/{q[0]:4.2f}")
        print(title,"changed",np.count_nonzero(a[area]!=c[area]),*vals)


if __name__=="__main__":
    for directory in sys.argv[1:]:
        print(directory)
        for key in ("near","grass","grazing","far","vatn","olden"):
            compare(Path(directory),key)
