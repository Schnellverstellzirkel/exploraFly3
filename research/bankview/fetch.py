"""Reproduce the surveyed Tafjord terrain and partial Sentinel-2 archives.

Only public mapping services receive requests. The attachment is never opened here.
"""
import argparse
import hashlib
import math
from pathlib import Path
import subprocess
import tifffile


DEST = Path(".cache/bankview/data")
HERE = Path(__file__).resolve().parent
HEIGHT = "https://hoydedata.no/arcgis/rest/services/DTM/ImageServer/exportImage"
EARLY = "https://nedlasting.geonorge.no/geonorge/Basisdata/DTM10UTM32/DEM"
AWS = "https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs"
STAMP = {
    "6904-3.zip": "00497fbe00583a7f7748601d202d0b22425305136961a0f4df89670cdb36385c",
    "ndh00.tif": "171077ba698705051ce526c80639db71f1976f14dc02079cf8deec3d5eae0c1f",
    "ndh10.tif": "16f32010a22179eeccb4fc65989c6dc9f855c512a82b0b0af76a7f47bd5cd2d8",
    "ndh01.tif": "f42160e1a32cdc555dee2269fe3ebb11808340ae5cae86c16cbd714da038f946",
    "ndh11.tif": "ec185f4ec74d4e821e97777be6b795b9dc9248a304df6a96b27b10159d60c97e",
}
CURL = ["curl", "-fsSL", "--retry", "2", "--max-time", "120"]


def terrain():
    for name, digest in STAMP.items():
        target = DEST / name
        if name.endswith(".zip"):
            url = f"{EARLY}/Basisdata_6904-3_Celle_25832_DTM10UTM32_DEM.zip"
        else:
            x, y = 399955 + int(name[3]) * 20480, 6874515 + int(name[4]) * 20480
            bbox = f"{x},{y},{x+20480},{y+20480}"
            url = (f"{HEIGHT}?bbox={bbox}&bboxSR=25832&imageSR=25832&size=2048,2048"
                   "&format=tiff&pixelType=F32&interpolation=RSP_BilinearInterpolation&f=image")
        if not target.is_file():
            part = target.with_suffix(".part")
            subprocess.run([*CURL, "--max-filesize", "65000000", url, "-o", part], check=True)
            part.replace(target)
        with target.open("rb") as src:
            if hashlib.file_digest(src, "sha256").hexdigest() != digest:
                raise ValueError(f"{name} source changed")
        print(name, digest, flush=True)


def spectral_tile(scene, code):
    """Read only needed byte ranges. Hash the header and selected contiguous row ranges."""
    date = scene.split("_")[2]
    grid = scene.split("_")[1]
    url = f"{AWS}/32/V/{grid[-2:]}/2018/{int(date[4:6])}/{scene}/{code}.tif"
    name = f"{scene}-{code}.tif"
    target = DEST / name
    # Reuse surveyed S2 rows already cached by the fjord and Olden imports.
    parent = ".cache/geology/snow" if date == "20180608" else ".cache/sentinel"
    original = Path(parent) / name
    total = 0

    def read(start, end):
        nonlocal total
        size = end - start
        data = subprocess.check_output([*CURL, "--range", f"{start}-{end-1}",
                                         "--max-filesize", str(size), url])
        if len(data) != size:
            raise OSError("Truncated or unsupported range")
        total += size
        return data

    present = target.is_file()
    tmp = target if present else target.with_suffix(".part")
    if not present:
        if original.is_file():
            with original.open("rb") as src:
                tmp.write_bytes(src.read(32768))
        else:
            tmp.write_bytes(read(0, 32768))
    pitch = 20 if code == "B11" else 10
    size = 109800 // pitch
    north = 7000020 if grid.endswith("Q") else 6900000
    with tifffile.TiffFile(tmp) as tif:
        page = tif.pages[0]
        if (page.shape != (size, size) or page.tilewidth != 1024 or
                page.tilelength != 1024 or page.tags[33922].value[3:5] != (399960, north)):
            raise ValueError(f"Unexpected COG geometry in {name}")
        offsets, counts = page.dataoffsets, page.databytecounts

    # North and south granules overlap. Use nearest-centred data across
    # N6900000. Keep one extra row in each for validating their agreement.
    first = max(0, (north - 6915480) // pitch)
    south = 6899920 if grid.endswith("Q") else 6874520
    last = min(size, (north - south) // pitch)
    stride = math.ceil(size / 1024)
    cols = (40960 // pitch) // 1024
    digest = hashlib.sha256()
    with tmp.open("rb" if present else "r+b") as output:
        digest.update(output.read(32768))
        if not present:
            output.truncate(offsets[-1] + counts[-1])
        for y in range(first // 1024, math.ceil(last / 1024)):
            i, j = y * stride, y * stride + cols - 1
            start, end = offsets[i], offsets[j] + counts[j]
            if not present:
                current = start
                if original.is_file():
                    with original.open("rb") as src:
                        for k in range(i, j + 1):
                            src.seek(offsets[k])
                            if not any(src.read(16)):
                                break
                            current = offsets[k] + counts[k]
                        if current > start:
                            src.seek(start)
                            output.seek(start)
                            output.write(src.read(current - start))
                if current < end:
                    output.seek(current)
                    output.write(read(current, end))
            output.seek(start)
            digest.update(output.read(end - start))
    result = digest.hexdigest()
    if not present:
        tmp.replace(target)
    print(f"{result}  {name}  ({1e-6 * total:.2f} MB fetched)", flush=True)
    return name, result


def spectra():
    checks = {}
    for location in ("MP", "MQ"):
        for prefix, stamp, bands in (
                ("S2A", "20180726", ["B03", "B04", "B08", "B11"]),
                ("S2B", "20180608", ["B03", "B11"])):
            for code in bands:
                name, result = spectral_tile(f"{prefix}_32V{location}_{stamp}_1_L2A", code)
                checks[name] = result
    expected = HERE / "spectra.sha256"
    pinned = {entry[1]: entry[0] for entry in
              (row.split() for row in expected.read_text().splitlines())}
    if checks != pinned:
        raise ValueError("Spectral source changed")


def analysis_grid(name, bbox, size, digest):
    url = (f"{HEIGHT}?bbox={bbox}&bboxSR=25832&imageSR=25832&size={size},{size}"
           "&format=tiff&pixelType=F32&interpolation=RSP_BilinearInterpolation&f=image")
    target = DEST.parent / name
    if not target.is_file():
        tmp = target.with_suffix(".part")
        subprocess.run([*CURL, "--max-filesize", str(5 * size * size), url, "-o", tmp], check=True)
        tmp.replace(target)
    if hashlib.sha256(target.read_bytes()).hexdigest() != digest:
        raise ValueError(f"{name} source changed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--only", choices=["spectra", "terrain", "coarse-map", "horizon"])
    args = parser.parse_args()
    DEST.mkdir(parents=True, exist_ok=True)
    if args.only in (None, "terrain"):
        terrain()
    if args.only in (None, "spectra"):
        spectra()
    if args.only == "coarse-map":
        analysis_grid("dtm.tif", "280000,6760000,484800,6964800", 1024,
                      "72327aead9536fe3fd2464839528a43e8ac9407b9e168ea7d5c3bef511279781")
    if args.only == "horizon":
        analysis_grid("far.tif", "346400,6874000,428320,6955920", 2048,
                      "af856d7d483b57bcfb20bb00649a25a5054d422d6681e7284c399251c8c5a16c")


if __name__ == "__main__":
    main()
