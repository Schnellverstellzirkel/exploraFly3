"""Use unaltered stereo engine output. Analysis only, no audio preprocessing."""
import sys
import subprocess
import numpy as np
from scipy import signal
import pyloudnorm as pyln
import mosqito.sq_metrics as sq
fs=48000
meter=pyln.Meter(fs)
def power(x):
    return 10*np.log10(1.e-24+x)
def measure(path, test, rough):
    raw=subprocess.check_output([path,test])
    x=np.frombuffer(raw,dtype="<f4").astype(float).reshape(-1,2)
    assert np.isfinite(x).all()
    peak=power(np.amax(abs(signal.resample_poly(x,4,1,axis=0)))**2)
    y=x[fs:] if test!='flight' else x
    level=meter.integrated_loudness(y)
    f,p=signal.welch(y,fs,nperseg=8192,axis=0)
    p=p.mean(axis=1)*(f[1]-f[0])
    bands=[power(p[(f>=a)&(f<b)].sum()) for a,b in [(25,200),(200,1400),(1400,3200),(3200,13000)]]
    # Compare timbre at equal programme loudness. 0 dBFS RMS = 88 dB SPL
    # here is an analysis convention, not a measurement of a listener.
    ear=y[:fs*2,0]*(2e-5*10**((88-27-level)/20))
    loud,specific,_=sq.loudness_zwst(ear,fs)
    sharp=float(sq.sharpness_din_from_loudness(loud,specific))
    r=float(sq.roughness_ecma(ear.copy(),fs)[0]) if rough else 0
    print('%-10s %6.2f %6.2f   '%(test,level,peak)+' '.join('%6.2f'%v for v in bands)+'   %6.3f %6.3f %6.3f'%(sharp,r,np.corrcoef(y.T)[0,1]),flush=True)
if __name__=='__main__':
    print("sample       LUFS dBTP     25-200   -1k4   -3k2   -13k    sharp  rough    L/R")
    cases = ('idle','cockpit','climb','cut','pull','turn','flight') if '--piston' in sys.argv else (
        'fin','cockpit','cut','bank','brake','speed','flight')
    for test in cases:
        measure(sys.argv[1],test,'--rough' in sys.argv and test!='flight')
