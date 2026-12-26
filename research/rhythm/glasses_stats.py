"""Numerical audit of the Grumman reference and the actual pilot filter."""
from io import StringIO
from pathlib import Path
import subprocess
import sys
import cv2 as cv
import numpy as np
from scipy.interpolate import CubicSpline
from scipy.signal import butter, sosfiltfilt
from glasses import fps, out


def rms(a):
    return np.sqrt(np.mean(a*a, axis=0))


def high(a, fc):
    # Each edge discards half a second, matching the earlier DVIDS tests.
    sos = butter(3, fc, btype='high', fs=fps, output='sos')
    return sosfiltfilt(sos, a, axis=0)[15:-15]


def report_cuts():
    cols = np.concatenate([np.loadtxt(f, delimiter=',') for f in sorted(out.glob('cuts-*.csv'))])
    assert np.array_equal(cols[:, 0], np.arange(1, 5832))
    flow = np.concatenate([np.load(f) for f in sorted(out.glob('flow-*.npy'))])
    ix = np.searchsorted(flow[:, 0], np.arange(1, 5833))
    transforms = np.full((len(cols), 5), np.nan)
    for j in np.flatnonzero(cols[:, 5] >= 5):
        points = flow[ix[j]:ix[j+1], 1:]
        src = points[:, :2] - [640., 360.]
        dst = points[:, 2:] - [640., 360.]
        m, inliers = cv.estimateAffinePartial2D(src, dst, ransacReprojThreshold=2.)
        if m is not None:
            transforms[j] = [*m[:, 2], np.degrees(np.arctan2(m[1, 0], m[0, 0])),
                             np.linalg.norm(m[:, 0]), inliers.mean()]
    ok = (cols[:, 5] >= 20) & (transforms[:, 4] > .60)
    valid = ok[1:-1] & ok[:-2] & ok[2:]
    delta = transforms[1:-1, :2] - (transforms[:-2, :2]+transforms[2:, :2])*.5
    print('frame breaks, Y mean abs diff, retained/attempted, x,y,roll,scale,inlier fraction')
    for sec in [8, 20, 27, 39, 62, 74, 94, 102, 118, 178]:
        j = sec * fps - 1
        print(sec, '%.2f %d/%d' % tuple(cols[j, [2, 5, 4]]), transforms[j].round(4))
        if valid[j-1]:
            print(' excess x,y motion', delta[j-1].round(3))
    independent = valid & (np.abs(cols[1:-1, 0] - 102*fps) > 1)
    independent &= np.abs(cols[1:-1, 0] - 118*fps) > 1
    print('three-step fits', valid.sum(), 'other max abs y residual',
          round(np.abs(delta[independent, 1]).max(), 3))
    for a,b in [(8, 17), (51, 61), (118, 131.8), (137.4, 149)]:
        k = (cols[:, 0] > a*fps) & (cols[:, 0] < b*fps) & (cols[:, 5] >= 20)
        print('flow speed px/s', a, b, k.sum(), np.percentile(cols[k, 6]*fps, [50, 95]).round(2))


def report_panel():
    p = np.loadtxt(out / 'panel.csv', delimiter=',').reshape((-1, 10, 5))
    valid = p[:, :, 4].min(axis=0) >= .80
    tracks = p[:, valid, 2:4]
    print('panel retained', valid.sum(), 'common span x,y', np.ptp(tracks.mean(axis=1),axis=0).round(2))
    for f in [1, 5]:
        y = high(tracks, f)
        print('panel >', f, 'Hz RMS x,y', rms(y.mean(axis=1)).round(4),
              'feature spread', rms(y.std(axis=1)).round(4))


def pitch_challenge(binary, screw, horizon, focal, center):
    # A pitch-only proxy at infinity, ignoring translation, roll, terrain and
    # lens distortion. Retain the source time base. Additional measured axes
    # and FOV / principal-point variants are tested separately below.
    angle = np.arctan((horizon-center)/focal) - np.arctan((screw-center)/focal)
    per_tick = np.arange((len(angle)-1) * 8 + 1)
    rate = CubicSpline(np.arange(len(angle)) / fps, angle)(per_tick/240., 1)
    buf = StringIO()
    np.savetxt(buf, np.column_stack([per_tick, rate]), fmt='%d %.12g')
    native = subprocess.run([binary, '--pitch'], input=buf.getvalue(), capture_output=True,
                            text=True, check=True)
    offsets = np.loadtxt(StringIO(native.stdout))
    rigid = np.tan(angle-angle.mean()) * focal
    filtered = np.tan(angle[:, None]-angle.mean()+offsets) * focal
    return np.column_stack([rigid, filtered])


