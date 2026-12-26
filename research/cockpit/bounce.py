"""Fit a one-bounce closure on alternating sites, evaluate on unseen sites."""
import csv
import math
import sys

rows = [{k: float(v) for k, v in row.items()} for row in csv.DictReader(open(sys.argv[1]))]
train = rows[::2]
test = rows[1::2]
for name in ('secondSky', 'secondGround'):
    moments = [sum((1.-r['visible'])**2*r['visible']**p for r in train) for p in (0, 1, 2)]
    targets = [sum(r[name]*(1.-r['visible'])*r['visible']**p for r in train) for p in (0, 1)]
    a, b, d = moments
    rhs, other = targets
    det = a*d-b*b
    c0, c1 = (d*rhs-b*other)/det, (a*other-b*rhs)/det
    print(name, 'coefficients', round(c0,6), round(c1,6))
    for model, x, y in (('zero',0,0), ('constant',rhs/a,0), ('linear',c0,c1), ('open',0,other/d)):
        errs = [(1.-r['visible'])*(x+y*r['visible'])-r[name] for r in test]
        print(f'{model:<12s}', 'rms', round(math.sqrt(sum(e*e for e in errs)/len(errs)),7),
              'bias', round(sum(errs)/len(errs),7))
