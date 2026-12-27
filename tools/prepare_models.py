#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Assemble and package upstream models using their original NCD/KML sources."""
import argparse
import gzip
import json
import re
import shutil
import subprocess
from pathlib import Path
import xml.etree.ElementTree as ET

import layouts
import prepared_tree

ROOT = Path(__file__).resolve().parents[1]
def stock_art_available(root=ROOT):
    from source_policy import STOCK_ART_NOTICE
    return not (root / STOCK_ART_NOTICE).is_file()

# Firmware a model can run besides its own (the Q2, 0.16): each is built from
# ncd/**/<name>.ncd.tmpl into <name>.ncd beside the model's NCD, in every folder
# that holds one, so any skin or face of the model runs any of its firmware
# (native/firmware.h). Max is the 15C-192 patch (15.2 mode's memory). The 01's is
# the patent (prototype) microcode, imported like its own.
FIRMWARE={'12c':('12c-improved',),'15c':('15c-ce','15c-192'),'16c':('16c-extended','16c-plus'),'35':('35-early',),'45':('45-early',),
          '01':('01-patent',),'80':('80-regular',)}
# The LP boards (Woodstock and Spice) execute the same ACT instructions. Give its definition its own
# state identity and preserve model-specific ACT bits (including 25C CMOS RAM).
LP_MODELS = ('21', '22', '25', '25c', '27', '29c', '31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c')
FIRMWARE.update({model: (model + '-lp',) for model in LP_MODELS})

def build_lp(model, dest):
    base = (dest / (model + '.ncd')).read_text()
    def mark(match):
        root = match.group()
        flags = re.search(r' arch_variant="(\d+)"', root)
        value = 128 | (int(flags[1]) if flags else 0)
        if flags:
            root = root[:flags.start()] + root[flags.end():]
        return root[:-1] + f' arch_variant="{value}">'
    lp, count = re.subn(r'<calcdef\s[^>]*>', mark, base, count=1)
    if count != 1:
        raise ValueError(f'{model}: missing calculator definition')
    (dest / (model + '-lp.ncd')).write_text(lp)

# The 15C-192 and 16C Extended are firmware of the 15C and 16C now (FIRMWARE
# above, native/firmware.h), not models: no folder, models.json entry or
# adaptive face of their own. The 35-early and 45-early too.
RETIRED_MODELS={'15c-192','16c-extended','35-early','45-early'}
def run(args,cwd=None):
    result=subprocess.run([str(a) for a in args],cwd=cwd,text=True,capture_output=True)
    if result.returncode:
        raise RuntimeError(' '.join(map(str,args))+'\n'+result.stdout[-4000:]+result.stderr[-4000:])
    return result.stdout+result.stderr

def face_size(path):
    """A face file's design size (native/face.c: size W H)."""
    m=re.search(r'^size[ \t]+([0-9.]+)[ \t]+([0-9.]+)',path.read_text(),re.M)
    if not m:raise SystemExit(f'{path}: no size line')
    return float(m.group(1)),float(m.group(2))

def stage_images(model,folder,text,dest):
    """Copy every image a KML names (found in its folder or an ancestor up to
    nui/) into dest, and return the KML text naming them by basename."""
    for name in set(re.findall(r'\bimage\s+"([^"\n]+)"',text)):
        image=None
        for ancestor in [folder,*folder.parents]:
            if (ancestor/name).is_file():image=ancestor/name;break
            if ancestor==ROOT/'nui':break
        if image is None:raise FileNotFoundError(f'{model}: missing image {name}')
        basename=Path(name).name
        shutil.copyfile(image,dest/basename)
        text=text.replace('"'+name+'"','"'+basename+'"')
    return text

