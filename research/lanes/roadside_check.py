#!/usr/bin/env python3
"""Check all sampled roadside spans independently against nearby tree trunks."""
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
import re


source=Path('engine/lanes_rail.inc').read_text()
rows,recs=source.split('constexpr Run')
stations=np.asarray([list(map(int,p.split(', '))) for p in re.findall(r'    \{([^}]+)\},',rows)],float)
stations[:,:2]=stations[:,:2]/16.+[4848.,3048.]
stations[:,2:4]/=np.linalg.norm(stations[:,2:4],axis=1)[:,None]
samples=[]
for i,j,material in re.findall(r'    \{(\d+), (\d+), Barrier::(\w+)\}',recs):
    for k in range(int(i),int(j)):
        a,b=stations[k:k+2,:2]
        n=int(np.ceil(np.linalg.norm(b-a)/.10))
        samples.extend(np.linspace(a,b,n+1,axis=0))
xy=np.asarray(samples)
trunks=np.loadtxt('.cache/crowns/olden.tsv',usecols=(0,1,4))
distance,indices=cKDTree(trunks[:,:2]).query(xy,k=6)
clearance=np.min(distance-trunks[indices,2],axis=1)-.24
print('Stations',len(stations),'samples',len(xy),'tree clearance min and 0.1%,1%,10%,median',
      np.round(np.percentile(clearance,[0,.1,1,10,50]),3))
print('conflicts',np.sum(clearance<0.),'worst point',xy[clearance.argmin()])
if clearance.min()<0.:
    raise ValueError('Roadside structure too near tree')
