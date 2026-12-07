"""Offline batch matte. Build closet_cutout, then py -3.10 tools/prepare_cutouts.py --cli EXE.
--id ID --redo / --delete: replace or remove only that derivative.
--personal-root DIR --id UUID: use the app's imports/UUID.png, never alter it.
--preview DIR writes local comparison sheets and cutout-audit.json.
"""
import argparse
import hashlib
import json
import re
import subprocess
import tempfile
import time
from collections import Counter
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
CAT = ROOT/'resources/catalog'
VERSION = 'v2'
REJECT = {'E3366WOMCY_D03S':'pearl reflection and floor shadow remain attached',
          'N4802700':'gradient leaks into ring opening and left outline'}


def bounded(root, relative):
    path = Path(relative)
    if path.anchor or not path.parts or any(p in ('.', '..') or ':' in p or p.endswith((' ', '.')) or Path(p).is_reserved() for p in path.parts):
        raise ValueError('Unsafe catalog path')
    result = root.joinpath(path)
    if result.resolve() != root.resolve().joinpath(path):
        raise ValueError('Linked catalog path')
    return result


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def save_json(path, obj):
    with tempfile.NamedTemporaryFile(mode='w', encoding='utf8', dir=path.parent, delete=False) as f:
        json.dump(obj, f, indent=2, ensure_ascii=False)
        f.write('\n')
    Path(f.name).replace(path)


