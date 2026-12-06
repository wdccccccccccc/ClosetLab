"""Build the dedicated local looks resource directory (no network access)."""
import argparse
from datetime import date
import hashlib
import json
from pathlib import Path
import re
import shutil
import stat
import sys
import tempfile


def require(condition, message):
    if not condition:
        raise ValueError(message)


def linked(path):
    try:
        mode = path.lstat()
    except FileNotFoundError:
        return False
    return stat.S_ISLNK(mode.st_mode) or bool(getattr(mode, 'st_file_attributes', 0) & 0x400)


def local(root, relative):
    require(isinstance(relative, str), 'Invalid path')
    path = root
    for part in relative.split('/'):
        require(re.fullmatch(r'[a-zA-Z0-9_-][a-zA-Z0-9_.-]*', part) and not part.endswith('.')
                and not re.match(r'(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\.|$)', part, re.I), 'Unsafe path')
        path /= part
        require(not linked(path), 'Linked resource path')
    require(path.is_file(), 'Missing resource file')
    return path


def nonempty(value):
    return isinstance(value, str) and bool(value.strip())


def unique_id(row, ids):
    require(isinstance(row, dict), 'Invalid record')
    key = row.get('id')
    require(nonempty(key) and key.strip() == key and key not in ids, 'Missing or ambiguous ID')
    ids.add(key)


def validate(row):
    r = row.get('rights')
    require(isinstance(r, dict) and r.get('status') == 'verified', 'Unverified rights')
    require(all(r.get(k) == 'allow' for k in ('display', 'cache', 'process', 'distribute')), 'Local use not allowed')
    require(all(r.get(k) in ('allow', 'deny', 'unknown') for k in ('web', 'online')), 'Invalid online rights')
    require(all(nonempty(r.get(k)) for k in ('evidence', 'territory', 'portraitEvidence')), 'Missing evidence')
    expires = r.get('expires')
    if expires != 'perpetual':
        require(isinstance(expires, str) and re.fullmatch(r'[0-9]{4}-[0-9]{2}-[0-9]{2}', expires)
                and date.fromisoformat(expires) >= date.today(), 'Invalid or expired rights')
    require(all(nonempty(row.get(k)) for k in ('title', 'photographer', 'publisher', 'source', 'attribution')), 'Missing credit')
    for key in ('styles', 'seasons', 'scenes'):
        require(isinstance(row.get(key), list) and all(map(nonempty, row[key])), 'Invalid tag list')
    require(isinstance(row.get('items'), list) and isinstance(row.get('audit', {}), dict), 'Invalid record')
    ids = set()
    for item in row['items']:
        unique_id(item, ids)
        require(nonempty(item.get('name')) and nonempty(item.get('category')), 'Invalid item')
    require(isinstance(row.get('sha256'), str) and re.fullmatch('[0-9a-fA-F]{64}', row['sha256']), 'Invalid hash')


def package(source, destination):
    src, dst = Path(source).absolute(), Path(destination).absolute()
    for directory in (src, dst):
        require(not any(linked(p) for p in (directory, *directory.parents)), 'Linked directory')
    src, dst = src.resolve(), dst.resolve()
    require(src != dst and src not in dst.parents and dst not in src.parents and dst.parent != dst, 'Overlapping or unsafe directories')
    dst.parent.mkdir(parents=True, exist_ok=True)
    # The destination is dedicated output: a failed gate must not leave old assets distributable.
    if dst.exists():
        shutil.rmtree(dst)
    manifest = json.loads(local(src, 'manifest.json').read_text(encoding='utf-8'))
    require(isinstance(manifest, dict) and type(manifest.get('schemaVersion')) in (int, float)
            and manifest['schemaVersion'] == 1 and isinstance(manifest.get('looks'), list), 'Invalid schema')
    ids, included, paths = set(), [], {}
    with tempfile.TemporaryDirectory(dir=dst.parent) as temp:
        stage = Path(temp) / 'looks'
        stage.mkdir()
        for row in manifest['looks']:
            unique_id(row, ids)
            if row.get('review') in ('test', 'withdrawn'):
                continue
            require(row.get('review') == 'approved', 'Invalid review')
            validate(row)
            rel = row.get('image')
            path = local(src, rel)
            require(path.suffix.lower() in ('.jpg', '.jpeg', '.png', '.webp'), 'Unsupported image path')
            require(paths.setdefault(rel.lower(), rel) == rel, 'Ambiguous image path')
            target = stage / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            digest = hashlib.sha256()
            with path.open('rb') as inp, target.open('wb') as out:
                for block in iter(lambda: inp.read(65536), b''):
                    digest.update(block)
                    out.write(block)
            require(digest.hexdigest() == row['sha256'].lower(), 'SHA-256 mismatch')
            included.append(row)
        (stage / 'manifest.json').write_text(json.dumps({'schemaVersion': 1, 'looks': included}, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        stage.rename(dst)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sourceDir')
    parser.add_argument('destDir', help='dedicated generated directory; existing contents are removed')
    args = parser.parse_args()
    try:
        package(args.sourceDir, args.destDir)
    except (OSError, ValueError) as exc:
        sys.exit(f'Look packaging failed: {exc}')
