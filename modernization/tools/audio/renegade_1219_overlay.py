"""Installs the Renegade 1219 additions into the game folder. Idempotent. (Replaces raw_1219_overlay.py: these lines are NOT raw.)
Source of truth: modernization/audio_library/renegade/renegade_1219/manifest.json and the WAVs beside it.
  voice      Chatter\\<set>\\<name>.wav, the radio-treated files (renegade_treat.py = build_chatter.process_one: 600 Hz 3rd-order high-pass,
             6 kHz low-pass, hiss bed, class loudness, limiter) + the name appended to the event line of [<set>] in CHATTER.INI
  sets       new voice sets: [<set>] section (Speaker, Side, Level), entry in [VoiceSets], before [Profiles]
  profiles   new sets appended to the profile's VoiceSets= (with weight) and events appended to Events=
  weapons    Ambient\\r1219_*.wav + the sample appended to the SPATIAL.INI [WorldSwap] line of the report. Like the weapon swaps already there
             (original Renegade files, one playback gain, no filter chain) these stay untreated; the level of the line is unchanged.
Each changed INI is first copied to <name>.pre-1224.bak (once; an existing backup is never overwritten); a replaced WAV to <file>.pre-1224.bak.
build_chatter.py and gen_spatial_ini.py rewrite their files and delete unlisted WAVs: run this again after them.
To rebuild the treated WAVs from the Renegade originals: C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I renegade_1219_overlay.py --retreat
Usage: py -I renegade_1219_overlay.py [--game-dir DIR] [--retreat]"""
import json, os, re, shutil, sys, argparse

HERE = os.path.dirname(os.path.abspath(__file__))
SUN = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
LIB = os.path.join(SUN, 'modernization', 'audio_library', 'renegade', 'renegade_1219')

def rd(p):
    with open(p, encoding='latin-1', newline='') as f: return f.read()
def wr(p, t):
    with open(p, 'w', encoding='latin-1', newline='') as f: f.write(t)

def section_bounds(L, section):
    s = next(i for i, l in enumerate(L) if l.strip().lower() == '[%s]' % section.lower())
    e = next((j for j in range(s + 1, len(L)) if L[j].startswith('[')), len(L))
    return s, e

def edit_line(text, section, key, name, weight=None):
    """Appends `name` (or name:weight) to the comma list of key=, creating the key at the end of the section when missing."""
    nl = '\r\n' if '\r\n' in text else '\n'
    L = text.split(nl)
    s, e = section_bounds(L, section)
    item = name if weight is None else '%s:%s' % (name, weight)
    last = s
    for j in range(s + 1, e):
        m = re.match(r'^([^=;\s][^=]*)=(.*)$', L[j])
        if not m: continue
        last = j
        if m.group(1).strip().lower() == key.lower():
            items = [x.strip() for x in m.group(2).split(',') if x.strip()]
            if name.lower() not in [x.split(':')[0].lower() for x in items]:
                L[j] = '%s=%s' % (m.group(1).strip(), ','.join(items + [item]))
            return nl.join(L)
    while last > s and not L[last].strip(): last -= 1
    L.insert(last + 1, '%s=%s' % (key, item))
    return nl.join(L)

def add_set(text, name, info):
    nl = '\r\n' if '\r\n' in text else '\n'
    L = text.split(nl)
    if any(l.strip().lower() == '[%s]' % name.lower() for l in L): return text
    s, e = section_bounds(L, 'VoiceSets')
    nums = [int(m.group(1)) for m in (re.match(r'^(\d+)=', l) for l in L[s + 1:e]) if m]
    last = max(j for j in range(s + 1, e) if re.match(r'^\d+=', L[j]))
    L.insert(last + 1, '%d=%s' % (max(nums) + 1, name))
    p = next(i for i, l in enumerate(L) if l.strip().lower() == '[profiles]')
    block = ['[%s]' % name, '; %s' % info['comment'], 'Speaker=%s' % info['speaker'], 'Side=%s' % info['side'], 'Level=1.0', '']
    L[p:p] = block
    return nl.join(L)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--game-dir', default=SUN); ap.add_argument('--retreat', action='store_true'); a = ap.parse_args()
    g = a.game_dir
    man = json.load(open(os.path.join(LIB, 'manifest.json'), encoding='utf-8'))
    if a.retreat:
        sys.path.insert(0, HERE)
        import renegade_treat as T
        ref = os.path.join(SUN, 'Reference', 'Voices', 'Renegade') + os.sep
        ev = {}
        for v in man['voice']: ev.setdefault((v['set'], v['name']), []).append(v['event'])
        for v in man['voice']:
            out = os.path.join(LIB, 'voice', v['set'], v['name'] + '.wav')
            T.treat(ref + v['source'].replace('/', os.sep), v['set'], v['name'], v['class'], v['idle'], out)
    ini = os.path.join(g, 'CHATTER.INI'); sp = os.path.join(g, 'SPATIAL.INI')
    for p in (ini, sp):
        if p == sp:
            if not os.path.exists(p + '.pre-1219.bak'): shutil.copy2(p, p + '.pre-1219.bak')
        elif not os.path.exists(p + '.pre-1224.bak'): shutil.copy2(p, p + '.pre-1224.bak')
    t = rd(ini)
    for name, info in man.get('sets', {}).items():
        t = add_set(t, name, info)
    for v in man['voice']:
        d = os.path.join(g, 'Chatter', v['set']); os.makedirs(d, exist_ok=True)
        dst = os.path.join(d, v['name'] + '.wav'); src = os.path.join(LIB, 'voice', v['set'], v['name'] + '.wav')
        if os.path.exists(dst) and open(dst, 'rb').read() != open(src, 'rb').read() and not os.path.exists(dst + '.pre-1224.bak'):
            shutil.copy2(dst, dst + '.pre-1224.bak')
        shutil.copy2(src, dst)
        t = edit_line(t, v['set'], v['event'], v['name'])
    for p, d in man.get('profiles', {}).items():
        for s, w in d['add_sets']: t = edit_line(t, p, 'VoiceSets', s, w)
        for e in d['add_events']: t = edit_line(t, p, 'Events', e)
    s = rd(sp)
    for w in man['weapons']:
        shutil.copy2(os.path.join(LIB, 'weapons', w['new'] + '.wav'), os.path.join(g, 'Ambient', w['new'] + '.wav'))
        s = edit_line(s, 'WorldSwap', w['swap'], w['new'])
    wr(ini, t); wr(sp, s)
    print('installed %d voice lines in %d new sets, %d weapon alternates' % (len(man['voice']), len(man.get('sets', {})), len(man['weapons'])))

if __name__ == '__main__':
    main()
