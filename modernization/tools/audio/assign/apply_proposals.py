"""Installs the Renegade 1219 proposals the owner ACCEPTED in the sound assignment app (Proposals button).

    py -I apply_proposals.py [--write] [--game-dir DIR] [--ids p0001 p0002 ...]

Without --write it only prints what it would do. With --write it first copies every INI file it changes to _history/ini/<name>.<stamp> (and any
loose file it replaces), then copies the staged WAVs and edits the INI lines (voice files are already radio-treated like the older chatter, by renegade_treat.py; weapon, building and announcer files are original Renegade sound, trimmed, 22050 Hz, one gain):
  voice    Chatter\\<set>\\<name>.wav, and <name> appended to the event line of [<set>] in CHATTER.INI (the line is created when the set had none)
  bselect  BuildingSounds\\<name>.wav and BUILDSEL.INI [Types] TYPE=<name> for each type (one sample per type: replaces today's)
  fire     Ambient\\<name>.wav and SPATIAL.INI [WorldSwap]: the sample is appended to the weapon's Report line (a new line when the report was not swapped,
           which REPLACES the stock sound); a row is added to audio_library\\renegade\\trims.tsv so gen_spatial_ini.py gives the same level
  ambient  <name> appended to Sample= of the SPATIAL.INI profile
  announce Speech\\EVA\\<VOX>.wav (the old loose file is kept in _history/ini/speech/)
Every installed file gets a line in audio_library\\renegade\\chatter\\source_files_used.txt (voice) or raw_1219_sources.txt (the rest).
build_chatter.py, gen_spatial_ini.py and build_buildsel.py regenerate their files and drop these edits; run this again afterwards.
Game.exe locks files while it runs: a locked file is reported and skipped.
"""
import argparse, datetime, json, os, re, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import assign_data as A  # noqa: E402  (folders from modernization/paths.json; packed files resolve to game-src)
SUN = A.SUN
G = A.game_path

def read(path):
    with open(path, encoding='latin-1', newline='') as f: return f.read()
def write(path, text):
    with open(path, 'w', encoding='latin-1', newline='') as f: f.write(text)

