"""Audit all clothing files and regenerate the hand-curated catalog's display images.

Requires Pillow >= 11.3 with AVIF and WebP. Use --sheet PATH to preview all
inputs without publishing. Edit garments/outfits in catalog.json to curate;
sourcePath is project-relative. Run without arguments to import and verify.
"""
import argparse
import hashlib
import json
import shutil
from collections import Counter, defaultdict
from pathlib import Path

import PIL
from PIL import Image, ImageDraw, features

ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / 'resources/catalog/catalog.json'
CATEGORIES = ('tops', 'bottoms', 'outerwear', 'dresses', 'shoes', 'bags', 'accessories')


def pixels(image):
    digest = hashlib.sha256()
    for index in range(getattr(image, 'n_frames', 1)):
        image.seek(index)
        frame = image.convert('RGBA')
        digest.update(frame.width.to_bytes(4, 'big') + frame.height.to_bytes(4, 'big'))
        digest.update(frame.tobytes())
    return digest.hexdigest()


def scan(sheet_path):
    base = ROOT / 'assets/clothing'
    paths = sorted(p for p in base.rglob('*') if p.is_file())
    records = []
    if sheet_path:
        sheet = Image.new('RGB', (720, 196 * max(1, (len(paths) + 4) // 5)), 'white')
        draw = ImageDraw.Draw(sheet)
    for i, path in enumerate(paths):
        record = dict(sourcePath=path.relative_to(ROOT).as_posix(), category=path.relative_to(base).parts[0],
                      size=path.stat().st_size, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        try:
            with Image.open(path) as im:
                record.update(format=im.format, width=im.width, height=im.height, frames=getattr(im, 'n_frames', 1))
                im.verify()
            with Image.open(path) as im:
                record['pixelSha256'] = pixels(im)
                if sheet_path:
                    im.seek(0)
                    im.thumbnail((140, 162))
                    x, y = i % 5 * 144, i // 5 * 196
                    sheet.paste(im.convert('RGB'), (x + (144-im.width)//2, y))
                    draw.text((x+4, y+164), f'{i+1}: {record["category"]}', fill='black')
        except (OSError, ValueError, SyntaxError, EOFError, Image.DecompressionBombError) as exc:
            record['error'] = str(exc)
        records.append(record)
        if sheet_path:
            print(i+1, record['sourcePath'], record.get('format'), record.get('error', ''))
    if sheet_path:
        sheet.save(sheet_path)
    return records


def duplicates(records, field):
    groups = defaultdict(list)
    for entry in records:
        if field in entry:
            groups[entry[field]].append(entry['sourcePath'])
    return [paths for paths in groups.values() if len(paths) > 1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sheet', type=Path)
    args = parser.parse_args()
    if tuple(map(int, PIL.__version__.split('.')[:2])) < (11, 3) or not all(features.check(f) for f in ('avif', 'webp')):
        parser.error('Pillow >= 11.3 with AVIF and WebP support required')
    records = scan(args.sheet)
    counts = Counter(r['category'] for r in records)
    audit = dict(categories={c: counts[c] for c in dict.fromkeys((*CATEGORIES, *counts))},
                 formats=dict(Counter(r.get('format', 'unknown') for r in records)),
                 damaged=[r['sourcePath'] for r in records if 'error' in r],
                 duplicateFiles=duplicates(records, 'sha256'), duplicatePixels=duplicates(records, 'pixelSha256'))
    print(json.dumps(audit, ensure_ascii=False))
    if args.sheet:
        return
    catalog = json.loads(CATALOG.read_text(encoding='utf-8'))
    by_path = {r['sourcePath']: r for r in records}
    garments = catalog['garments']
    ids = {g['id'] for g in garments}
    if len(ids) != len(garments) or any(not o['items'] or not set(o['items']) <= ids for o in catalog['outfits']):
        raise ValueError('Duplicate garment ID or invalid outfit reference')
    for g in garments:
        r = by_path[g['sourcePath']]
        if 'error' in r or r['frames'] != 1:
            raise ValueError(f'Not a valid static product photo: {r}')
        path = ROOT / r['sourcePath']
        ext = '.jpg' if r['format'] == 'JPEG' else '.png'
        target = CATALOG.parent / 'images/products' / path.relative_to(ROOT / 'assets/clothing').with_suffix(ext)
        target.parent.mkdir(parents=True, exist_ok=True)
        if r['format'] in ('PNG', 'JPEG'):
            shutil.copyfile(path, target)
        else:
            with Image.open(path) as im:
                im.save(target, 'PNG')
        with Image.open(target) as im:
            if pixels(im) != r['pixelSha256']:
                raise ValueError(f'Display pixels differ: {target}')
        g.update({k: r[k] for k in ('format', 'size', 'width', 'height', 'sha256', 'pixelSha256')})
        g.update(image=target.relative_to(CATALOG.parent).as_posix())
        g.setdefault('brand', '')
        g.setdefault('license', '')
    catalog['assetAudit'] = dict(**audit, files=records)
    CATALOG.write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    print(f'Verified {len(garments)} product images; {len(catalog["outfits"])} outfits.')


if __name__ == '__main__':
    main()
