"""Export unrepeated crown data for routing, site planning and clearance tests.

Local Olden metres, east, north, height, plan radius, estimated trunk radius.
The largest soil flare in engine/branches.cpp is about .080 R.
"""
from pathlib import Path
import struct
import sys

source = Path(sys.argv[1]).read_bytes()
magic, count, checksum = struct.unpack_from('<4sII', source)
if magic != b'EFC2' or len(source) != 12 + count*6:
    raise ValueError('Expected EFC2 records')

with open(sys.argv[2], 'w', encoding='ascii') as out:
    for x, y, h, r in struct.iter_unpack('<HHBB', memoryview(source)[12:]):
        east, north = 2800+(x+.5)/16, 1000+(y+.5)/16
        out.write(f'{east:.5f}\t{north:.5f}\t{h/6:.6f}\t{r/32:.5f}\t{.085*r/32:.6f}\n')
