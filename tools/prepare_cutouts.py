"""Prepare reviewed catalog cutouts offline: py -3.10 tools/prepare_cutouts.py.
Use --preview DIR for contact sheets on a contrasting checkerboard.
"""
import argparse
import hashlib
import json
from collections import Counter
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageOps

ROOT = Path(__file__).resolve().parents[1]
CAT = ROOT / 'resources/catalog'
OUT = CAT / 'images/products/cutouts'
# Snapshot of the 30 visually reviewed display images, in catalog order.
REVIEWED = 'aa2ad1237c3d23eeaf142f08ec600ffeb6c83fe7c05226fde56512fcf31ac541'
SKIP = {'shoes-12249921025': 'overlapping ground shadows and two shoes'}
TOL = {'top-450259': 3, 'bag-479281': 26, 'bag-481610': 25,
       'cap-478306': 110, 'shoes-13556810850': 20}
# Explicitly reviewed background holes; coordinates are fractions of source size.
HOLES = {'pack-481359': [(0.5, 0.17), (0.25, 0.78), (0.78, 0.78)],
         'bag-481610': [(0.22, 0.52), (0.846, 0.4)],
         'bag-479281': [(0.125, 0.34), (0.827, 0.365)],
         'shoes-11629710800': [(0.344, 0.441), (0.447, 0.518)],
         'top-482766': [(0.748, 0.632)]}


def segment(image, ident):
    image.thumbnail((900, 1000), Image.Resampling.LANCZOS)
    w, h = image.size
    edges = [image.getpixel((x, y)) for y in range(0, h, 7) for x in (0, w-1)]
    bg = Counter(edges).most_common(1)[0][0]
    if sum(max(abs(a-b) for a, b in zip(p, bg)) > 6 for p in edges) > len(edges)*0.03:
        return None, 'non-uniform frame border'
    if ident in SKIP:
        return None, SKIP[ident]
    diff = ImageChops.difference(image, Image.new('RGB', image.size, bg)).split()
    delta = ImageChops.lighter(ImageChops.lighter(diff[0], diff[1]), diff[2])
    barrier = delta.point(lambda v: 255 if v > TOL.get(ident, 13) else 0)
    # Close tiny breaks before flooding so a pale interior remains opaque.
    barrier = barrier.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.MinFilter(3))
    padded = ImageOps.expand(barrier, 1, fill=0)
    ImageDraw.floodfill(padded, (0, 0), 128)
    for x, y in HOLES.get(ident, []):
        seed = (round(x*w)+1, round(y*h)+1)
        if padded.getpixel(seed) == 0:
            ImageDraw.floodfill(padded, seed, 128)
    mask = padded.crop((1, 1, w+1, h+1)).point(lambda v: 0 if v == 128 else 255)
    # Isolate the principal component, excluding detached promotional text.
    residual = mask.copy()
    best = None
    areas = []
    while residual.getbbox():
        box = residual.getbbox()
        row = residual.crop((box[0], box[1], box[2], box[1]+1)).getbbox()
        ImageDraw.floodfill(residual, (box[0]+row[0], box[1]), 128)
        component = residual.point(lambda v: 255 if v == 128 else 0)
        area = component.histogram()[255]
        if not areas or area > max(areas):
            best = component
        areas.append(area)
        residual = ImageChops.subtract(residual, component)
    areas.sort(reverse=True)
    if not areas or areas[0] < 0.06*w*h or (len(areas)>1 and areas[1] > 0.06*areas[0]):
        return None, 'ambiguous principal component'
    box = best.getbbox()
    if box[0] == 0 or box[1] == 0 or box[2] == w or box[3] == h:
        return None, 'subject touches frame'
    alpha = best.filter(ImageFilter.GaussianBlur(0.55))
    image.putalpha(alpha)
    return image.crop(alpha.getbbox()), 'ok'


def preview(rows, path):
    sheet = Image.new('RGB', (max(map(len, rows))*170, len(rows)*195), 'white')
    draw = ImageDraw.Draw(sheet)
    for y, row in enumerate(rows):
        for x, (ident, image, ok) in enumerate(row):
            left, top = x*170, y*195
            for j in range(10):
                for i in range(10):
                    draw.rectangle((left+17*i, top+17*j, left+17*i+16, top+17*j+16),
                                   fill=('#607486', '#a9b9b8')[(i+j)%2])
            tile = image.copy().convert('RGBA')
            tile.thumbnail((162, 162))
            sheet.paste(tile, (left+(170-tile.width)//2, top+(170-tile.height)//2), tile)
            draw.text((left+2, top+173), ident + ('' if ok else ' [orig]'), fill='black')
    sheet.save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--preview', type=Path)
    args = parser.parse_args()
    data = json.loads((CAT/'catalog.json').read_text(encoding='utf8'))
    garments = data['garments']
    hashes = [hashlib.sha256((CAT/g['image']).read_bytes()).digest() for g in garments]
    if hashlib.sha256(b''.join(hashes)).hexdigest() != REVIEWED:
        raise SystemExit('Display inputs changed; review before regenerating.')
    for g in garments:
        if hashlib.sha256((ROOT/g['sourcePath']).read_bytes()).hexdigest() != g['sha256']:
            raise SystemExit('Source hash mismatch: ' + g['id'])
    OUT.mkdir(parents=True, exist_ok=True)
    tiles = {}
    passed = 0
    for g in garments:
        ident = g['id']
        with Image.open(CAT/g['image']) as im:
            original = im.convert('RGB')
        cut, reason = segment(original.copy(), ident)
        path = OUT/(ident+'.png')
        if cut is None:
            path.unlink(missing_ok=True)
        else:
            cut.save(path)
            passed += 1
        print(ident, reason)
        if args.preview:
            tile = cut if cut is not None else original
            tile.thumbnail((170, 170))
            tiles[ident] = (ident, tile, cut is not None)
    print(f'{passed} cutouts; {len(garments)-passed} fallback; {len(garments)} source hashes verified')
    if args.preview:
        args.preview.mkdir(parents=True, exist_ok=True)
        all_tiles = list(tiles.values())
        preview([all_tiles[i:i+6] for i in range(0, len(all_tiles), 6)], args.preview/'all.png')
        preview([[tiles[i] for i in o['items']] for o in data['outfits']], args.preview/'outfits.png')


if __name__ == '__main__':
    main()
