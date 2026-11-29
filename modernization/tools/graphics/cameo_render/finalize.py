"""finalize -- write the chosen candidate of every cameo as <SHPNAME>.png, the three proof sheets, backdrops.png and README.md."""
import os, sys, json, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import cameolib as cl, specs, themes, voxset as vs

OUT = cl.OUT
CAND = os.path.join(OUT, '_cand')
HERE = os.path.dirname(os.path.abspath(__file__))
CHOICES = os.path.join(HERE, 'choices.json')
W, H = 256, 192

SUBJECT = dict(
    APCH='Harpy (Nod attack helicopter)', APC='Amphibious APC', APWR='Advanced Power Plant', ARTY='Artillery', BGGY='Attack Buggy',
    BRRK='GDI Barracks', CHAM='Mutant Hijacker', CHEM='Chemical Missile (super weapon)', CLCK='Stealth Generator', CRRY='Orca Transport',
    CYBC='Cyborg Commando', CYBI='Cyborg', CYCL='Attack Cycle', DETN='Hunter-Seeker (special)', E1='Light Infantry', E2='Disc Thrower',
    E4='Rocket Infantry', EMP='EMP Cannon', ENGN='Engineer', FIX='Service Depot', FSD='Firestorm Generator', FSP='Firestorm Wall Section',
    FSTD='Firestorm Defense (super weapon)', GAT2='GDI Gate (B)', GATE='GDI Gate (A)', GOST='Ghost Stalker', HAND='Hand of Nod',
    HARV='Tiberium Harvester', HELI='GDI Helipad', HMEC='Mammoth Mk.II', HOVR='Hover MLRS', IONC='Ion Cannon (super weapon)',
    JJET='Jumpjet Infantry', JUGG='Juggernaut', LASR='Laser Fence Post', LIMP='Limpet Drone', LITE='Light Post', LPST='Mobile Sensor Array',
    MCV='Mobile Construction Vehicle', MEDI='Medic', MEMP='Mobile EMP', MLTI='Multi-Missile (super weapon)', MMCH='Titan',
    MSSL='Missile Silo', MSTL='Mobile Stealth Generator', MUTC='Mutants (three portraits)', MWAR='Mobile War Factory',
    NGA2='Nod Gate (B)', NGAT='Nod Gate (A)', NHPD='Nod Helipad', NPWR='Nod Power Plant', NRAD='Nod Radar', NSPT='Light Tower (Nod)',
    NTCH='Nod Tech Center', NWAL='Nod Wall', NWEP='Nod War Factory', OBLI='Obelisk of Light', OBMB='Orca Bomber', ORCA='Orca Fighter',
    OTRN='Carryall', PAVE='Pavement', PLT='Nod Laser turret', PLUG='GDI Upgrade Center', PODS='Drop Pod (super weapon)',
    POWR='GDI Power Plant', PRO='Banshee', PULS='E.M. Pulse (super weapon)', RAD1='Radar plug upgrade 1', RAD2='Radar plug upgrade 2',
    RAD3='Radar plug upgrade 3', RADR='GDI Radar', RBOT='Mobile Repair Vehicle', REAP='Cyborg Reaper', REF='Tiberium Refinery',
    SAM='Nod SAM Site', SAPC='Subterranean APC', SBAG='Sandbags', SILO='Tiberium Silo', SMCH='Wolverine', SONI='Disruptor',
    SPOT='Light Tower (GDI)', STNK='Stealth Tank', SUBT="Devil's Tongue", TECH='GDI Tech Center', TICK='Tick Tank', TMPL='Temple of Nod',
    TOWR='Component Tower', TURB='Turbine upgrade', TWR1='Vulcan Cannon upgrade', TWR2='RPG upgrade', TWR3='SAM upgrade', UMAG='Umagon',
    WALL='Concrete Wall', WAST='Tiberium Waste Facility', WEAP='GDI War Factory', WEAT='Chem Spray Infantry', WEED='Weed Eater')

