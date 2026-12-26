"""Match short NVDB pavement widths against the projected Geonorge centreline."""
from collections import defaultdict
import json
from pathlib import Path
import math
import re


class Widths:
    def __init__(self, base: Path):
        self.by_cell = defaultdict(list)
        count = 0
        for page in range(16):
            raw = json.loads((base / f'widths{page}.json').read_text())
            if not raw['objekter']:
                break
            for record in raw['objekter']:
                count += 1
                width = next((p['verdi'] for p in record['egenskaper'] if p['id'] == 9537), None)
                if width is None:
                    continue
                geometry = record['geometri']
                if geometry['srid'] != 5972 or not (1 < width < 18):
                    raise ValueError(f'Unexpected VT838 record {record["id"]}')
                for part in re.findall(r'\(([^()]+)\)', geometry['wkt']):
                    xy = [tuple(map(float, s.split()[:2])) for s in part.split(',')]
                    for (x, y), (u, v) in zip(xy, xy[1:]):
                        length = math.hypot(u-x, v-y)
                        if length < .01:
                            continue
                        entry = x, y, (u-x)/length, (v-y)/length, length, width
                        for i in range(math.floor((min(x,u)-.10)/8), math.ceil((max(x,u)+.10)/8)):
                            for j in range(math.floor((min(y,v)-.10)/8), math.ceil((max(y,v)+.10)/8)):
                                self.by_cell[i,j].append(entry)
        print(f'{count} calculated widths, {len(self.by_cell)} search cells')

    def at(self, x, y, u, v):
        # A width link may end anywhere on a road. Select the one covering
        # the source segment's midpoint, requiring position *and* direction.
        px, py = (x+u)*.5, (y+v)*.5
        dx, dy = u-x, v-y
        required_dot = math.hypot(dx, dy)*.985
        best_d, found = .10**2, None
        for ax, ay, ux, uy, length, width in self.by_cell.get((int(px/8), int(py/8)), ()):
            if abs(dx*ux + dy*uy) < required_dot:
                continue
            rx, ry = px-ax, py-ay
            t = max(0., min(length, rx*ux+ry*uy))
            d = (rx-t*ux)**2 + (ry-t*uy)**2
            if d < best_d:
                best_d, found = d, width
        return found
