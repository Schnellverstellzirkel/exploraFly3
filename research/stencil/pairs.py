"""Generate an optional, local-only inspector referencing the unaltered scans and game frames."""
import argparse
import json
from pathlib import Path


# Captions, camera name, upper-left corner and extent in original scan pixels.
AREAS = [
    ['VZ753 · Step marks and warning', 'VZ753', 350, 235, 138, 126],
    ['VZ753 · Door pair', 'VZ753', 370, 265, 73, 84],
    ['VZ749 · Starboard warning', 'VZ749', 553, 563, 126, 87],
    ['270 · Leading edge identification', '270', 393, 255, 142, 80],
    ['270 · Inner wing', '270', 313, 210, 268, 155],
]
SOURCES = {'VZ753': '50-1.jpg', 'VZ749': 'formation.jpg', '270': 'deck270.jpg'}
SIZES = {'VZ753': [898, 556], 'VZ749': [952, 960], '270': [640, 466]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('private_directory', type=Path)
    folder = parser.parse_args().private_directory
    for name, photo in SOURCES.items():
        for path in [folder / photo, folder / 'cameras' / (name + '.png')]:
            if not path.is_file():
                raise FileNotFoundError(path)

    template = Path(__file__).resolve().parents[2] / 'tools' / 'detail-view.html'
    page = template.read_text()
    edits = [
        ('Field comparisons', 'Service markings'),
        ('Terrain study', 'Wyvern S.4'),
        ('AREAS_JSON', json.dumps(AREAS)),
        ('PHOTOS_JSON', json.dumps(SOURCES)),
        ('zoom=2', 'zoom=4'),
        ('<button id="reset">', '<button data-zoom="6">6×</button>'
                                '<button data-zoom="8">8×</button><button id="reset">'),
        ("const W=key==='olden'?1280:key==='tafjord'?719:718, H=key==='olden'?786:1280;",
         'const [W,H]=' + json.dumps(SIZES) + '[key];'),
        ("'frames/'+key+(initial?'-initial':'')+'.png'", "'cameras/'+key+'.png'"),
        ('<button id="baseline"', '<button hidden id="baseline"'),
        ('Run tools/detail in the project workspace.', 'Check the local study directory.'),
        ('The same source pixels appear on each side.',
         'Both panes use the same pixel coordinates. Compare the marked feature only.'),
        ('</footer>', '</footer><p>Photographs show different aircraft, lighting and configurations. '
                      'The game shows 272 in flight. Camera fitting used geometry alone. '
                      'See the local research notes for source links and measurement limits.</p>'),
    ]
    for anchor, replacement in edits:
        if anchor not in page:
            raise ValueError(f'Inspector template changed at {anchor}')
        page = page.replace(anchor, replacement)
    (folder / 'markings.html').write_text(page)


if __name__ == '__main__':
    main()
