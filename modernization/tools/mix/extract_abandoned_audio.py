"""Extract, decode and preview the abandoned audio of Tiberian Sun / Firestorm (read only on the game).

Usage:  py -I extract_abandoned_audio.py            (all items)
        py -I extract_abandoned_audio.py ITEM ...   (only these items)

For every item in ITEMS it writes, under modernization/assets/abandoned/audio/<ITEM>/:
  - the raw files under their real names (through extract_abandoned.extract, which checks the index sha1).
    A name held by several archives with identical bytes is written once; with different bytes every copy is
    written as <NAME>__<ARCHIVE>.AUD.
  - <file>.wav, decoded with aud_decode from modernization/tools/audio/extract_ts_voices.py (IMA ADPCM, mono 16 bit).
  - preview.png: one waveform row per file (name, length, container, words where known).
  - manifest.json: per file container, id, size, sha1, seconds, words and the source of the words.
The words come from comments in the reconstructed engine headers (vox.hh / voc.hh, OpenTS-src commit dbfbfbfa)
and from SOUND01.INI comments; nothing is transcribed by listening or by any outside service.
Nothing is written outside modernization/assets/abandoned.
"""
import json, os, re, sys, wave, hashlib, collections

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'audio'))
import extract_abandoned as XA
from extract_ts_voices import aud_decode
from PIL import Image, ImageDraw

ROOT = r'C:\Westwood\SUN'
OUT = os.path.join(XA.ALLOWED, 'audio')
SRC = os.path.join(os.environ.get('ABANDONED_SCRATCH', os.path.join(os.environ.get('TEMP', ''), 'abandoned_scan')),
                   'openTS_dbfbfbfa', 'code')
CAND = os.path.join(XA.ALLOWED, '_index', 'candidates.json')

# item -> list of (container, file name); container None = every candidate record with that name
ITEMS = collections.OrderedDict([
    ('EXPNEW_EXPLOSIONS', [('TIBSUN.MIX/SOUNDS.MIX', n + '.AUD') for n in
                           'EXPNEW02 EXPNEW04 EXPNEW08 EXPNEW16 EXPNEW17 EXPNEW18 EXPNEW19'.split()]),
    ('EXPDIRT1', [('TIBSUN.MIX/SOUNDS.MIX', 'EXPDIRT1.AUD')]),
    ('FACBLD1', [('TIBSUN.MIX/SOUNDS.MIX', 'FACBLD1.AUD')]),
    ('WRONG1', [('TIBSUN.MIX/SOUNDS.MIX', 'WRONG1.AUD')]),
    ('DEDGIRL3', [('TIBSUN.MIX/SOUNDS.MIX', 'DEDGIRL3.AUD')]),
    ('DEDMAN4_DEDMAN5_OLD_TAKES', [('TIBSUN.MIX/SOUNDS.MIX', 'DEDMAN4.AUD'), ('TIBSUN.MIX/SOUNDS.MIX', 'DEDMAN5.AUD'),
                                   ('EXPAND01.MIX/SOUNDS01.MIX', 'DEDMAN4.AUD'), ('EXPAND01.MIX/SOUNDS01.MIX', 'DEDMAN5.AUD')]),
    ('COREFIR1', [('EXPAND01.MIX/SOUNDS01.MIX', 'COREFIR1.AUD')]),
    ('MOBEMP1', [('EXPAND01.MIX/SOUNDS01.MIX', 'MOBEMP1.AUD')]),
    ('MSG1', [('EXPAND01.MIX/SOUNDS01.MIX', 'MSG1.AUD')]),
    ('MAPSEL_MOUSEON_MOUSEOFF', [(None, 'MOUSEON.AUD'), (None, 'MOUSEOFF.AUD')]),
    ('CLKTARG', [(None, 'CLKTARG.AUD')]),
    ('GUN11', [('SCORES.MIX', 'GUN11.AUD')]),
    ('WDT_VOICEOVERS', [('WDTVOX.MIX', n) for n in
                        '00-W028.V00 00-W030.V00 01-W006.V01 01-W014.V01 01-W034.V01'.split()]),
    ('INF_VOICE_15-I002', [('TIBSUN.MIX/SOUNDS.MIX', '15-I002.AUD')]),
    ('CTECH_VOICE_70-N012', [('EXPAND01.MIX/SOUNDS01.MIX', '70-N012.AUD')]),
    ('ELECTRO1_DROPPED', [('TIBSUN.MIX/SOUNDS.MIX', 'ELECTRO1.AUD')]),
    ('A9_SPEECH', 'A9'),
])

SHORT = {'TIBSUN.MIX/SPEECH01.MIX': 'SPEECH01', 'TIBSUN.MIX/SPEECH02.MIX': 'SPEECH02',
         'EXPAND01.MIX/E01VOX01.MIX': 'E01VOX01', 'EXPAND01.MIX/E01VOX02.MIX': 'E01VOX02',
         'TIBSUN.MIX/SOUNDS.MIX': 'SOUNDS', 'EXPAND01.MIX/SOUNDS01.MIX': 'SOUNDS01',
         'TIBSUN.MIX/SIDENC01.MIX': 'SIDENC01', 'TIBSUN.MIX/SIDENC02.MIX': 'SIDENC02'}


def header_comments():
    """file base name -> (enum, comment, header) from vox.hh and voc.hh."""
    out = {}
    for hdr in ('vox.hh', 'voc.hh'):
        p = os.path.join(SRC, hdr)
        if not os.path.exists(p):
            continue
        for line in open(p, encoding='latin-1'):
            m = re.match(r'\s*/\*\s*([\w-]+)\s*\*/\s*(\w+),?\s*(?:///\s*(.*))?', line)
            if m:
                out[m.group(1).upper()] = (m.group(2), (m.group(3) or '').strip(), hdr)
    return out


