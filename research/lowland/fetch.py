"""Public Kartverket and Sentinel inputs for the valley reconstruction."""

import runpy
import subprocess
from pathlib import Path

import exposure
import quarries

root = Path(__file__).resolve().parents[2]
work = root / ".cache/lowland"
scene = 'S2A_32VLP_20180726_1_L2A'
early = ('S2A_32VLP_20180606_1_L2A', 'S2B_32VLP_20180701_1_L2A')
spans = [(6, 3, 9, 4), (6, 4, 10, 5), (8, 5, 9, 6)]
bands = ('B04', 'B03', 'B02', 'B08')



def download_optical(dates):
    partial = runpy.run_path(str(root / 'tools/sentinel'))['partial']
    # The laser survey in these windows is four years newer than
    # the growing-season sequence over the wider valley.
    for row, end in ((4, 9), (3, 8)):
        out = work / ("flight22" if row == 4 else "flight223")
        out.mkdir(exist_ok=True)
        partial.__globals__["folder"] = out
        for band in exposure.bands:
            for capture in dates:
                partial(capture, band, (7, row, end, row + 1))


if __name__ == '__main__':
    work.mkdir(parents=True, exist_ok=True)
    if not (work / 'Stryn.zip').is_file():
        url = ('https://nedlasting.geonorge.no/geonorge/Basisdata/N50Kartdata/SOSI/'
               'Basisdata_4651_Stryn_25832_N50Kartdata_SOSI.zip')
        tmp = work / 'Stryn.part'
        subprocess.run(['curl', '-fsSL', '--retry', '2', '--max-time', '90',
                        url, '-o', tmp], check=True)
        tmp.rename(work / 'Stryn.zip')
    partial = runpy.run_path(str(root / 'tools/sentinel'))['partial']
    for span in spans:
        out = work / str(span[1])
        out.mkdir(exist_ok=True)
        partial.__globals__['folder'] = out
        for band in bands:
            partial(scene, band, span)
        for acquisition in early:
            for band in ("B04", "B08"):
                partial(acquisition, band, span)
    download_optical(exposure.scenes[:1])
    quarries.fetch(work)
