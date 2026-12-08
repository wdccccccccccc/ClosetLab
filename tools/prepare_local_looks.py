"""Build offline research previews only under the ignored project cache."""
import hashlib
import json
from pathlib import Path

from PIL import Image

root = Path(__file__).resolve().parents[1]
cache = root / '.local-looks'
cache.mkdir(exist_ok=True)
plan = json.loads(Path(__file__).with_name('local_looks.json').read_text('utf-8'))
folder = root / '穿搭参考'
known = {source['file']: source for source in plan['sources']}
files = sorted(p.name for p in folder.iterdir() if p.suffix.lower() in {'.jpg', '.jpeg', '.avif'})
if known.keys() - set(files):
    raise ValueError('Missing configured reference photo')
rows = []
ids, hashes, previews = set(), set(), set()
for name in [*known, *(f for f in files if f not in known)]:
    original = folder / name
    digest = hashlib.sha256(original.read_bytes()).hexdigest()
    source = dict(known.get(name, {}), file=name)
    if source.get('sha256', digest) != digest:
        raise ValueError(f'Original changed: {name}')
    if original.stem.casefold() in ids or digest in hashes:
        raise ValueError(f'Duplicate ID or original: {name}')
    ids.add(original.stem.casefold())
    hashes.add(digest)
    source['sha256'] = digest
    source.setdefault('title', '穿搭参考 · ' + original.stem.removeprefix('usgoods_').removeprefix('goods_').removesuffix('_3x4'))
    with Image.open(original) as image:
        image.load()
        print(original.name, image.format, image.size)
        image.thumbnail((900, 1200), Image.Resampling.LANCZOS)
        preview = cache / (original.stem + '.png')
        image.save(preview)
    preview_hash = hashlib.sha256(preview.read_bytes()).hexdigest()
    if preview_hash in previews:
        raise ValueError(f'Duplicate preview: {name}')
    previews.add(preview_hash)
    rows.append(dict(source, id='local-' + original.stem, image=preview.name, previewHash=preview_hash))
index = cache / 'research.json'
index.with_suffix('.tmp').write_text(json.dumps(rows, ensure_ascii=False), encoding='utf-8')
index.with_suffix('.tmp').replace(index)
