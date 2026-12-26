"""Measure real Vulkan surface classification against manually picked landmarks."""
from olden import lake, ridge
from PIL import Image
import numpy as np
from scipy import spatial
import sys

alpine = np.array([
    [372,749],[345,737],[319,716],[310,700],[314,684],[328,669],[353,657],
    [311,652],[294,645],[272,621],[265,603],[283,578],[260,547],[263,520],
    [280,500],[296,484],[320,471],[294,457],[264,435],[259,416],[274,409],
    [264,399],[265,383],[252,368],[225,361],[253,349],[239,339],[210,334],
    [240,321],[226,303],[246,282],[258,263],[286,249],[312,240],[352,233],
    [383,239],[384,257],[398,284],[421,302],[451,317],[476,346],[499,367],
    [544,384],[578,409],[609,423],[618,438],[611,456],[621,473],[642,489],
    [675,504],[716,512],[716,566],[669,582],[658,591],[681,602],[704,614],
    [714,633],
])

def contour(mask,scale):
    points=[]
    for axis in (0,1):
        ii=np.argwhere(np.diff(mask,axis=axis))+.5
        ii[:,axis]+=.5
        points.append(ii[:,::-1])
    return spatial.cKDTree(np.concatenate(points)/scale)

def evaluate(path):
    frame=np.asarray(Image.open(path))
    h,w,_=frame.shape
    scale=w/1280.
    if h==786*scale: items=[(2,'lake',lake),(0,'skyline',ridge)]
    elif h*718==w*1280:
        scale=w/718.
        items=[(2,'alpine',alpine)]
    else: raise ValueError('Unknown framing')
    for index,name,targets in items:
        curve=contour(frame[:,:,index]>0,scale)
        d,_=curve.query(targets)
        print(name,len(targets),'landmarks · median / p90 / max px',
              np.round(np.percentile(d,[50,90,100]),2), 'worst at',targets[d.argmax()])
        if np.percentile(d,90)>(13 if name=="alpine" else 8): raise ValueError('Projection drift')

if __name__=='__main__':evaluate(sys.argv[1])