def hp80_regular(source, folder):
    """Assemble the six instruction differences in Teenix's cal80.pfl on the same hardware.
    Leave the original listing and its 80.obj intact for 80.ncd and saved calculators."""
    text = source.read_text()
    changes = (
        ('c -> a[x]\n\tgo to dis3\n\tno operation\n\tno operation',
         '0 -> a[x]\n\ta - c -> a[x]\n\ta - 1 -> a[xs]\n\tgo to dis3'),
        ('rtn16:\tdisplay off', 'rtn16:\tdisplay toggle'),
        ('ln29:\tc + 1 -> c[x]\n\tdisplay toggle', 'ln29:\tc + 1 -> c[x]\n\tno operation'),
    )
    for before, after in changes:
        if text.count(before) != 1:
            raise ValueError(f'{source}: HP-80 listing changed at {before!r}')
        text = text.replace(before, after)
    listing = folder / '80-regular.asm'
    listing.write_text(text)
    return listing

def build_ncd(name,dest,tools):
    """Build ncd/**/<name>.ncd.tmpl into dest/<name>.ncd; return its root."""
    regular = name == '80-regular'
    stem = '80' if regular else name
    templates=list((ROOT/'ncd').rglob(stem+'.ncd.tmpl'))
    if len(templates)!=1: raise ValueError(f'{name}: expected one NCD template')
    template=templates[0];dest.mkdir(parents=True,exist_ok=True)
    objdir=dest.parent/'.objects'/(name if regular else template.parent.name);objdir.mkdir(parents=True,exist_ok=True)
    root=ET.parse(template).getroot()
    for obj in root.findall('obj_file'):
        file=obj.text.strip();target=objdir/file;source=template.parent/file
        if file.endswith('.obj'):
            asm=source.with_suffix('.asm')
            if regular:
                asm=hp80_regular(asm,objdir)
            if asm.exists():
                run([tools/'uasm','-o',target,asm],cwd=asm.parent)
            elif source.exists():shutil.copyfile(source,target)
            else:raise FileNotFoundError(asm)
        else:shutil.copyfile(source,target)
    ncd=dest/(name+'.ncd')
    run([tools/'build_ncd',template,'--obj-path',objdir,'-o',ncd])
    data=ncd.read_bytes()
    if data[:2]==b'\x1f\x8b':ncd.write_bytes(gzip.decompress(data))
    return root

# The HP-75C's ROMs (roms/hp75/README.md): src/proc_capricorn.c loads these three.
HP75_ROMS=('SYSROM_D.BIN','ALTROM1D.BIN','MELROM_D.BIN')
def stage_hp75_roms(folder):
    """Copy the HP-75C ROMs in roms/hp75, checked against tools/hp75_roms.py, into folder,
    the plug-in ROMs (MATH, I/O, ...) with them."""
    import hp75_roms
    source=ROOT/'roms'/'hp75'
    if hp75_roms.check(source,quiet=True):
        raise ValueError('75c: roms/hp75 does not match tools/hp75_roms.py')
    folder.mkdir(parents=True,exist_ok=True)
    for name in hp75_roms.FILES:shutil.copyfile(source/name,folder/name)
    shutil.copyfile(source/'README.md',folder/'README.md')
    return True

def copy_ncds(model,ncd,folder):
    """Copy the model's NCD, and its other firmware beside it, into folder."""
    prepared_tree.link_firmware(ncd,folder/(model+'.ncd'))
    for name in FIRMWARE.get(model,()):
        prepared_tree.link_firmware(ncd.parent/(name+'.ncd'),folder/(name+'.ncd'))

def build_stock_ncd(model, dest, tools):
    if model == '75c':
        # The HP-75C: no object code in its NCD (build_ncd copies the template); its ROMs
        # (roms/hp75/README.md) go into roms/ beside it.
        root=build_ncd(model,dest,tools)
        stage_hp75_roms(dest/'roms')
    elif model == '01':
        dest.mkdir(parents=True,exist_ok=True)
        run(['python3', ROOT/'tools/import_hp01.py', ROOT/'roms/hp01/HP01.obj',
             ROOT/'roms/hp01/HP01p.obj', '--output', dest/'01.ncd'])
        root=ET.parse(dest/'01.ncd').getroot()
    else:
        root=build_ncd(model,dest,tools)
    return root


