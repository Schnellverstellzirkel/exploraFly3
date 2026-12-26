"""Field validation of the understorey transmission approximation.

Plot means use all available below-canopy observations and their actual
timestamps. See README.md for data from Hovi et al. (2024), CC BY 4.0.
"""
import csv
from calendar import isleap
from datetime import datetime
import numpy as np
from scipy.special import expn
from scipy.optimize import least_squares
from model import observations, foliage_spectra, extinction, projected, gap_factors, quadrature
from spectra import path, weights, wl


def by_plot(filename):
    with open(path / filename, encoding='utf-8-sig') as file:
        return {r['plot_ID']: r for r in csv.DictReader(file)}


def sun_cosine(time, latitude, longitude):
    # NOAA General Solar Position Calculations. East longitude positive.
    hr = time.hour + time.minute / 60 + time.second / 3600.
    year = 365 + int(isleap(time.year))
    g = 2*np.pi/year * (time.timetuple().tm_yday - 1 + (hr - 12) / 24)
    eq = 229.18*(.000075 + .001868*np.cos(g) - .032077*np.sin(g)
                 - .014615*np.cos(2*g) - .040849*np.sin(2*g))
    d = (.006918 - .399912*np.cos(g) + .070257*np.sin(g)
         - .006758*np.cos(2*g) + .000907*np.sin(2*g)
         - .002697*np.cos(3*g) + .00148*np.sin(3*g))
    hour_angle = np.deg2rad(15*(hr - time.utcoffset().total_seconds() / 3600)
                            + eq/4 + longitude - 180)
    lat = np.deg2rad(latitude)
    return np.sin(lat)*np.sin(d) + np.cos(lat)*np.cos(d)*np.cos(hour_angle)


def measurements():
    sites = by_plot('overview.csv')
    canopy = by_plot('gap_fraction_PAIeff-per_plot.csv')
    stems = by_plot('forest_inventory-summary.csv')
    incoming = {}
    with open(path / 'spectra_canopy_transmittance.csv', encoding='utf-8-sig') as f:
        rows = csv.reader(f)
        titles = next(rows)
        first = titles.index('wl' + str(int(wl.min())))
        last = first + len(wl)
        assert titles[last-1] == 'wl' + str(int(wl.max()))
        for r in rows:
            name = r[0]
            m = sites[name]
            stamp = datetime.fromisoformat(r[2] + 'T' + r[3] + r[4])
            z = sun_cosine(stamp, float(m['lat']), float(m['lon']))
            sensor = weights @ np.array(r[first:last], dtype=float)
            incoming.setdefault(name, []).append([z, *sensor])

    angles = [10.6857, 23.7424, 38.1405, 52.8325, 66.6278]
    gaps = np.cos(np.deg2rad(angles))
    for name in sorted(canopy):
        c, s = canopy[name], stems[name]
        h = float(c['PAIeff'])
        pine = .01 * float(s['p_PI_SY'])
        decid = .01 * float(s['p_broadleaved'])
        proportions = np.array([1 - pine - decid, pine, decid])
        fractions = np.array([float(c[f'gaps{i}_mean']) for i in range(1, 6)])
        yield name, h, proportions, gaps, fractions, np.array(incoming.get(name, []))


def gap_fit(records):
    # Fit the anisotropy of the measured sky gap fractions to the plots
    # without spectral transmission measurements. The PAI estimator weights
    # each ring by sin(theta)*width. Preserve its normalization exactly.
    mu = records[0][3]
    weights = np.sqrt(1 - mu*mu) * [15, 15, 15, 15, 13]
    weights /= weights.sum()
    data = [(h, areas[2], gaps) for _, h, areas, _, gaps, samples in records
            if not samples.size]
    for n in [2, 4, 8, 16]:
        moment = weights @ (mu**n)

        def loss(params):
            errors = []
            for h, decid, gaps in data:
                k = params[0] * (1-decid) + params[1] * decid
                g = 1 + k*(moment - mu**n)
                errors.extend(np.exp(-.5 * h * g/mu) - gaps)
            return errors

        k = least_squares(loss, [.3, .04]).x
        print('gap model', len(data), 'plots', n, 'moment', moment, 'k', k, 'fit RMS',
              np.mean(np.square(loss(k)))**.5)
        if n == 8:
            assert abs(k - gap_factors[[0,2]]).max() < 1.e-6


def study():
    obs = observations()
    r, t = foliage_spectra(obs)
    rgb = np.stack((r @ weights.T, t @ weights.T), axis=1)
    ext, shift = extinction(rgb)
    # No measured diffuse fraction at these plots. Use the clear-sky fraction
    # at Järvselja and show sensitivity to direct and diffuse endpoints.
    diffuse = obs['diffuse'].mean(axis=0) @ weights.T
    records = list(measurements())
    gap_fit(records)
    m, p = quadrature(128)
    gap_errors, readings, base = [], [], []
    print('Assumed diffuse fractions', diffuse)
    print('plot  PAI  SZA  Y-observed  Y-model  within-plot sigma  locations')
    for name, h, areas, angles, gaps, samples in records:
        if samples.size == 0:
            continue
        k = areas @ gap_factors
        gap_errors.append([np.argmax(areas), *(np.exp(-.5*h*projected(angles,k)/angles) - gaps)])
        base.append(np.exp(-.5 * h / angles) - gaps)
        mu, sensor = samples[:, :1], samples[:, 1:]
        a, b = h * (areas @ ext), h * (areas @ shift)
        sky = (2*m*p) @ np.exp(-(a / m[:,None] + b) * projected(m[:,None], k))
        beam = np.exp(-(a / mu + b) * projected(mu, k)).mean(axis=0)
        estimate = beam + diffuse * (sky - beam)
        iso = np.exp(-a / mu - b).mean(axis=0)*(1-diffuse) + diffuse*2*np.exp(-b)*expn(3,a)
        bare = np.exp(-.5 * h / mu).mean() * (1-diffuse) + diffuse * 2 * expn(3, .5*h)
        readings.append([sensor.mean(axis=0), estimate, beam, sky, iso, bare])
        y = sensor @ [.2126, .7152, .0722]
        print(f'{name:12} {h:5.2f} {np.degrees(np.arccos(mu)).mean():4.1f}'
              f' {y.mean():.4f} {estimate @ [.2126,.7152,.0722]:.4f} {y.std():.4f} {len(y)}')
    group = np.array(gap_errors)
    print('spherical gap RMS', np.mean(np.square(base))**.5)
    for code, label in enumerate(['spruce', 'pine', 'broadleaf', 'all']):
        e = group[group[:,0] == code,1:] if label != 'all' else group[:,1:]
        print('gap errors', label, len(e), 'mean', e.mean(axis=0),
              'RMSE', np.sqrt(np.mean(e**2)))
    estimate = np.array(readings)
    truth = estimate[:,0]
    print('Measured transmission', truth.mean(axis=0))
    y = [.2126,.7152,.0722]
    for label, e in zip(['model', 'direct only', 'sky only', 'isotropic', 'Beer gaps'],
                        estimate.transpose(1,0,2)[1:]):
        print(label, 'RGB mean', e.mean(axis=0), 'RGB RMSE', np.sqrt(np.mean((truth-e)**2)),
              'Y RMSE', np.sqrt(np.mean(((truth-e) @ y)**2)),
              'Y correlation', np.corrcoef(truth @ y, e @ y)[0,1])


if __name__ == '__main__':
    np.set_printoptions(precision=4)
    study()
