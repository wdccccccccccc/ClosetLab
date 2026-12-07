"""Build the offline Qt city index from unmodified GeoNames regional ZIPs."""
import collections
import hashlib
import json
import pathlib
import re
import sys
import zipfile

source = pathlib.Path(sys.argv[1])
out = pathlib.Path(__file__).resolve().parents[1] / 'resources' / 'cities'
out.mkdir(parents=True, exist_ok=True)
records, manifest = [], {}
for cc in ('CN', 'HK', 'MO', 'TW'):
    paths = [source / (prefix + cc + '.zip') for prefix in ('', 'alt')]
    for p in paths:
        manifest[p.name] = hashlib.sha256(p.read_bytes()).hexdigest()
    with zipfile.ZipFile(paths[0]) as z:
        license_note = z.read('readme.txt')
        assert b'https://creativecommons.org/licenses/by/4.0/' in license_note
        with z.open(cc + '.txt') as f:
            by_id = {r[0]: r for line in f if (r := line.decode().rstrip('\r\n').split('\t'))[7] in {'ADM1', 'ADM2', 'ADM3', 'PPLA', 'PPLC'}}
    aliases = collections.defaultdict(list)
    with zipfile.ZipFile(paths[1]) as z, z.open(cc + '.txt') as f:
        for line in f:
            r = line.decode().rstrip('\r\n').split('\t')
            if r[1] in by_id and r[2].startswith('zh') and re.search('[\u3400-\u9fff]', r[3]) and not any(r[6:8]):
                aliases[r[1]].append((r[2] not in ('zh-CN', 'zh-Hans'), r[4] != '1', r[2] != 'zh', int(r[0]), r[3]))
    def name(r):
        return min(aliases[r[0]])[-1] if aliases[r[0]] else r[1]
    parents = collections.defaultdict(list)
    for r in by_id.values():
        if r[7] in ('ADM1', 'ADM2'):
            parents[tuple(r[10:10 + int(r[7][-1])])].append(name(r))
    def parent(key):
        values = parents[tuple(key)]
        return values[0] if len(set(values)) == 1 else ''
    gaps = []
    for r in by_id.values():
        feature = r[7]
        if cc == 'CN':
            prov = name(r) if feature == 'ADM1' else parent(r[10:11])
        else:
            prov = {'HK': '香港', 'MO': '澳门', 'TW': '台湾'}[cc]
        if cc == 'TW' and feature == 'ADM1':
            continue
        city = name(r) if feature == 'ADM2' else (parent(r[10:12]) if r[11] else '')
        if not prov or (feature == 'ADM3' and r[11] and not city):
            gaps.append(r[0]); continue
        if not (-90 <= float(r[4]) <= 90 and -180 <= float(r[5]) <= 180):
            raise ValueError(r[0])
        other = sorted({v[-1] for v in aliases[r[0]]} | {r[1], r[2]})
        records.append([r[0], prov, city, name(r), r[4], r[5], feature, ' '.join(other)])
    manifest[cc + '_missing_or_ambiguous_parent_ids'] = gaps
assert len({r[0] for r in records}) == len(records)
assert len({r[1] for r in records}) == 34
records.sort(key=lambda r: (r[1], r[2], r[3], r[0]))
(out / 'locations.json').write_text(json.dumps(records, ensure_ascii=False, separators=(',', ':')), encoding='utf8')
(out / 'snapshot.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf8')
(out / 'GeoNames-readme.txt').write_bytes(license_note)
print(len(records), 'locations;', len({r[1] for r in records}), 'regions')
