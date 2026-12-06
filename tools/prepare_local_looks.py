"""Build offline research previews only under the ignored project cache."""
import hashlib
import json
from pathlib import Path

from PIL import Image

root = Path(__file__).resolve().parents[1]
cache = root / '.local-looks'
cache.mkdir(exist_ok=True)
plan = json.loads(Path(__file__).with_name('local_looks.json').read_text('utf-8'))
rows = []
for source in plan['sources']:
    original = root / '穿搭参考' / source['file']
    if hashlib.sha256(original.read_bytes()).hexdigest() != source['sha256']:
        raise ValueError(f'Original changed: {original.name}')
    with Image.open(original) as image:
        image.load()
        print(original.name, image.format, image.size, 'selected' if 'title' in source else 'excluded')
        if 'title' not in source:
            continue
        image.thumbnail((900, 1200), Image.Resampling.LANCZOS)
        preview = cache / (original.stem + '.png')
        image.save(preview)
    rows.append(dict(source, id='local-' + original.stem, image=preview.name,
                     previewHash=hashlib.sha256(preview.read_bytes()).hexdigest()))
index = cache / 'research.json'
index.with_suffix('.tmp').write_text(json.dumps(rows, ensure_ascii=False), encoding='utf-8')
index.with_suffix('.tmp').replace(index)