def prepare(skin,dest,tools,*,stock=True):
    model=skin.stem
    root=build_stock_ncd(model,dest,tools)
    if model == '01':
        # Its other firmware is the patent microcode.
        run(['python3', ROOT/'tools/import_hp01.py', ROOT/'roms/hp01/HP01.obj',
             ROOT/'roms/hp01/HP01p.obj', '--patent', '--output', dest/'01-patent.ncd'])
    elif model != '75c':
        if model in LP_MODELS:
            build_lp(model, dest)
        else:
            for name in FIRMWARE.get(model,()):build_ncd(name,dest,tools)
    ncd=dest/(model+'.ncd')
    entry={'id':model,'architecture':root.get('arch'),'platform':root.get('platform'),'source':str(skin.relative_to(ROOT))}
    # Friendly name shared by every frontend: the KML title,
    # e.g. "01 Calculator Watch", "15C Extended Memory".
    title=re.search(r'^\s*title\s+"([^"\n]*)"',skin.read_text(),re.M)
    if title:entry['title']=title.group(1)
    # the ROMs it loads beside its NCD (the HP-75C's): the web fetches them by this list
    if (dest/'roms').is_dir():entry['roms']=sorted(p.name for p in (dest/'roms').iterdir() if p.is_file())
    # An adaptive-only model (the reconstructed HP-95C): its stock
    # KML names no background image, because there is no bitmap skin. It is
    # offered as the packages offer every model (tools/adaptive_only.py): no
    # bitmap variants, "stock": false, its adaptive face the default.
    if not stock or not layouts.background_name(skin.read_text()):
        entry['variants']=[];entry['stock']=False
        if not stage_default_face(model,dest,ncd,entry):raise ValueError(f'{model}: no image and no adaptive face')
        return entry
    text=stage_images(model,skin.parent,skin.read_text(),dest)
    (dest/(model+'.kml')).write_text(text)
    # Deterministic opposite-orientation variant beside every model, so the
    # shipped asset set always covers both screen orientations.
    kml=dest/(model+'.kml')
    variant_text=kml.read_text()
    variant_orientation='portrait' if layouts.source_canvas(variant_text,dest)[0]>layouts.source_canvas(variant_text,dest)[1] else 'landscape'
    entry['variants']=[layouts.generate(dest,variant_orientation)]
    # Other skins of the model (the later HP-35, 2026-11-15): a template
    # <model>-<skin>.kml.in beside its KML (never taken for a model), staged as
    # <model>-<skin>/<model>.kml with its images and the model's NCD, and
    # offered as one more variant.
    for template in sorted(skin.parent.glob(model+'-*.kml.in')):
        name=template.name[len(model)+1:-len('.kml.in')]
        if not re.fullmatch(r'[a-z0-9]+',name) or name in ('landscape','portrait'):raise SystemExit(f'{template}: bad skin name')
        folder=dest.parent/(model+'-'+name)
        if folder.exists():shutil.rmtree(folder)
        folder.mkdir(parents=True)
        skin_text=stage_images(model,template.parent,template.read_text(),folder)
        if not re.search(r'^\s*model\s+"'+re.escape(model)+'"',skin_text,re.M):raise SystemExit(f'{template}: not a {model} skin')
        (folder/(model+'.kml')).write_text(skin_text)
        copy_ncds(model,ncd,folder)
        background=re.search(r'\bimage\s+"([^"\n]+)"',skin_text).group(1)
        from PIL import Image
        with Image.open(folder/background) as im:W,H=im.size
        title=re.search(r'^\s*title\s+"([^"\n]*)"',skin_text,re.M)
        entry['variants'].append({'model':model,'variant':name,'canvas':[W,H],
                                  'orientation':'portrait' if H>=W else 'landscape',
                                  'display_label':title.group(1) if title else name,
                                  'files':sorted(f.name for f in folder.iterdir())})
    # Adaptive vector face (doc/native/adaptive-skins-poc.md): staged
    # beside the model as <model>-adaptive/<model>.kml with its face, fonts and
    # the same NCD. The directory name differs from the KML stem, so it is never
    # taken for a model.
    stage_default_face(model,dest,ncd,entry)
    # 0.16: a model opens on its adaptive face unless the user saved
    # another choice; every frontend reads the default from here ("" = the
    # bitmap stock skin, for a model without an adaptive face).
    entry['default_skin']=entry['adaptive']['variant'] if entry.get('adaptive') else ''
    return entry

