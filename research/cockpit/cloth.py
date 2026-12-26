"""White-furnace integration of a sine-squared Charlie lobe."""
import math


def exact(v):
    # Azimuth integral at fixed incident cosine u divides by v+u.
    # Integrate u*(1-(v+u)/2) / (v+u-u*v) over u in [0,1].
    if v == 0:
        return .75
    if 1-v < .002:
        # Geometric series of 1/(1-(1-v)*(1-u)).
        return sum((1-v)**k * (.5/((k+2)*(k+3))+.5*(1-v)/((k+1)*(k+2)))
                   for k in range(7))
    b = 1-v
    return (1-.5*v+.5*v/b)*(1/b+v*math.log(v)/(b*b))-.25/b


def quadrature(v):
    total = 0.
    m, n = 512, 2048
    azimuth = [math.cos((j+.5)*2*math.pi/n) for j in range(n)]
    for i in range(m):
        u = (i+.5)/m
        a = 1.+u*v
        b = math.sqrt((1-v*v)*(1-u*u))
        c = .5*(v+u)**2
        total += sum(1.-c/(a+b*z) for z in azimuth)*u/(u+v-u*v)
    return total/(m*n)


def fit():
    n = 4
    a = [[0.]*(n+1) for i in range(n)]
    for k in range(2049):
        x = k/2048.
        r = exact(x*x)
        # Match both endpoints exactly. Solve for a low-degree rational in sqrt(v).
        # (0.75 + ax + bx² + cx³)/(1 + dx + ex²) with c from R(1)=1/12.
        q = [x-x**3,x*x-x**3,x**3/12-r*x,x**3/12-r*x*x,r-.75+x**3*2/3]
        for j in range(n):
            for i in range(n+1):
                a[j][i] += q[i]*q[j]
    for j in range(n):
        pivot = a[j][j]
        a[j] = [t/pivot for t in a[j]]
        for k in range(n):
            if k != j:
                d = a[k][j]
                a[k] = [a[k][i]-d*a[j][i] for i in range(n+1)]
    a,b,d,e = [row[-1] for row in a]
    c = (1+d+e)/12-.75-a-b
    return tuple(round(t,6) for t in (a,b,c,d,e))


def check():
    a,b,c,d,e = fit()
    print('coefficients',a,b,c,d,e)
    def approx(v):
        x = math.sqrt(v)
        return (.75+x*(a+x*(b+c*x)))/(1+x*(d+e*x))
    errors = [abs(exact(k/65536.)-approx(k/65536.)) for k in range(65537)]
    print('max fit error',max(errors),'RMS',math.sqrt(sum(q*q for q in errors)/len(errors)))
    for v in (0.,.01,.05,.1,.25,.5,.75,.9,1.):
        q = quadrature(v)
        print(f'{v:.4f} analytic {exact(v):.7f} numerical {q:.7f} fit {approx(v):.7f}')


if __name__ == '__main__':
    check()
