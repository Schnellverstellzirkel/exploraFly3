"""Translation of fixed panel features during a relatively quiet aerial shot."""
import cv2 as cv
import numpy as np
from glasses import luma, fps, out
from glasses_track import patch, subpixel


def measure():
    locations = [(320,535), (446,535), (551,478), (684,477), (822,426),
                 (927,421), (1186,445), (545,569), (650,560), (1034,367)]
    first = np.array(locations, float)
    pos = first.copy()
    rows = []
    r = 16
    for i, img in luma(8*fps, 17*fps):
        if i == 8*fps:
            templates = [patch(img,x,y,r) for x,y in locations]
        for j, tmpl in enumerate(templates):
            x0, y0 = np.rint(pos[j]).astype(int) - r - 9
            roi = img[y0:y0+2*r+19, x0:x0+2*r+19]
            ncc = cv.matchTemplate(roi, tmpl, cv.TM_CCOEFF_NORMED)
            _, score, _, (x, y) = cv.minMaxLoc(ncc)
            dx, dy = subpixel(ncc, x, y)
            pos[j] = [x0+r+dx, y0+r+dy]
            rows.append([i, j, *(pos[j] - first[j]), score])
    np.savetxt(out / 'panel.csv', rows, fmt='%.5f', delimiter=',',
               header='frame,index,dx,dy,ncc')


if __name__ == '__main__':
    measure()