def report_runway(binary):
    data = np.loadtxt(out / 'track-118.csv', delimiter=',')
    i,x1,y1,r1,x2,y2,r2,x3,y3,r3,h,v,n,sd,h1,v1,n1,sd1,h2,v2,n2,sd2 = data.T
    assert np.array_equal(i, np.arange(118*fps,149*fps))
    print('skyline min/med/max strips', np.percentile(n, [0,50,100]), 'median residual', np.median(sd))
    print('skyline split p50 p95 max y,roll',
          np.percentile(np.abs(np.stack([h1-h2,v1-v2])), [50,95,100], axis=1).round(4))
    print('accepted pairs', np.isfinite(x1).sum(), 'triples', np.isfinite(x3).sum())
    for a,b in [(118,131.8),(137.4,149)]:
        ok = (i >= round(a*fps)) & (i < round(b*fps))
        c, d = (x1+x2)*.5, (y1+y2)*.5
        slope = np.degrees(np.arctan2(y2-y1, x2-x1))
        series = np.column_stack([c,d,slope,h,v,h1-h2,x2-x1,y2-y1])[ok]
        assert np.isfinite(series).all()
        print('window', a, b, ok.sum(), 'lowest NCC', min(r1[ok].min(),r2[ok].min()))
        print('span x,y,screw angle,horizon y,horizon angle', np.ptp(series[:, :5],axis=0).round(3))
        print('median / p95 speed',
              np.percentile(abs(np.diff(series[:,:5],axis=0))*fps,[50,95],axis=0).round(2))
        for fc in [.5,1,2,5,8]:
            y = high(series, fc)
            print('>',fc,'Hz RMS x,y,screw angle,horizon y,horizon angle,split,dx,dy',
                  rms(y).round(4),'vertical correlation %.3f' % np.corrcoef(y[:,1],y[:,3])[0,1])
        variants = []
        for fov in [58.,68.,78.]:
            focal = 640. / np.tan(np.radians(.5*fov))
            for center in [200.,360.,520.]:
                for screw in [d,y1,y2]:
                    sim = pitch_challenge(binary, screw[ok], h[ok], focal, center)
                    vals = np.array([rms(high(sim,fc)) for fc in [1,2,5]])
                    variants.append(vals)
                    if fov==68 and center==360 and screw is d:
                        print('reference challenge >1,2,5 Hz RMS, rigid/action/pilot', vals.round(4))
        variants = np.array(variants)
        ratios = variants[:,:,2] / variants[:,:,1]
        print('pilot/action min,max, 27 variants', np.stack([ratios.min(axis=0),ratios.max(axis=0)]).round(4))


def report_game():
    data = np.loadtxt(out / 'game.csv', delimiter=',', skiprows=1)
    assert np.isfinite(data).all()
    groups = []
    for route in np.unique(data[:,0]):
        x = data[data[:,0] == route]
        if route < 0:
            for a,b in [(1,14),(16,24),(26,36)]:
                y = x[(x[:,1] >= a*240) & (x[:,1] < b*240)]
                print('manual', a,b,'peak rate,head,shift_mm,total_mm',y[:,2:6].max(axis=0).round(4))
                print('manual horizon RMS rigid/action/pilot >1 Hz',
                      rms(high(y[:,[8,12,16]],1)).round(4))
            continue
        row = list(x[:,2:6].max(axis=0))
        for fc in [1,5]:
            row.extend(rms(high(x[:,[8,12,16,13,17,10,11,14,15]],fc)))
        groups.append(row)
    q = np.percentile(groups,[0,50,100],axis=0).T
    print('neutral route count', len(groups),'min/median/max peak rate,head,shift_mm,total_mm',q[:4].round(4))
    for j,fc in enumerate([1,5]):
        values = q[4+j*9:4+(j+1)*9]
        print('game >',fc,'Hz neutral RMS min/median/max',
              'horizon rigid/action/pilot, roll action/pilot, xy action, xy pilot')
        print(values.round(5))
        x = np.array(groups)[:,4+j*9:4+(j+1)*9]
        print('pilot/action horizon RMS ratios', (x[:,2]/x[:,1]).round(4))


if __name__ == '__main__':
    report_cuts()
    report_panel()
    report_runway(Path(sys.argv[1]) if len(sys.argv) > 1 else Path('build-rhythm/rhythm-glasses'))
    report_game()