METHOD_LABEL = dict(vox='voxel render', spr='game sprite', proc='procedural render', alt='original on new backdrop')
THEME_LABEL = dict(gdi='GDI', nod='Nod', forgotten='Forgotten / neutral')


def font(sz, bold=False):
    for f in ((r'C:\Windows\Fonts\segoeuib.ttf' if bold else r'C:\Windows\Fonts\segoeui.ttf'), r'C:\Windows\Fonts\arial.ttf'):
        if os.path.exists(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()


def load_choices():
    return json.load(open(CHOICES)) if os.path.exists(CHOICES) else {}


def default_method(cam):
    if cam in vs.VOXCAMEOS:
        return 'vox'
    return 'spr' if os.path.exists(os.path.join(CAND, cam + '_spr.png')) else 'alt'


def backdrops_sheet():
    notes = dict(
        gdi='GDI: cool steel and amber. Hangar wall with panel seams and a golden rim light along the top, plated parade-ground floor with an amber lane.',
        nod='Nod: dark volcanic basalt, deep red glow from behind and below, cracked floor with dim red seams, a very faint hex and scan-line motif.',
        forgotten='Forgotten / neutral: weathered concrete slabs with rain streaks, Tiberium green haze, crystal spurs at the sides, cracked floor seeping green.')
    tiles = []
    f = font(15); fb = font(20, True); fs = font(13)
    pad = 14; cols = 2
    cw = W * 2; chh = H * 2
    sheet = Image.new('RGB', (pad + cols * (cw + pad), 70 + 3 * (chh + 62) + pad), (24, 26, 30))
    d = ImageDraw.Draw(sheet)
    d.text((pad, 12), 'Faction backdrops for the 256x192 cameo set (procedural, no borrowed images)', fill=(255, 255, 255), font=fb)
    d.text((pad, 40), 'Same framing rules for all: horizon at 52 percent, soft pool of light behind the subject, vignette, floor brighter toward the viewer, low contrast. Shown at 2x.',
           fill=(190, 190, 190), font=fs)
    y = 70
    for th in ('gdi', 'nod', 'forgotten'):
        d.text((pad, y), notes[th], fill=(255, 215, 90), font=fs)
        for ci, kind in enumerate(('ground', 'sky')):
            img, hz = themes.make(th, kind)
            im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).resize((cw, chh), Image.LANCZOS)
            x = pad + ci * (cw + pad)
            sheet.paste(im, (x, y + 22))
            d.text((x + 6, y + 26), '%s (%s)' % (THEME_LABEL[th], 'ground: units, structures, infantry, super weapons, upgrades' if kind == 'ground' else 'sky: aircraft'), fill=(255, 255, 255), font=fs)
        y += chh + 62
    sheet.save(os.path.join(OUT, 'backdrops.png'))


def proof(theme_key, fname, cams, ch):
    f = font(14); fb = font(15, True); fs = font(12)
    cols = 2; gap = 10; margin = 12; head = 64
    cellw = W * 2 + gap; cellh = H + 44
    rows = (len(cams) + cols - 1) // cols
    sheet = Image.new('RGB', (margin * 2 + cols * cellw + (cols - 1) * 14, head + rows * (cellh + 10) + 8), (24, 26, 30))
    d = ImageDraw.Draw(sheet)
    d.text((margin, 10), 'Cameo proof sheet: %s (%d cameos)' % (theme_key, len(cams)), fill=(255, 255, 255), font=font(20, True))
    d.text((margin, 38), 'Each pair: original 64x48 at 4x nearest (what the HUD shows today) | new 256x192.  Label: SHP name, subject, method, grade.', fill=(190, 190, 190), font=fs)
    gcol = dict(good=(120, 220, 130), acceptable=(240, 200, 90), weak=(240, 110, 100))
    for i, c in enumerate(cams):
        r, k = divmod(i, cols)
        x = margin + k * (cellw + 14); y = head + r * (cellh + 10)
        o = cl.orig_cameo(c).resize((W, H), Image.NEAREST)
        n = Image.open(os.path.join(OUT, c + '.png')).convert('RGB')
        sheet.paste(o, (x, y)); sheet.paste(n, (x + W + gap, y))
        m = ch[c]
        d.text((x, y + H + 2), '%s   %s' % (c[:-4] + 'ICON', SUBJECT[c[:-4]]), fill=(255, 255, 255), font=fb)
        d.text((x, y + H + 22), 'method: %s' % METHOD_LABEL[m['method']], fill=(200, 200, 200), font=f)
        d.text((x + 250, y + H + 22), 'grade: %s' % m['grade'], fill=gcol[m['grade']], font=f)
    sheet.save(os.path.join(OUT, fname))


