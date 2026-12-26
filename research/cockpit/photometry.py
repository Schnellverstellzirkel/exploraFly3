"""Fit instrument luminance from floodlamp measurements excluding masked dials."""
import csv
import math
import sys
import statistics
keys=['brow','shelf','uv']
rows=[row for row in csv.DictReader(open(sys.argv[1])) if int(row['id']) not in {20,26,28}]
weighted=[tuple(float(row[k+'Visible']) for k in keys) for row in rows]
T=.02 * 3.42626
# Fit red and orange contributions separately, allowing dimmer changes.
target=[T*.60,T*.40]
def ls(lhs, rhs):
    return sum(a*b for a,b in zip(lhs,rhs))
b,s,u=zip(*weighted)
i,j,k=ls(b,b),ls(b,s),ls(s,s)
c0,c1=(sum(b)*k-sum(s)*j)/(i*k-j*j),(sum(s)*i-sum(b)*j)/(i*k-j*j)
c2=sum(u)/ls(u,u)
coefficients=(c0*target[0]*math.pi/.76,c1*target[0]*math.pi/.76,c2*target[1])
print('candelas red brow, red rail, UV response',*(round(x,6) for x in coefficients))
def predict(coefficients, values, print_rows=False):
    a,b,c=coefficients
    values=[(a*x+b*y)*.76/math.pi+c*z for (x,y,z) in values]
    print('Luminance cd/m²', *(round(x,6) for x in (min(values),statistics.mean(values),max(values))),
          'rel rms', round(math.sqrt(statistics.mean(((p-T)/T)**2 for p in values)),5))
    if print_rows:
        print(' '.join(f"{r['id']}={v:.4f}" for r,v in zip(rows,values)))
predict(coefficients,weighted)
actual=tuple(float(x) for x in sys.argv[2:5]) if len(sys.argv)>4 else coefficients
predict(actual, weighted, True)
predict(actual,[tuple(float(row[k]) for k in keys) for row in rows])
