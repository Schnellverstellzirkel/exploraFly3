"""Static fasteners and distant skyline of the Grumman reference on approach."""
import sys
import cv2 as cv
import numpy as np
from glasses import luma, fps, out


def patch(img, x, y, radius):
    return img[y-radius:y+radius+1, x-radius:x+radius+1].copy()


def subpixel(ncc, x, y):
    """Parabolic peak interpolation with a bounded subpixel correction."""
    def delta(j, k):
        a, b, c = ncc[y-k, x-j], ncc[y, x], ncc[y+k, x+j]
        return .5 * (c - a) / max(1e-6, 2 * b - a - c)
    if 0 < x < ncc.shape[1]-1 and 0 < y < ncc.shape[0]-1:
        return x + delta(1, 0), y + delta(0, 1)
    return float(x), float(y)


def fasteners(img, template):
    """Find two or three separate screws in the windshield bow, fixed template."""
    roi = img[:285, 365:1160]
    ncc = cv.matchTemplate(roi, template, cv.TM_CCOEFF_NORMED)
    is_peak = (ncc == cv.dilate(ncc, np.ones((17, 17), np.uint8))) & (ncc >= .70)
    rows, cols = np.nonzero(is_peak)
    r = template.shape[0] // 2
    pts = np.array([[x+365+r, y+r, v] for (x, y), v in zip(
        (subpixel(ncc, x, y) for x, y in zip(cols, rows)), ncc[rows, cols])])
    score = 0.
    best = [np.nan] * 9
    for a in pts:
        dif = pts[:, :2] - a[:2]
        neighbors = pts[(dif[:, 0] > 94) & (dif[:, 0] < 180) &
                        (dif[:, 1] > -76) & (dif[:, 1] < 10)]
        for b in neighbors:
            if a[2] + b[2] > score:
                score = a[2] + b[2]
                best = [*a, *b, np.nan, np.nan, np.nan]
            d = pts[:, :2] - 2 * b[:2] + a[:2]
            third = pts[(abs(d[:, 0]) < 22) & (abs(d[:, 1]-9) < 14)]
            for c in third:
                if a[2] + b[2] + c[2] > score:
                    score = a[2] + b[2] + c[2]
                    best = [*a, *b, *c]
    return best


def horizon(img):
    """Dominant downward step using only the land / sky region."""
    x0, x1, y0, y1 = 375, 1111, 160, 620
    # Horizontal pooling retains enough columns for two disjoint fits.
    b = cv.resize(img[y0:y1, x0:x1], ((x1-x0)//8, y1-y0), interpolation=cv.INTER_AREA)
    b = cv.GaussianBlur(b.astype(np.float32), (1, 13), 2)
    d = .5 * (b[:-2] - b[2:])
    # Emphasize strong, well-separated edges with brighter sky above.
    candidate = (d == cv.dilate(d, np.ones((17, 1), np.uint8))) & (d > 1.15)
    candidate[:5], candidate[-5:] = False, False
    row, col = np.nonzero(candidate)
    v = d[row, col]
    good = b[row-4, col] > 135
    row, col, v = row[good], col[good], v[good]
    offset = .5 * (d[row+1, col]-d[row-1, col]) / np.maximum(
        1e-6, 2*v - d[row+1, col] - d[row-1, col])
    x = x0+col*8+3.5 - 640.
    y = y0+row+1+offset
    w = np.minimum(v, 3.5)
    slopes = np.arange(-.23, .241, .01)
    # Vote for a line crossing x = 640.
    idx = np.clip(np.rint(y[None, :] - slopes[:, None] * x[None, :]).astype(int), 0, 719)
    votes = np.bincount((idx + 720*np.arange(len(slopes))[:, None]).ravel(),
                        np.broadcast_to(w, idx.shape).ravel(), 720*len(slopes))
    votes = cv.boxFilter(votes.reshape(-1, 720), -1, (11, 1), normalize=False)
    m, c = np.unravel_index(votes.argmax(), votes.shape)
    slope = slopes[m]

    def fit(subset):
        a, b = slope, c
        for radius in [10., 7., 6., 6.]:
            err = y - a*x - b
            sel = subset & (abs(err) < radius)
            if np.count_nonzero(sel) < 6:
                return [np.nan, np.nan, 0., np.nan]
            u, v = x[sel], y[sel]
            t = w[sel] * (1-(err[sel]/radius)**2)**2
            t /= max(1e-6, t.sum())
            mu, mv = u @ t, v @ t
            a = (u-mu) @ ((v-mv)*t) / max(1e-5, (u-mu) @ ((u-mu)*t))
            b = mv - a*mu
        return [b, np.degrees(np.arctan(a)), len(u), np.std(v - a*u)]

    return sum([fit(mask) for mask in [col >= 0, ((col//3)%2)==0, ((col//3)%2)==1]], [])


def track(start, stop):
    ref = list(luma(124*fps, 124*fps+1))[0][1]
    tmpl = patch(ref, 605, 88, 12)
    rows = []
    for i, img in luma(start*fps, stop*fps):
        rows.append([i, *fasteners(img, tmpl), *horizon(img)])
    np.savetxt(out / f'track-{start}.csv', rows, fmt='%.5f', delimiter=',',
               header='frame,x1,y1,r1,x2,y2,r2,x3,y3,r3,h,v,n,sd,h1,v1,n1,sd1,h2,v2,n2,sd2')


if __name__ == '__main__':
    track(int(sys.argv[1]), int(sys.argv[2]))
