#!/usr/bin/env python3
"""Extract only UTM coordinates, use and status from Kartverket's CC BY 4.0 feed."""
from pathlib import Path
from urllib.request import urlopen
import xml.etree.ElementTree as ET
import sys

URL = ('https://wfs.geonorge.no/skwms1/wfs.matrikkelen-bygningspunkt'
       '?service=WFS&version=2.0.0&request=GetFeature&typeNames=app:Bygning'
       '&srsName=urn:ogc:def:crs:EPSG::25832&bbox=382000,6846000,386096,6850096,urn:ogc:def:crs:EPSG::25832')


def select(f):
    for _, item in ET.iterparse(f):
        if not item.tag.endswith('}Bygning'):
            continue
        x, y = map(float, item.findtext('.//{*}pos').split())
        if not (382000 <= x < 386096 and 6846000 <= y < 6850096):
            continue  # WFS can return neighbours across the transformed envelope.
        yield x, y, int(item.findtext('{*}bygningstype')), item.findtext('{*}bygningsstatus')
        item.clear()


if __name__ == '__main__':
    with (Path(sys.argv[1]).open('rb') if len(sys.argv) > 1 else urlopen(URL, timeout=60)) as stream:
        points = sorted(select(stream), key=lambda pt: (pt[1], pt[0]))
    if not points:
        raise ValueError('No building points')
    for x, y, kind, status in points:
        print(f'{x:.3f}\t{y:.3f}\t{kind}\t{status}')
