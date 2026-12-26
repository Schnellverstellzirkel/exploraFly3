"""Evaluate slew-plus-exponential settling against observed transitions."""
import sys
import numpy as np


def residual(distance, rate, width, t):
    budget = np.maximum(0,t)*rate
    straight = np.minimum(budget,max(0.,distance-width))
    return (distance-straight)*np.exp((straight-budget)/width)


def duration(distance, rate, width):
    def time(remaining):
        if remaining>=width:
            return (distance-remaining)/rate
        return (max(0.,distance-width)+width*np.log(min(width,distance)/remaining))/rate
    return time(.1*distance)-time(.9*distance)


def compare(distance,t,remain):
    print('distance',round(distance,3))
    for width in [1.,.5,1/3,.25]:
        for rate in ([2.,2.5,3.,4.] if t[0]<90 else [4.,6.,8.,10.,12.]):
            start = t[0]+np.arange(-.1,.36,.001)
            y = residual(distance,rate,width,t[None,:]-start[:,None])
            errors = np.sqrt(np.mean((y-remain[None,:])**2,axis=1))
            idx = np.argmin(errors)
            print(f'width {width:.3f}, speed {rate:4.1f}, start {start[idx]:6.3f},',
                  f'RMS {errors[idx]:.4f}, 10–90% {duration(distance,rate,width):.3f} s')


def main(tracks,sky):
    rows = []
    selected = False
    for line in open(tracks):
        if 'tracks' in line:
            selected = line.startswith('72.900')
        elif selected and line.startswith(' '):
            rows.append([float(x) for x in line.split()])
    a = np.array(rows)
    d = np.median(a[-8:,3])
    compare(d,a[:,0],d-a[:,3])
    b = np.loadtxt(sky)
    compare(b[0,-1],b[:,0],b[:,-1])


if __name__ == '__main__':
    main(*sys.argv[1:])
