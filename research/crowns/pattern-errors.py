"""Reject malformed stand assets before any page uses their offsets."""
from pathlib import Path
import tempfile
import struct
import subprocess
import sys


def crc(buf):
    v = 0xffffffff
    for b in buf:
        v ^= b
        for _ in range(8):
            v = (v >> 1)^((v & 1)*0x82f63b78)
    return v ^ 0xffffffff


source = Path(sys.argv[1]).resolve()
exe = Path(sys.argv[2]).resolve()
data = bytearray((source/'stands.efp').read_bytes())
with tempfile.TemporaryDirectory(dir='.cache/crowns') as tmp:
    assets = Path(tmp)/'assets'
    assets.mkdir()
    target = assets/'stands.efp'
    for name in ['olden.efh','olden.veg','olden.efc','fjord.efh','fjord.veg','lanes.efl']:
        (assets/name).symlink_to(source/name)

    def verify(buf, text):
        if buf is not None:
            target.write_bytes(buf)
        result = subprocess.run([exe], cwd=tmp, capture_output=True, text=True)
        if result.returncode != 2 or text not in result.stderr:
            raise RuntimeError(f'Unexpected return {result.returncode} {result.stderr!r}')

    for src in [None, b'', data[:11], b'BAD!'+data[4:], data[:4]+bytes(4)+data[8:],
                data[:4]+bytes([255])*4+data[8:]]:
        verify(src, 'Missing or invalid forest templates')
    for src in [data[:-1], data+b'X', data[:8]+bytes(4)+data[12:]]:
        verify(src, 'Corrupt forest templates')
    for at, val, text in [(13, 1, 'Corrupt forest templates'),
                          (14, 18, 'Bad forest template index'),
                          (12+2*4097, 160, 'Bad forest template row'),
                          (12+2*4097+2, 20, 'Bad forest template row'),
                          (12+2*4097+3, 0, 'Bad forest template row')]:
        changed = bytearray(data)
        changed[at] = val
        changed[8:12] = struct.pack('<I', crc(changed[12:]))
        verify(changed, text)
    print('14 malformed EFP1 checks passed')