FACES=ROOT/'pacs/adaptive/faces'
def default_faces():
    """The default faces (FACES), {model: (folder, [variant ids in menu order])}. Each model's folder
    holds its KML, its variants' KMLs (<model>-<variant>.kml), and the faces and fonts they name."""
    manifest=ET.parse(FACES/'manifest.xml').getroot()
    return {face.get('model'):(FACES/(face.get('model')+'-adaptive'),[v.get('id') for v in face.findall('variant')])
            for face in manifest.findall('face')}

def stage_default_face(model,dest,ncd,entry):
    """Stage the model's default face (default_faces), if it has one, into entry; True if so. The face
    is <model>-adaptive/, its variants <model>-<variant>/ in the faces' own order, each with its KML
    as <model>.kml, the faces and fonts that KML names, and the model's NCDs. The files are copied
    unchanged, except that a KML without a label gets label "Default", the name the
    Variant menus show for it."""
    from verify_android_assets import skin_files
    faces=default_faces()
    if model not in faces:return False
    source,variants=faces[model]
    def read(name):
        path=source/name
        return path.read_text(encoding='utf-8') if path.is_file() else None
    def stage(stem,folder,variant):
        text=(source/(stem+'.kml')).read_text(encoding='utf-8')
        label=re.search(r'^\s*label\s+"([^"\n]*)"',text,re.M)
        if not label:
            text,n=re.subn(r'^(\s*title\s+"[^"\n]*")',lambda m:m.group(1)+'\n\tlabel "Default"',text,count=1,flags=re.M)
            if n!=1:raise SystemExit(f'{source/(stem+".kml")}: no title')
        if folder.exists():shutil.rmtree(folder)
        folder.mkdir(parents=True)
        (folder/(model+'.kml')).write_text(text,encoding='utf-8')
        for name in sorted(skin_files(text,read)):
            if not (source/name).is_file():raise FileNotFoundError(f'{model} {variant}: missing {name}')
            shutil.copyfile(source/name,folder/name)
        copy_ncds(model,ncd,folder)
        face_lines=re.findall(r'^[ \t]*face[ \t]+"([^"]+)"[ \t]*$',text,re.M)
        if not 1<=len(face_lines)<=2:raise SystemExit(f'{source/(stem+".kml")}: expected one or two face lines')
        width,height=face_size(source/face_lines[0])
        rotation='Follows Rotation' if len(face_lines)>1 else 'Horizontal' if width>=height else 'Vertical'
        return {'variant':variant,'display_label':label.group(1) if label else 'Default','rotation':rotation,
                'files':sorted(f.name for f in folder.iterdir())}
    entry['adaptive']=stage(model,dest.parent/(model+'-adaptive'),'adaptive')
    entry['appearance_variants']=[stage(model+'-'+v,dest.parent/(model+'-'+v),v) for v in variants]
    if not entry['appearance_variants']:entry.pop('appearance_variants')
    entry['default_skin']='adaptive'
    return True

def variant_lines(models):
    """variants.txt: one line per model with appearance variants, "<model> <variant>..." in their
    models.json order."""
    return ''.join(m['id']+' '+' '.join(v['variant'] for v in m['appearance_variants'])+'\n'
                   for m in sorted(models,key=lambda m:m['id']) if m.get('appearance_variants'))

# Where the bundled HP-41 module files come from, searched in this order.
MODULE_SOURCES=(ROOT/'roms/41-modules',ROOT/'ncd/41c')
def standard_modules():
    """The bundled HP-41 modules as (part, file, display name, title), in the
    order every frontend lists them: native/hp41_ports.c's np_standard_modules
    table (HP's modules first, then the third-party ones), read as
    tools/verify_android_assets.py reads the program loader's."""
    text=(ROOT/'native/hp41_ports.c').read_text()
    table=text[text.index('const np_standard_module np_standard_modules[] = {'):]
    rows=re.findall(r'\{"([^"]*)", "([^"]*)", "([^"]*)", "([^"]*)"\}',table[:table.index('};')])
    if not rows:raise RuntimeError('np_standard_modules: no rows found in native/hp41_ports.c')
    return rows
