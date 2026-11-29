"""Structures / terrain / overlays / animations / interface lane of the abandoned-asset sweep.

Extracts every item of the lane into modernization/assets/abandoned/structures/<NAME>/ (raw
files under their real names; an unresolved file keeps <container>__<ID>.<ext>) and writes a
PNG frame sheet beside each sprite, in the palette of its theater or use. Read only on the
game: every byte comes from the archives through mix_index.json, sha1 checked.

  py -I structures_lane.py            (all items)
  py -I structures_lane.py GTCOMM ... (only these items)
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import abandoned_render as R
import extract_abandoned as X

OUT = os.path.join(R.ALLOWED, 'structures')

PAL = {'UT': 'UNITTEM.PAL', 'US': 'UNITSNO.PAL', 'IT': 'ISOTEM.PAL', 'IS': 'ISOSNO.PAL', 'T': 'TEMPERAT.PAL',
       'S': 'SNOW.PAL', 'ANIM': 'ANIM.PAL', 'CAMEO': 'CAMEO.PAL', 'PAL': 'PALETTE.PAL', 'MOUSE': 'MOUSEPAL.PAL',
       'SIDE': 'SIDEBAR.PAL', 'GLOGO': 'GDILOGO.PAL', 'NLOGO': 'NODLOGO.PAL', 'GTARG': 'GDITARGET.PAL', 'NTARG': 'NODTARGET.PAL', 'DROP': 'DROPSHIP.PAL'}

E1 = 'EXPAND01.MIX/'
TS = 'TIBSUN.MIX/'
CQ = TS + 'CONQUER.MIX'

# name -> list of (container, ident, palettes, extra options)
ITEMS = {
    'GTCOMM': [(E1 + 'ISOTEMP.MIX', 'GTCOMMMK.SHP', ['UT'], {}),
               (E1 + 'ISOTEMP.MIX', 'GTRADRMK.SHP', ['UT'], {'compare_only': True, 'frames': [0, 5, 10, 15, 19, 25]}),
               (E1 + 'TEMPERAT.MIX', 'GTRADR.SHP', ['UT'], {'compare_only': True})],
    'GADROP_DROPSHIP_BAY': [(E1 + 'TEMPERAT.MIX', 'GTDROP.SHP', ['UT'], {}),
                            (E1 + 'ISOTEMP.MIX', 'GTDROPMK.SHP', ['UT'], {}),
                            (E1 + 'TEMPERAT.MIX', 'GTDROP_A.SHP', ['UT'], {}),
                            (E1 + 'TEMPERAT.MIX', 'GTDROP_B.SHP', ['UT'], {}),
                            (CQ, 'GBAYICON.SHP', ['CAMEO'], {})],
    'TRACKTUNNEL': [(E1 + 'ISOTEMP.MIX', 'TRTUNN0%d.TEM' % i, ['IT', 'T'], {}) for i in range(1, 5)] +
                   [(TS + 'ISOSNOW.MIX', 'TRTUNN0%d.SNO' % i, ['IS', 'S'], {}) for i in range(1, 5)],
    'ISHORE_TEM': [('tmpset', E1 + 'ISOTEMP.MIX', ['ISHORE%02d.TEM' % i for i in range(1, 49)], ['IT', 'IS']),
                   ('tmpset', TS + 'ISOSNOW.MIX', ['ISHORE%02d.SNO' % i for i in range(1, 49)], ['IS'], {'compare_only': True})],
    'CLIFF41_42_TEM': [('tmpset', E1 + 'ISOTEMP.MIX', ['CLIFF34.TEM', 'CLIFF34A.TEM', 'CLIFF41.TEM', 'CLIFF42.TEM'], ['IT'],
                        {'extract_only': ['CLIFF41.TEM', 'CLIFF42.TEM']})],
    'TUNNEX01_TS': [('tmpset', TS + 'ISOTEMP.MIX', ['TUNNEX01.TEM'], ['IT'], {}),
                    ('tmpset', E1 + 'ISOTEMP.MIX', ['TUNNEX01.TEM'], ['IT'], {'compare_only': True})],
    'BTIB': [(E1 + 'TEMPERAT.MIX', 'BTIB0%d.TEM' % i, ['T'], {}) for i in range(1, 4)] +
            [(E1 + 'SNOW.MIX', 'BTIB0%d.SNO' % i, ['S'], {}) for i in range(1, 4)],
    'RA_ORE_GEMS': [(E1 + 'TEMPERAT.MIX', n, ['T'], {}) for n in ['GOLD01.TEM', 'GOLD02.TEM', 'GOLD03.TEM', 'GOLD04.TEM',
                                                                  'GEM01.TEM', 'GEM02.TEM', 'GEM03.TEM', 'GEM04.TEM']] +
                   [(E1 + 'SNOW.MIX', n, ['S'], {}) for n in ['GOLD01.SNO', 'GOLD02.SNO', 'GOLD03.SNO', 'GOLD04.SNO',
                                                              'GEM01.SNO', 'GEM02.SNO', 'GEM03.SNO', 'GEM04.SNO']],
    'RA_HBOX': [(E1 + 'TEMPERAT.MIX', 'HBOX.TEM', ['UT', 'T'], {}), (E1 + 'TEMPERAT.MIX', 'HBOXMAKE.TEM', ['UT'], {}),
                (E1 + 'SNOW.MIX', 'HBOX.SNO', ['US'], {}), (E1 + 'SNOW.MIX', 'HBOXMAKE.SNO', ['US'], {})],
    'RA_MSLO': [(E1 + 'TEMPERAT.MIX', 'MSLO.TEM', ['UT'], {}), (E1 + 'TEMPERAT.MIX', 'MSLOMAKE.TEM', ['UT'], {}),
                (E1 + 'SNOW.MIX', 'MSLO.SNO', ['US'], {}), (E1 + 'SNOW.MIX', 'MSLOMAKE.SNO', ['US'], {})],
    'RA_GAP': [(E1 + 'SNOW.MIX', 'GAP.SHP', ['US'], {}), (TS + 'ISOSNOW.MIX', 'GAPMAKE.SHP', ['US'], {})],
    'RA_MINE': [(E1 + 'TEMPERAT.MIX', 'MINE.TEM', ['T', 'UT'], {}), (E1 + 'SNOW.MIX', 'MINE.SNO', ['S'], {})],
    # animations and effects
    'BURN_SML': [(CQ, n, ['ANIM'], {}) for n in ['BURN-S.SHP', 'BURN-M.SHP', 'BURN-L.SHP']],
    'FIRE4': [(CQ, 'FIRE4.SHP', ['ANIM'], {})],
    'CLDRNG': [(CQ, n, ['ANIM'], {}) for n in ['CLDRNGL1.SHP', 'CLDRNGL2.SHP', 'CLDRNGMD.SHP', 'CLDRNGSM.SHP']],
    'DIRTEXPL': [(CQ, 'DIRTEXPL.SHP', ['ANIM'], {})],
    'HEALONE': [(CQ, 'HEALONE.SHP', ['ANIM'], {})],
    'INFDIE': [(CQ, 'INFDIE.SHP', ['ANIM', 'UT'], {})],
    'METLTRAL': [(CQ, 'METLTRAL.SHP', ['ANIM'], {})],
    'MLTIMISL': [(CQ, 'MLTIMISL.SHP', ['ANIM'], {})],
    'SMOKLAND': [(CQ, 'SMOKLAND.SHP', ['ANIM'], {})],
    'STEAMPUF': [(CQ, 'STEAMPUF.SHP', ['ANIM'], {})],
    'TREESPRD': [(CQ, 'TREESPRD.SHP', ['ANIM', 'T'], {})],
    'TWINKLE': [(CQ, n, ['ANIM'], {}) for n in ['TWINKLE1.SHP', 'TWINKLE2.SHP', 'TWINKLE3.SHP']],
    'WAKE1': [(TS + 'TEM.MIX', 'WAKE1.SHP', ['ANIM', 'T'], {}), (TS + 'SNO.MIX', 'WAKE1.SHP', [], {'as': 'SNO.MIX__WAKE1.SHP'})],
    'CTDAM_ANIMS': [(E1 + 'ISOTEMP.MIX', 'CTDAM_A.SHP', ['UT', 'T'], {}), (E1 + 'ISOTEMP.MIX', 'CTDAM_B.SHP', ['UT', 'T'], {})],
    'GAFIRE_A': [(E1 + 'TEMPERAT.MIX', 'GTFIRE_A.SHP', ['UT'], {}), (E1 + 'SNOW.MIX', 'GAFIRE_A.SHP', ['US'], {})],
    'NAMISL_A': [(E1 + 'TEMPERAT.MIX', 'NTMISL_A.SHP', ['UT'], {}), (E1 + 'SNOW.MIX', 'NAMISL_A.SHP', ['US'], {})],
    'NAPULS_A': [(E1 + 'TEMPERAT.MIX', 'NTPULS_A.SHP', ['UT'], {}), (E1 + 'SNOW.MIX', 'NAPULS_A.SHP', ['US'], {})],
    'PATRIOT': [(CQ, 'PATRIOT.SHP', ['ANIM', 'UT'], {})],
    'FLAK': [(CQ, 'FLAK.SHP', ['ANIM'], {})],
    'W_PIFF': [(CQ, 'W_PIFF.SHP', ['ANIM'], {})],
    '50CAL': [(CQ, '50CAL.SHP', ['ANIM', 'UT'], {})],
    'REDSMOKE': [(CQ, 'LREDSMK1.SHP', ['ANIM'], {}), (CQ, 'SREDSMK1.SHP', ['ANIM'], {})],
    'FLAMTHRO': [(CQ, 'FLAMTHRO.SHP', ['ANIM'], {})],
    'AB147FD5': [(CQ, 'AB147FD5', ['ANIM', 'PAL', 'UT'], {'as': 'TIBSUN.MIX__CONQUER.MIX__AB147FD5.shp'})],
    # interface
    'FACTICON': [(CQ, 'FACTICON.SHP', ['CAMEO'], {}),
                 (E1 + 'TEMPERAT.MIX', 'GTCNST.SHP', ['UT'], {'compare_only': True, 'frames': [0]}),
                 (E1 + 'TEMPERAT.MIX', 'GTWEAP.SHP', ['UT'], {'compare_only': True, 'frames': [0]}),
                 (CQ, 'WEAPICON.SHP', ['CAMEO'], {'compare_only': True}),
                 (TS + 'SIDEC01.MIX', 'MCVICON.SHP', ['CAMEO'], {'compare_only': True})],
    'CUT_SW_CAMEOS': [(CQ, n, ['CAMEO'], {}) for n in ['METRICON.SHP', 'BATRICON.SHP', 'MUTCICON.SHP', 'SEEKICON.SHP']],
    'CELLSEL': [(CQ, 'CELLSEL.SHP', ['PAL', 'ANIM'], {})],
    'HLIGHT': [(CQ, 'HLIGHT.SHP', ['PAL', 'ANIM'], {})],
    'ARROW': [(CQ, 'ARROW.SHP', ['PAL', 'MOUSE'], {})],
    'EBTN': [(CQ, 'EBTN-UP.SHP', ['PAL', 'SIDE'], {}), (CQ, 'EBTN-DN.SHP', ['PAL', 'SIDE'], {})],
    'E_ENHN': [(CQ, 'E_ENHN.SHP', ['PAL', 'SIDE'], {})],
    'SHIP': [(CQ, 'SHIP.SHP', ['PAL', 'UT', 'CAMEO'], {})],
    'SELECT_TS': [(CQ, 'SELECT.SHP', ['PAL'], {}),
                  (E1 + 'ECACHE01.MIX', 'SELECT.SHP', ['PAL'], {'compare_only': True})],
    'TITLE_TS': [(TS + 'LOCAL.MIX', 'TITLE.PCX', ['pcx'], {}),
                 ('EXPAND01.MIX', 'TITLE.PCX', ['pcx'], {'compare_only': True})],
    'E83FCE15': [('WDT.MIX', 'E83FCE15', ['GTARG', 'NTARG'], {'as': 'WDT.MIX__E83FCE15.shp'})],
    'A1_LOADOUT_ART': [(TS + 'CACHE.MIX', n, ['DROP'], {}) for n in ['LOADOUT.SHP', 'PILOTLIT.SHP', 'DROPUP.SHP', 'DROPDOWN.SHP', 'DROPSHIP.PAL']] +
                      [(TS + 'LOCAL.MIX', n, ['DROP'], {}) for n in ['DROP0001.SHP', 'DROP0002.SHP', 'DROP0003.SHP',
                                                                     'DGREEN1.SHP', 'DGREEN2.SHP', 'DGREEN3.SHP', 'DGREEN4.SHP']] +
                      [(CQ, 'XXICON.SHP', ['CAMEO'], {})],
}

_pal_cache = {}


def pal(key):
    if key not in _pal_cache:
        _pal_cache[key] = R.load_palette(PAL[key])
    return _pal_cache[key]


def do_item(name, log):
    d = os.path.join(OUT, name)
    os.makedirs(d, exist_ok=True)
    for spec in ITEMS[name]:
        if spec[0] == 'tmpset':
            _, cont, names, pals = spec[:4]
            opt = spec[4] if len(spec) > 4 else {}
            datas = []
            for n in names:
                r, data = R.read_record(cont, n)
                datas.append((n, data))
                if opt.get('compare_only'):
                    continue
                if 'extract_only' in opt and n not in opt['extract_only']:
                    continue
                X.extract(cont, n, out=d, as_name=opt.get('as'), quiet=True)
                log.append('%s %s %s %d' % (name, cont, n, len(data)))
            for p in pals:
                tag = (cont.replace('/', '__') + '_') if opt.get('compare_only') or opt.get('as') else ''
                fn = '%s%s_%s.png' % (tag, names[0].split('.')[0] if len(names) == 1 else name, PAL[p].split('.')[0])
                R.tmp_sheet(datas, pal(p), os.path.join(d, fn), '%s %s in %s' % (name, cont, PAL[p]))
            continue
        cont, ident, pals, opt = spec
        r, data = R.read_record(cont, ident)
        if not opt.get('compare_only'):
            X.extract(cont, ident, out=d, as_name=opt.get('as'), quiet=True)
            log.append('%s %s %s %d' % (name, cont, opt.get('as') or r.get('name') or ident, len(data)))
        base = (opt.get('as') or r.get('name') or ident).replace('.', '_')
        if opt.get('compare_only'):
            base = cont.replace('/', '__') + '__' + base + '_compare'
        for p in pals:
            out = os.path.join(d, '%s_%s.png' % (base, 'pcx' if p == 'pcx' else PAL[p].split('.')[0]))
            if p == 'pcx':
                R.pcx_preview(data, out)
            elif r['type'] == 'SHP':
                R.shp_sheet(data, pal(p), out, '%s (%s) %dx%d %d frames, %s' % (
                    r.get('name') or ident, cont, r['info']['width'], r['info']['height'], r['info']['frames'], PAL[p]),
                    shadow_half=p in ('UT', 'US') and r['info']['frames'] % 2 == 0 and r['info']['frames'] > 1,
                    frames=opt.get('frames'))
            elif r['type'] == 'PAL':
                from PIL import Image
                pl = R.load_palette(ident, cont)
                im = Image.new('RGB', (16, 16))
                im.putdata(pl)
                im.resize((256, 256), Image.NEAREST).save(R.safe_path(out))


def main():
    names = sys.argv[1:] or list(ITEMS)
    log = []
    for n in names:
        do_item(n, log)
        print('done', n)
    with open(os.path.join(OUT, '_extract_log.txt'), 'a') as f:
        f.write('\n'.join(log) + '\n')


if __name__ == '__main__':
    main()
