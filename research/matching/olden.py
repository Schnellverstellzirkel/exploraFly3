"""Estimate a pinhole camera in the Oldedalen island. Requires tools/dtm.
Only terrain elevations and manually observed points go into the solver.
All pixels are measured at the supplied 1280 by 786 framing.
"""
from pathlib import Path
import numpy as np
from scipy import ndimage, optimize, spatial

lake = np.array([
    [402,735], [401,711], [409,688], [420,664], [427,643], [427,626],
    [421,612], [403,602], [376,592], [356,578], [375,566], [409,553],
    [448,538], [484,529], [522,523], [555,512], [568,497], [597,482],
    # East shore partially occluded above this point
    [557,319], [579,320], [599,319], [620,319], [637,319], [653,326],
    [673,338], [689,352], [686,361], [705,368], [734,379], [761,398],
    [799,417], [810,426], [789,438], [770,447], [775,459], [783,480],
    [805,488], [836,499], [842,511], [854,528], [869,542], [847,550],
    [840,566], [821,575], [822,590], [808,602], [784,612], [774,631],
    [761,650], [744,661], [715,664], [680,662], [647,662], [615,662],
    [583,665], [557,668], [526,673], [502,678], [467,702], [446,725],
])
ridge = np.array([
    [1,57], [33,63], [62,70], [96,74], [139,74], [179,82], [220,95],
    [258,110], [288,131], [302,136], [318,140], [339,126], [356,114],
    [367,127], [378,135], [404,136], [430,137], [465,140], [491,144],
    [527,149], [565,152], [585,155], [613,157], [647,155], [670,155],
    [693,151], [712,158], [738,163], [769,163], [801,161], [838,156],
    [871,147], [906,139], [930,136], [971,138], [1012,130], [1046,125],
    [1091,123], [1117,124], [1137,113], [1169,108], [1196,110]
])
centre=np.array([640,393])
earth=6371000.

def axes(h,e,b):
    h,e,b=np.radians([h,e,b])
    x=np.array([np.cos(h),-np.sin(h),0.])
    f=np.array([np.sin(h)*np.cos(e),np.cos(h)*np.cos(e),np.sin(e)])
    r=x*np.cos(b)-np.cross(x,f)*np.sin(b)
    return np.column_stack([r,f,np.cross(r,f)])

def shore_points(field):
    # Interpolate zero crossings in just the south arm.
    ix,iy=2390,1850
    patch=field[iy:iy+625,ix:ix+300]
    all_xy=[]
    for i,j in [(1,0),(0,1)]:
        a,b=patch[:-1,:-1],patch[j:j-1 or None,i:i-1 or None]
        m=(a>0)!=(b>0)
        y,x=np.nonzero(m)
        t=a[m]/(a[m]-b[m])
        all_xy.append(np.column_stack([ix+x+t*i,iy+y+t*j]))
    xy=(np.concatenate(all_xy)-2048)*10
    return xy[xy[:,1]<4130]

def project(q,xy):
    r=xy-q[:2]
    h=-q[2]-(r*r).sum(1)/2/earth
    p=np.column_stack([r,h])@axes(*q[3:6])
    return p[:,[0,2]]*np.array([q[6],-q[6]])/p[:,[1]]+centre

def skyline_error(q,field,points):
    # Evaluate the angular misses at the observed rays, not at a fixed
    # compass bearing. This includes the effect of image roll.
    r=axes(*q[3:6])
    v=np.column_stack((points[:,0]-centre[0],np.full(len(points),q[6]),centre[1]-points[:,1]))@r.T
    v/=np.linalg.norm(v[:,:2],axis=1,keepdims=True)
    dist=np.arange(370,23700,15.)
    x=q[0]+v[:,0,None]*dist
    y=q[1]+v[:,1,None]*dist
    elev=ndimage.map_coordinates(field,(y*.1+2048,x*.1+2048),order=1,cval=-112.)
    miss=np.max((elev-q[2]-dist**2/(2*earth))/dist,axis=1)-v[:,2]
    return -miss*q[6]/(v@r[:,1])

def fit():
    path=Path('.cache/geology/olden.r16')
    field=np.fromfile(path,dtype='<u2').reshape((4096,4096))/16.-128
    shore=shore_points(field)
    def residual(q):
        tree=spatial.cKDTree(project(q,shore))
        return np.r_[tree.query(lake)[0],skyline_error(q,field,ridge)]
    def report(q):
        err=residual(q)
        print('eye, heading, pitch, bank, focal px',np.round(q,4))
        print('vfov',np.degrees(2*np.arctan(393./q[-1])))
        for name,e in [('shore',err[:len(lake)]),('ridge',err[len(lake):])]:
            print(name,'median, p90, max',np.round(np.percentile(abs(e),[50,90,100]),2))
    q=np.array([4941.91,5460.48,956,184.22,-12.89,.382,848.05])
    report(q)
    q[5]=-2
    solution=optimize.least_squares(residual,q,x_scale='jac',loss='soft_l1',f_scale=3.)
    report(solution.x)

if __name__=='__main__':
    fit()
