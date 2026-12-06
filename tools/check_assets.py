"""检查本地素材：python tools/check_assets.py [--assets-dir PATH]。"""
import argparse
import json
from collections import defaultdict
from pathlib import Path

from PIL import Image, ImageOps


CATEGORIES = [f"clothing/{name}" for name in (
    "tops", "bottoms", "outerwear", "dresses", "shoes", "bags", "accessories"
)] + ["outfits", "backgrounds"]
EXTENSIONS = {".png", ".jpg", ".jpeg", ".jfif", ".webp", ".gif", ".bmp", ".tif", ".tiff", ".avif", ".ico"}


def inspect(path, root, category):
    relative = path.relative_to(root)
    record = dict(path=relative.as_posix(), category=category, bytes=None, format=None,
                  width=None, height=None, has_transparency=None, valid=False, error=None,
                  thumbnail=None)
    try:
        record['bytes'] = path.stat().st_size
        with Image.open(path) as image:
            record.update(format=image.format, width=image.width, height=image.height)
            image.verify()
        transparent = False
        with Image.open(path) as image:
            for frame in range(getattr(image, 'n_frames', 1)):
                image.seek(frame)
                rgba = image.convert('RGBA')  # Decode every frame, not just its header.
                transparent |= rgba.getextrema()[3][0] < 255
                if frame == 0:
                    preview = ImageOps.exif_transpose(rgba)
                    preview.thumbnail((256, 256), Image.Resampling.LANCZOS)
    except (OSError, ValueError, SyntaxError, EOFError, Image.DecompressionBombError) as exc:
        record['error'] = f'{type(exc).__name__}: {exc}'
        return record
    target = root / 'thumbnails' / relative.parent / (relative.name + '.png')
    target.parent.mkdir(parents=True, exist_ok=True)
    preview.save(target, 'PNG')
    record.update(valid=True, has_transparency=transparent, thumbnail=target.relative_to(root).as_posix())
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets-dir', type=Path, default=Path(__file__).resolve().parents[1] / 'assets')
    root = parser.parse_args().assets_dir.resolve()
    if not root.is_dir():
        parser.error(f'素材根目录不存在：{root}')
    counts = dict.fromkeys(CATEGORIES, 0)
    records = []
    names = defaultdict(list)
    for section in ('clothing', 'outfits', 'backgrounds'):
        for path in sorted((root / section).rglob('*')):
            if not path.is_file() or path.suffix.lower() not in EXTENSIONS:
                continue
            parts = path.relative_to(root).parts
            category = '/'.join(parts[:2]) if section == 'clothing' and len(parts) > 2 else section
            record = inspect(path, root, category)
            records.append(record)
            names[path.name.casefold()].append(record['path'])
            counts[category] = counts.get(category, 0) + 1
    invalid = sum(not record['valid'] for record in records)
    duplicates = {name: paths for name, paths in names.items() if len(paths) > 1}
    manifest = dict(total=len(records), valid=len(records) - invalid, invalid=invalid,
                    counts=counts, duplicate_names=duplicates, assets=records)
    output = root / 'metadata' / 'assets_manifest.json'
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(f"素材 {len(records)}，有效 {len(records)-invalid}，损坏 {invalid}，重复名称 {len(duplicates)} 组。\n清单：{output}")
    return int(bool(invalid))


if __name__ == '__main__':
    raise SystemExit(main())
