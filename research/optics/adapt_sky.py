"""Upper-sky signal while the camera turns away from the dashboard."""
import numpy as np
from footage import frames
from glasses import clip
from response import linear, grey
from chroma import toe


def sky():
    table = []
    for t,y,_,_ in frames(clip,94.9,95.8,1):
        # Keep a generous distance from both horizon and canopy after
        # the initial head turn. The illumination varies across the sun.
        levels = [np.median(y[86:164,x:x+84]) for x in (480,580,680,780)]
        table.append([t,*levels])
    table = np.array(table)
    u = np.clip((table[:,1:]-16)/219,1.e-4,.9999)
    q = linear(u)
    light = np.sqrt(.25*toe*toe + (grey+toe)*q/(1-q))-.5*toe
    tail = np.median(light[-8:],axis=0)
    ev = np.log2(light/tail)
    for t,levels,values in zip(table[:,0],table[:,1:],ev):
        print(f'{t:8.4f}', *(f'{x:4.0f}' for x in levels),
              *(f'{x:+6.3f}' for x in values), f'{np.median(values):+.3f}')


if __name__ == '__main__':
    sky()