def ini_comments():
    """sound name -> comment from the [SoundList] of SOUND01.INI as shipped (read from the archive)."""
    out = {}
    for rec in XA.records():
        if rec.get('name') == 'SOUND01.INI':
            data = XA.L.Src(os.path.join(ROOT, rec['top_file'])).read(rec['offset'], rec['size']).decode('latin-1')
            for line in data.splitlines():
                m = re.match(r'\s*\d+\s*=\s*([\w-]+)\s*;\s*(.+)', line)
                if m:
                    out[m.group(1).upper()] = m.group(2).strip()
    return out


def rec_for(container, name):
    fid = XA.L.tsid(name)
    return [r for r in XA.find(fid) if container is None or r['container'].upper() == container.upper()]


def wave_png(rows, path):
    W, RH, LH = 900, 60, 16
    img = Image.new('RGB', (W, max(1, len(rows)) * (RH + LH) + 4), (250, 250, 250))
    d = ImageDraw.Draw(img)
    for i, (label, pcm, rate) in enumerate(rows):
        y0 = i * (RH + LH)
        d.text((4, y0 + 2), label[:140], fill=(0, 0, 0))
        mid = y0 + LH + RH // 2
        d.line([(0, mid), (W, mid)], fill=(200, 200, 200))
        n = len(pcm) // 2
        if n:
            import struct
            s = struct.unpack('<%dh' % n, pcm)
            sec = n / rate
            px = max(1, int(min(W, W * sec / max(1.0, max(r[1].__len__() / 2 / r[2] for r in rows)))))
            step = n / px
            for x in range(px):
                seg = s[int(x * step):max(int(x * step) + 1, int((x + 1) * step))]
                lo, hi = min(seg), max(seg)
                d.line([(x, mid - hi * (RH // 2 - 2) // 32768), (x, mid - lo * (RH // 2 - 2) // 32768)], fill=(30, 80, 160))
        d.line([(0, y0 + LH + RH), (W, y0 + LH + RH)], fill=(180, 180, 180))
    img.save(path)


def run(item, spec, comments, inic, cand):
    d = os.path.join(OUT, item)
    os.makedirs(d, exist_ok=True)
    if spec == 'A9':
        # the index matched 15-I002 and 70-N012 to A9 by name only; they are unit voices, catalogued apart
        recs = [r for r in cand if r.get('covered') == ['A9'] and r['name'] not in ('15-I002.AUD', '70-N012.AUD')]
        spec = [(r['container'], r['name']) for r in recs]
    recs = []
    for cont, name in spec:
        rs = rec_for(cont, name)
        if not rs:
            print('MISSING', item, cont, name)
        recs.extend(rs)
    full = {(r['container'], r['id']): r for r in XA.records()}
    byname = collections.defaultdict(list)
    for r in recs:
        byname[r['name']].append(full[(r['container'], r['id'])])
    manifest, rows = [], []
    for name in sorted(byname):
        group = byname[name]
        shas = set(r['sha1'] for r in group)
        for k, r in enumerate(group):
            if len(shas) == 1 and k > 0:
                manifest[-1]['also_in'].append(r['container'])
                continue
            base, ext = os.path.splitext(name)
            out_name = name if len(shas) == 1 else '%s__%s%s' % (base, SHORT.get(r['container'], r['container'].replace('/', '_')), ext)
            raw = XA.extract(r['container'], r['id'], out=d, as_name=out_name, quiet=True)
            data = open(raw, 'rb').read()
            rate, pcm = aud_decode(data)
            wav = raw + '.wav'
            secs = None
            if pcm is not None:
                with wave.open(wav, 'wb') as w:
                    w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm)
                secs = round(len(pcm) / 2 / rate, 2)
            key = base.upper()
            words, wsrc = None, None
            if key in comments and comments[key][1]:
                words, wsrc = comments[key][1], '%s comment (%s), OpenTS-src dbfbfbfa' % (comments[key][2], comments[key][0])
            elif key in inic:
                words, wsrc = inic[key], 'SOUND01.INI [SoundList] comment'
            manifest.append({'file': out_name, 'container': r['container'], 'id': r['id'], 'size': r['size'],
                             'sha1': r['sha1'], 'seconds': secs, 'used_by_game': r.get('used'),
                             'overridden_by': r.get('overridden_by'),
                             'engine_enum': comments.get(key, (None,))[0], 'words': words, 'words_source': wsrc,
                             'also_in': []})
            label = '%s  %.2fs  %s%s' % (out_name, secs or 0, SHORT.get(r['container'], r['container']),
                                         ('  "' + words + '"') if words else '')
            rows.append((label, pcm or b'', rate))
    json.dump(manifest, open(os.path.join(d, 'manifest.json'), 'w'), indent=1)
    # previews: one PNG per 40 rows
    for i in range(0, len(rows), 40):
        wave_png(rows[i:i + 40], os.path.join(d, 'preview.png' if len(rows) <= 40 else 'preview_%02d.png' % (i // 40 + 1)))
    print('%-28s %3d files  %.1f s' % (item, len(manifest), sum(m['seconds'] or 0 for m in manifest)))


def main():
    cand = json.load(open(CAND))['classes']['audio']['files']
    comments, inic = header_comments(), ini_comments()
    want = sys.argv[1:] or list(ITEMS)
    for item in want:
        run(item, ITEMS[item], comments, inic, cand)


if __name__ == '__main__':
    main()
