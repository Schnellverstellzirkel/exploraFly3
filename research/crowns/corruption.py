"""Negative tests of the exact production readCrowns() entry point."""
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
source = Path(sys.argv[2]).read_bytes()
root = Path('.cache/crowns')
root.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(dir=root) as folder:
    target = Path(folder) / 'assets' / 'olden.efc'
    target.parent.mkdir()

    def run(payload, message):
        if payload is not None:
            target.write_bytes(payload)
        proc = subprocess.run([exe], cwd=folder, capture_output=True, text=True)
        if proc.returncode != 2 or message not in proc.stderr:
            raise RuntimeError(f'Unexpected reader result {proc.returncode}, {proc.stderr!r}')

    run(None, 'Missing crown')
    for data in (b'', source[:11], source[:-1], source+b'x',
                 b'WRNG'+source[4:], source[:4]+bytes(4)+source[8:],
                 source[:4]+bytes([255])*4+source[8:]):
        run(data, 'Invalid crown')
    for offset in (8, 12, len(source)//2, len(source)-1):
        changed = bytearray(source)
        changed[offset] ^= 0x40
        run(changed, 'Corrupt crown')
    print('12 negative tests passed')