def tile(original, cut, ident):
    size = (178, 150)
    thumb = original.copy(); thumb.thumbnail(size)
    out = Image.new('RGB', (540, 177), 'white'); draw = ImageDraw.Draw(out)
    x = (size[0]-thumb.width)//2; y = (150-thumb.height)//2
    out.paste(thumb.convert('RGB'), (x,y))
    if cut is not None:
        cut = cut.resize(thumb.size, Image.Resampling.LANCZOS)
        out.paste(cut.getchannel('A'), (180+x,y))
        for j in range(0,150,12):
            for i in range(0,178,12):
                draw.rectangle((360+i,j,360+i+11,min(149,j+11)),fill=('#536d83','#b5c6c5')[(i//12+j//12)%2])
        out.paste(cut, (360+x,y), cut.getchannel('A'))
    else:
        draw.text((190,70), 'REJECTED / ORIGINAL ONLY', fill='black')
    draw.text((4,155), ident+'   original  |  alpha  |  checker', fill='black')
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__); p.add_argument('--cli', type=Path); p.add_argument('--preview',type=Path)
    p.add_argument('--id',action='append'); p.add_argument('--personal-root',type=Path); p.add_argument('--delete',action='store_true'); p.add_argument('--redo',action='store_true'); args=p.parse_args()
    if args.delete and not args.id: p.error('--delete requires --id')
    if not args.delete and (not args.cli or not args.cli.is_file()): p.error('--cli requires the built closet_cutout executable')
    if args.personal_root:
        root=args.personal_root.resolve(); out=bounded(root, 'cutouts/'+VERSION)
        items=[]
        for g in json.loads(bounded(root, 'wardrobe.json').read_text(encoding='utf8')):
            ident=g['id']; image=g.get('image', '')
            if not image: continue
            if image != 'imports/'+ident+'.png' or not re.fullmatch(r'\{?[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}\}?', ident): raise ValueError('Invalid personal entry')
            f=bounded(root, image); items.append((ident,f,f,'personal'))
    else:
        out=bounded(ROOT, 'resources/catalog/images/products/cutouts/'+VERSION); garments=json.loads(bounded(ROOT,'resources/catalog/catalog.json').read_text(encoding='utf8'))['garments']
        source_fingerprints={g['id']:g['sha256'] for g in garments}
        items=[]
        for g in garments:
            if not g['sourcePath'].startswith('assets/clothing/') or not g['image'].startswith('images/products/') or g['image'].startswith('images/products/cutouts/'): raise ValueError('Unexpected asset location')
            items.append((g['id'],bounded(ROOT,g['sourcePath']),bounded(CAT,g['image']),g.get('subcategory') or Path(g['sourcePath']).parent.name))
    if args.id:
        if set(args.id)-{i[0] for i in items}: p.error('unknown ID')
        items=[i for i in items if i[0] in args.id]
    out.mkdir(parents=True,exist_ok=True); rows=[]; tiles=[]
    for ident,src,display,category in items:
        if not re.fullmatch(r'[\w{}-]+',ident,flags=re.ASCII): raise ValueError(ident)
        manifest=bounded(out,ident+'.json'); source_hash=digest(src); display_hash=digest(display)
        if not args.personal_root and not args.delete and source_hash != source_fingerprints[ident]: raise ValueError('Source fingerprint mismatch: '+ident)
        derivative=bounded(out,ident+'-'+display_hash+'.png')
        if args.delete:
            manifest.unlink(missing_ok=True)
            for f in out.glob(ident+'-*.png'):
                if re.fullmatch(re.escape(ident)+r'-[0-9a-f]{64}\.png', f.name): bounded(out,f.name).unlink()
            continue
        row=json.loads(manifest.read_text(encoding='utf8')) if manifest.exists() else {}
        with Image.open(src) as source: original=source.convert('RGBA')
        hit=(row.get('id')==ident and row.get('sourceSha256')==source_hash and row.get('displaySha256')==display_hash and row.get('version')==VERSION and (row.get('status')=='rejected' or row.get('status')=='accepted' and ident not in REJECT and row.get('rgbMatchesSource') is True and derivative.exists() and digest(derivative)==row.get('outputSha256')))
        if args.redo or not hit:
            if not args.personal_root:
                with Image.open(display) as shown:
                    if shown.size != original.size or shown.convert('RGBA').tobytes() != original.tobytes(): raise ValueError('Display pixels differ from source: '+ident)
            start=time.perf_counter(); cpu=time.process_time()
            row=dict(id=ident, version=VERSION, category=category, sourceSha256=source_hash,displaySha256=display_hash)
            with tempfile.TemporaryDirectory(dir=out) as tmp:
                # Normalize codec differences, not the subject: original-size straight RGBA; no remapping or resampling.
                inp=Path(tmp)/'decoded.png'; candidate=Path(tmp)/'candidate.png'; original.save(inp,compress_level=1)
                proc=subprocess.run([str(args.cli.resolve()),str(inp),str(candidate),ident if not args.personal_root else 'personal'],capture_output=True)
                if proc.returncode not in (0,2): raise RuntimeError((ident,proc.returncode,proc.stderr))
                row.update(json.loads(proc.stdout)); accepted=proc.returncode==0
                if not args.personal_root and ident in REJECT: accepted=False; row['reason']=REJECT[ident]
                row['status']='accepted' if accepted else 'rejected'
                if accepted:
                    with Image.open(candidate) as c:
                        hist=c.getchannel('A').histogram(); row['alphaPixels']=dict(clear=hist[0],soft=sum(hist[1:-1]),opaque=hist[255]); row['dimensions']=list(c.size)
                        row['rgbMatchesSource']=c.convert('RGB').tobytes()==original.convert('RGB').tobytes()
                        if not row['rgbMatchesSource'] or not hist[0] or not hist[255]: raise RuntimeError('Invalid matte: '+ident)
                    candidate.replace(derivative); row['outputSha256']=digest(derivative)
                else: derivative.unlink(missing_ok=True); row['alphaPixels']=None
            row['sourceSha256After']=digest(src); row['sourceUnchanged']=source_hash==row['sourceSha256After']; assert row['sourceUnchanged']
            row['cpuSeconds']=round(time.process_time()-cpu+row['workerCpuSeconds'],4); row['wallSeconds']=round(time.perf_counter()-start,4)
            save_json(manifest,row)
        rows.append(row); print(ident,row['status'],row['reason'],flush=True)
        if args.preview:
            if row['status']=='accepted':
                with Image.open(derivative) as cut: tiles.append(tile(original,cut,ident))
            else: tiles.append(tile(original,None,ident))
    if args.preview and rows:
        args.preview.mkdir(parents=True,exist_ok=True)
        sheets=[]
        for index in range(0,len(tiles),10):
            chunk=tiles[index:index+10]; sheet=Image.new('RGB',(1080,177*((len(chunk)+1)//2)),'white')
            for i,t in enumerate(chunk): sheet.paste(t,(i%2*540,i//2*177))
            name='cutout-comparison-%02d.jpg'%(index//10+1); sheet.save(args.preview/name,quality=91); sheets.append(name)
        save_json(args.preview/'cutout-audit.json',dict(version=VERSION,method='Qt connected-frame mask or validated native alpha; source RGB unchanged',modelDecision='No ONNX weights or runtime needed. Third-party model code, weights and training data require separate license review. Neural CPU cost not benchmarked.',counts=dict(Counter(r['status'] for r in rows)),missingAccessorySubtypes=sorted(set(['围巾','眼镜','腰带','发饰','其他配饰'])-{r['category'] for r in rows}) if not args.personal_root else [],cpuSeconds=sum(r['cpuSeconds'] for r in rows),comparisonSheets=sheets,items=rows))


if __name__=='__main__': main()