def main():
    from card_pac_assets import stage as stage_card_pacs
    from program_library import stage as stage_program_library
    from overlay_library import stage as stage_overlays

    p=argparse.ArgumentParser();p.add_argument('--output',type=Path,required=True);p.add_argument('--tools',type=Path,default=ROOT/'build/native-small');p.add_argument('--models',nargs='+',default=['all'])
    p.add_argument('--prune',action='store_true',help='replace the output tree with exactly this preparation (with --models: only those models), removing and listing every file it no longer produces (tools/prepared_tree.py)');a=p.parse_args()
    target=a.output.resolve();tools=a.tools.resolve()
    stock = stock_art_available()
    out=prepared_tree.begin(target) if a.prune else target
    out.mkdir(parents=True,exist_ok=True)
    previous=json.loads((out/'models.json').read_text()) if (out/'models.json').exists() and a.models!=['all'] else {'models':[],'failures':{}}
    models=[m for m in previous['models'] if m['id'] not in a.models];failures={k:v for k,v in previous['failures'].items() if k not in a.models}
    known={skin.stem for skin in (ROOT/'nui').rglob('*.kml')}-RETIRED_MODELS
    if a.models!=['all'] and set(a.models)-known:raise SystemExit('Unknown models: '+', '.join(sorted(set(a.models)-known)))
    for skin in sorted((ROOT/'nui').rglob('*.kml')):
        if skin.stem in RETIRED_MODELS or (a.models!=['all'] and skin.stem not in a.models):continue
        try:models.append(prepare(skin,out/skin.stem,tools,stock=stock));print('OK',skin.stem)
        except (ValueError,RuntimeError,FileNotFoundError) as e:failures[skin.stem]=str(e);print('FAILED',skin.stem,str(e).splitlines()[0])
    module_dir=out/'modules';module_dir.mkdir(exist_ok=True)
    # The modules for the HP-41 Modules window: native/hp41_ports.c
    # np_standard_modules (the HP modules and the third-party ones), in its
    # order. Provenance: roms/41-modules/README.md and ncd/41c (82143A); the
    # folder's one public provenance file is roms/MODULES-provenance.md.
    for part,file,name,title in standard_modules():
        source=next((folder/file for folder in MODULE_SOURCES if (folder/file).is_file()),None)
        if source is None:raise FileNotFoundError('np_standard_modules: no %s in %s'%(file,', '.join(str(folder) for folder in MODULE_SOURCES)))
        shutil.copyfile(source,module_dir/file)
    shutil.copyfile(ROOT/'roms/MODULES-provenance.md',module_dir/'MODULES-provenance.md')
    for name in ['COPYING','CREDITS']:shutil.copyfile(ROOT/name,out/name)
    shutil.copytree(ROOT/'LICENSES',out/'LICENSES',dirs_exist_ok=True)
    card_pacs=stage_card_pacs(ROOT/'pacs',out.parent/'cards')
    # The Program Library (HP's application books for the program loader;
    # tools/program_library.py), beside the calculators like the card libraries (cards/).
    program_library=stage_program_library(out.parent/'programs')
    # The keyboard overlays (tools/overlay_library.py), files
    # beside the calculators that View > Overlay lists from overlays/overlays.xml.
    overlays=stage_overlays(out.parent/'overlays')
    # Every bundled HP-41 module in the table's order, for the browser's module menu and packager.
    modules=[file for part,file,name,title in standard_modules()]
    (out/'models.json').write_text(json.dumps({'models':sorted(models,key=lambda m:m['id']),'failures':failures,'card_pacs':card_pacs,'program_library':program_library,'overlays':overlays,'modules':modules},indent=2)+'\n')
    # The appearance variants' menu order for Windows, which reads no JSON (native/win32_calculators.h
    # np_known_skin_orders): a model, then its variants as models.json lists them.
    (out/'variants.txt').write_text(variant_lines(models))
    if failures:
        if a.prune:prepared_tree.abandon(out)   # the old tree stays as it was
        raise SystemExit(1)
    if a.prune:prepared_tree.report(target,prepared_tree.commit(target,out))
if __name__=='__main__':main()
