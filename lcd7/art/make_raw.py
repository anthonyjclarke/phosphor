# Makes the PANEL RAW pictures in lcd7/assets/ from the original art: 640x172 pixels of RGB565 (little endian), as the
# panel shows them, with no header. Scenes with effects use the source and crop of the Amiga picture, so that the effects
# land in the same places. New art is in this folder, each with the prompt it was generated from (<name>.txt).
# Needs numpy and Pillow. usage: python3 lcd7/art/make_raw.py [preview folder]
import os
import sys

import numpy as np
from PIL import Image

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
proto = os.path.join(root, 'design', 'retro-proto')
sys.path.insert(0, proto)
import convert  # noqa: E402

PICTURES = ['snow', 'tank', 'fire', 'sea']  # the scenes whose original art is in the repository
# New art, with the part of its height to show: 640:172 of the width, or it is squashed.
NEW = {'world': '0.04:0.847'}
NEW.update((name, '0.097:0.903') for name in (
    'sky_clear', 'sky_part', 'sky_night', 'sky_partn', 'sky_cloud', 'sky_rain', 'sky_snow', 'sky_storm', 'sky_stars',
    'timer', 'radio', 'study', 'movesit', 'movewalk'))

with open(os.path.join(proto, 'art.txt')) as f:
    art = {line.split()[0]: line.split() for line in f if line.strip() and line[0] != '#'}

for name in PICTURES + list(NEW):
    if name in NEW:
        source, convert.CROP = os.path.join(root, 'lcd7', 'art', name + '.jpg'), NEW[name]
    else:
        row = art[name + '_amiga']
        source, convert.CROP = os.path.join(proto, row[2]), row[3] if len(row) > 3 and row[3] != '-' else None
    img = convert.load(source, 640, 172)
    # 5 or 6 bits a channel show as bands in dark skies: an ordered dither of one step hides them
    b = np.tile(convert.bayer(4), (43, 160))[:, :, None]
    levels = np.array([31, 63, 31])
    q = np.clip(np.round(img / 255 * levels + b * 0.9), 0, levels).astype(np.uint16)
    (q[:, :, 0] << 11 | q[:, :, 1] << 5 | q[:, :, 2]).astype('<u2').tofile(os.path.join(root, 'lcd7', 'assets', name + '_raw.565'))
    if len(sys.argv) > 1:
        Image.fromarray((q * 255 // levels).astype(np.uint8)).save(os.path.join(sys.argv[1], name + '_raw.png'))
    print(name)