def ini_set_line(text, section, key, fn):
    """fn(old value or None) -> new value; creates the key at the end of the section when missing. Returns (text, old, new)."""
    nl = '\r\n' if '\r\n' in text else '\n'
    lines = text.split(nl)
    start = None
    for i, ln in enumerate(lines):
        if ln.strip().lower() == '[%s]' % section.lower(): start = i; break
    if start is None: raise KeyError('no section [%s]' % section)
    end = len(lines)
    for j in range(start + 1, len(lines)):
        if lines[j].startswith('['): end = j; break
    last_key = start
    for j in range(start + 1, end):
        m = re.match(r'^([^=;\s][^=]*)=(.*)$', lines[j])
        if m:
            last_key = j
            if m.group(1).strip().lower() == key.lower():
                old = m.group(2).strip(); new = fn(old)
                lines[j] = '%s=%s' % (m.group(1).strip(), new)
                return nl.join(lines), old, new
    new = fn(None)
    lines.insert(last_key + 1, '%s=%s' % (key, new))
    return nl.join(lines), None, new

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--write', action='store_true')
    ap.add_argument('--game-dir', default=SUN)
    ap.add_argument('--data-src', default=A.DATA_SRC)
    ap.add_argument('--ids', nargs='*')
    a = ap.parse_args()
    game = os.path.abspath(a.game_dir)
    A.set_data_src(a.data_src)
    props = json.load(open(os.path.join(HERE, 'proposals.json'), encoding='utf-8'))
    try: state = json.load(open(os.path.join(HERE, 'proposals_state.json'), encoding='utf-8'))
    except OSError: state = {}
    staged_root = os.path.join(A.MOD, 'audio', '_staged', 'renegade_1219')
    todo = [p for p in props['proposals'] if state.get(p['id'], {}).get('status') == 'accepted' and (not a.ids or p['id'] in a.ids)]
    print('%d accepted proposals%s' % (len(todo), '' if a.write else ' (preview: nothing is written; add --write)'))
    stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
    hist = os.path.join(HERE, '_history', 'ini')
    saved = set(); texts = {}
    def backup(path):
        if path in saved or not a.write or not os.path.exists(path): return
        os.makedirs(hist, exist_ok=True)
        shutil.copy2(path, os.path.join(hist, os.path.basename(path) + '.' + stamp)); saved.add(path)
    def get(path):
        if path not in texts: texts[path] = read(path)
        return texts[path]
    def copy(src, dst):
        print('  copy  %s -> %s' % (src, dst))
        if a.write:
            if os.path.exists(dst):
                os.makedirs(os.path.join(hist, 'speech', stamp), exist_ok=True); shutil.copy2(dst, os.path.join(hist, 'speech', stamp, os.path.basename(dst)))
            os.makedirs(os.path.dirname(dst), exist_ok=True); shutil.copy2(src, dst)
    src_lines = []; voice_src = []
    rules = (read(G(game, 'rules.ini')) + '\n' + read(G(game, 'firestrm.ini'))) if todo else ''
    def reports(weapon):
        m = re.search(r'^\[%s\]\s*\n(.*?)(?=^\[)' % re.escape(weapon), rules, re.M | re.S | re.I)
        r = re.search(r'^Report=(\S+)', m.group(1), re.M) if m else None
        return [x.strip() for x in r.group(1).split(',')] if r else []
    for p in todo:
        ins = p['install']; t = ins['type']; st = os.path.join(staged_root, p['staged'].replace('/', os.sep)) if p.get('staged') else ''
        print('%s  %s  %s' % (p['id'], p['kind'], p['item_label']))
        try:
            if t == 'chatter':
                dst = G(game, os.path.join('Chatter', ins['set'], ins['name'] + '.wav')); copy(st, dst)
                path = G(game, 'CHATTER.INI'); backup(path)
                txt, old, new = ini_set_line(get(path), ins['set'], ins['event'], lambda v: (v + ',' if v else '') + ins['name'] if (not v or ins['name'] not in v.split(',')) else v)
                texts[path] = txt; print('  ini   CHATTER.INI [%s] %s= ...%s' % (ins['set'], ins['event'], ins['name']))
                voice_src.append(p['source'])
            elif t == 'bselect':
                dst = G(game, os.path.join('BuildingSounds', ins['name'] + '.wav')); copy(st, dst)
                path = G(game, 'BUILDSEL.INI'); backup(path)
                for ty in ins['types']:
                    txt, old, new = ini_set_line(get(path), 'Types', ty, lambda v: ins['name']); texts[path] = txt
                    print('  ini   BUILDSEL.INI [Types] %s=%s (was %s)' % (ty, new, old))
                src_lines.append('%s <- %s' % (ins['name'], p['source']))
            elif t == 'fire':
                dst = G(game, os.path.join('Ambient', ins['name'] + '.wav')); copy(st, dst)
                path = G(game, 'SPATIAL.INI'); backup(path)
                reps = reports(ins['weapon'])
                for rep in reps:
                    txt = get(path)
                    m = re.search(r'^%s=([0-9.]+),(.*)$' % re.escape(rep), txt[txt.index('[WorldSwap]'):txt.index('[WorldLoop]')], re.M)
                    if m:
                        txt, old, new = ini_set_line(txt, 'WorldSwap', rep, lambda v: v + ',' + ins['name']); texts[path] = txt
                        print('  ini   SPATIAL.INI [WorldSwap] %s: sample added (level unchanged: %s)' % (rep, m.group(1)))
                    else:
                        lvl = max(0.25, min(1.25, 10 ** ((-15.0 - ins['mean_db']) / 20.0)))
                        txt, old, new = ini_set_line(txt, 'WorldSwap', rep, lambda v: '%.2f,%s' % (lvl, ins['name'])); texts[path] = txt
                        print('  ini   SPATIAL.INI [WorldSwap] %s=%.2f,%s  (NEW swap: replaces the stock sound)' % (rep, lvl, ins['name']))
                src_lines.append('%s <- %s' % (ins['name'], p['source']))
            elif t == 'ambient':
                path = G(game, 'SPATIAL.INI'); backup(path)
                txt, old, new = ini_set_line(get(path), ins['profile'], 'Sample', lambda v: (v + ',' if v else '') + ins['name']); texts[path] = txt
                print('  ini   SPATIAL.INI [%s] Sample=%s' % (ins['profile'], new))
                src_lines.append('%s <- %s' % (ins['name'], p['source']))
            elif t == 'announce':
                dst = G(game, os.path.join('Speech', 'EVA', ins['vox'] + '.wav')); copy(st, dst)
                src_lines.append('Speech/EVA/%s.wav <- %s' % (ins['vox'], p['source']))
            else:
                print('  skipped: unknown type', t)
        except (KeyError, PermissionError, OSError) as e:
            print('  NOT DONE:', e)
    if a.write:
        for path, txt in texts.items():
            try: write(path, txt); print('written', path)
            except PermissionError: print('LOCKED (Game.exe running?): not written', path)
        sdir = os.path.join(A.MOD, 'audio_library', 'renegade')
        if any(A.is_packed(p) for p in texts):
            print('Packed game data changed under %s: rebuild the archives with modernization/tools/mix/pack_game_data.ps1 and install them.' % A.DATA_SRC)
        if voice_src:
            with open(os.path.join(sdir, 'chatter', 'source_files_used.txt'), 'a', encoding='utf-8', newline='\n') as f:
                f.write('\n'.join(voice_src) + '\n')
        if src_lines:
            with open(os.path.join(sdir, 'raw_1219_sources.txt'), 'a', encoding='utf-8', newline='\n') as f:
                f.write('\n'.join(src_lines) + '\n')

if __name__ == '__main__':
    main()