def run():
    ch = load_choices()
    full = {}
    for c in cl.CAMEOS:
        e = dict(ch.get(c, {}))
        e.setdefault('method', default_method(c)); e.setdefault('grade', 'acceptable'); e.setdefault('note', '')
        full[c] = e
        src = os.path.join(CAND, '%s_%s.png' % (c, e['method']))
        shutil.copyfile(src, os.path.join(OUT, c + '.png'))
    backdrops_sheet()
    for key, fn in (('gdi', 'proof_gdi.png'), ('nod', 'proof_nod.png'), ('forgotten', 'proof_other.png')):
        cams = [c for c in cl.CAMEOS if specs.THEME[c] == key]
        proof('GDI theme' if key == 'gdi' else 'Nod theme' if key == 'nod' else 'Forgotten / neutral theme (shared items, mutants)', fn, cams, full)
    write_readme(full)
    print('written', len(full))


def write_readme(full):
    n = {g: sum(1 for e in full.values() if e['grade'] == g) for g in ('good', 'acceptable', 'weak')}
    m = {k: sum(1 for e in full.values() if e['method'] == k) for k in METHOD_LABEL}
    lines = []
    A = lines.append
    A('# Full cameo set (256x192, 4x the original)\n')
    A('All 97 sidebar cameos, one PNG per SHP name (`<SHPNAME>.png`, RGB 256x192) on a per-faction procedural backdrop. '
      'Proof sheets: `proof_gdi.png`, `proof_nod.png`, `proof_other.png` (original at 4x nearest beside the new one, labelled). Backdrops alone: `backdrops.png`.\n')
    A('Nothing was installed into the game and no engine source, game data or SUN.INI was touched; this folder and `tools\\graphics\\cameo_render\\` are the only things written. '
      'No generative or AI image model was used: voxel rendering, compositing and classical resampling (Scale2x, sharp-bilinear) only.\n')
    A('## Summary\n')
    A('| | count |\n|---|---|')
    for k, lab in METHOD_LABEL.items():
        A('| %s | %d |' % (lab, m[k]))
    A('| grade good | %d |\n| grade acceptable | %d |\n| grade weak | %d |\n' % (n['good'], n['acceptable'], n['weak']))
    A(open(os.path.join(HERE, 'readme_body.md'), encoding='utf-8').read() if os.path.exists(os.path.join(HERE, 'readme_body.md')) else '')
    A('## Every cameo\n')
    A('Grades: **good** = reads as the original subject, clean, and could ship; **acceptable** = usable, with a visible limit named in the note; **weak** = would be better replaced or reworked.\n')
    for th, label in (('gdi', 'GDI theme'), ('nod', 'Nod theme'), ('forgotten', 'Forgotten / neutral theme')):
        A('### %s\n' % label)
        A('| SHP | subject | method | grade | why |\n|---|---|---|---|---|')
        for c in cl.CAMEOS:
            if specs.THEME[c] != th:
                continue
            e = full[c]
            A('| %s | %s | %s | %s | %s |' % (c[:-4] + 'ICON', SUBJECT[c[:-4]], METHOD_LABEL[e['method']], e['grade'], e['note'].replace('|', '/')))
        A('')
    open(os.path.join(OUT, 'README.md'), 'w', encoding='utf-8').write('\n'.join(lines))


if __name__ == '__main__':
    run()
