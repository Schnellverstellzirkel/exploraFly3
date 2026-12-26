"""Summarize metric stress-test areas in an EFC2 survey."""
from collections import defaultdict
from pathlib import Path
import struct
import sys
import statistics
data = Path(sys.argv[1]).read_bytes()
magic, count, checksum = struct.unpack_from('<4sII', data)
if magic != b'EFC2' or len(data) != 12 + count*6:
    raise ValueError('Expected EFC2 rows')
bins = defaultdict(list)
for x, y, h, r in struct.iter_unpack('<HHBB', memoryview(data)[12:]):
    k = (x // 1600, y // 1600)
    if max(k) < 40:
        bins[k].append((h/6,r/32))
items = sorted((len(v), k) for k,v in bins.items())
print('Occupied full 100×100 m cells',len(items))
for quantile in (.5,.9,.95,.99,1.):
    n,(x,y) = items[int((len(items)-1)*quantile)]
    h,r = zip(*bins[x,y])
    print(f'p{100*quantile:g} {n} at local ({2850+x*100},{1050+y*100}) · median H {statistics.median(h):.2f} R {statistics.median(r):.2f}')
