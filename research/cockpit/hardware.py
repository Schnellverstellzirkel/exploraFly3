"""Measure geometry and local contrast directly on source samples. No image output."""
import argparse
import numpy as np
from PIL import Image


def source(path):
    with Image.open(path) as image:
        pixels = np.asarray(image)
        assert not pixels.flags.writeable
        return np.mean(pixels[:, :, :3], axis=2)


def knurl(a, centre, radii, contour):
    # Evaluate the dominant cycles per turn in each quadrant of the front
    # ring. Source is a perspective projection, not an orthographic plan.
    ry, rx = np.indices(a.shape)
    x, y = (rx-centre[0])/radii[0], (centre[1]-ry)/radii[1]
    radius, angle = np.hypot(x, y), np.arctan2(x, y)
    print("local knurl pitch in cycles per turn, clockwise from twelve")
    for start in range(-45, 315, 90):
        t = (angle-np.deg2rad(start)) % (np.pi*2)
        mask = (t<np.pi*.5) & (radius>contour[0]) & (radius<contour[1])
        bins = np.minimum((t[mask]*2048/np.pi).astype(int),1023)
        mass = np.bincount(bins,minlength=1024)
        signal = np.bincount(bins,weights=a[mask],minlength=1024)/np.maximum(mass,1)
        if np.any(mass==0):
            signal = np.interp(np.arange(1024), np.flatnonzero(mass), signal[mass>0])
        amplitude = abs(np.fft.rfft(np.hanning(1024)*(signal-np.mean(signal)), 16384))
        peaks = np.argmax(amplitude[400:840])+400
        print("centre angle %3d, %.3f cycles, %.1f%%" %
              ((start+45)%360, peaks/4, 400*amplitude[peaks]/(np.mean(signal)*1024)))


def contrast(a,centre,radii):
    # Robust pairwise highpass, omitting neither print nor reflections.
    # Restrict to off-axis sectors between the tips and the centre spindle.
    y,x=np.indices(a.shape)
    u,v=(x-centre[0])/radii[0],(centre[1]-y)/radii[1]
    radius=np.hypot(u,v)
    for lower,upper in [(0.23,.46),(.57,.742),(.76,.815),(.84,.90)]:
        print("card annulus %.3f to %.3f" % (lower,upper),end=" ")
        r=(radius>lower)&(radius<upper)
        for size in [.004,.01,.023,.04]:
            step=max(1,int(round(radii[0]*size)))
            pairs=r[:,step:] & r[:,:-step]
            diff=abs(a[:,step:]-a[:,:-step])/(1+a[:,step:]+a[:,:-step])
            print("%.4f" % np.median(diff[pairs]),end=" ")
        print()


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("asi")
    parser.add_argument("frames",nargs="*")
    args=parser.parse_args()
    a=source(args.asi)
    knurl(a,(712,779),(656,572),(.965,.989))
    contrast(a,(710,761),(565,464))
    for f in args.frames:
        print(f)
        v=source(f)
        knurl(v,(640,356),(312,307),(.94,.989))
        contrast(v,(640,356),(260,256))


if __name__=="__main__":
    main()
