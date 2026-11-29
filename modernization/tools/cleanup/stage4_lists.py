"""Stage 4 of the project cleanup: list the moves of each group (nothing is moved here).

    py -I stage4_lists.py <out dir>

Writes <out dir>/<group>.csv (rows from,to) and prints counts and sizes. The groups are the ones in
docs/_triage/cleanup-stages.md (stage 4), re-measured by pattern at run time. The move itself is move_group.py.
"""
import os
import re
import sys
import time

GAME = 'C:/Westwood/SUN'
WORK = 'C:/Westwood/SUN-work'
DIST = 'C:/Westwood/SUN-dist'
ARCH = DIST + '/_archive'
DAY = 24 * 3600


def size(p):
    if os.path.isfile(p):
        return os.path.getsize(p)
    t = 0
    for dp, dn, fn in os.walk(p):
        for f in fn:
            try:
                t += os.path.getsize(os.path.join(dp, f))
            except OSError:
                pass
    return t


def newest(p):
    if os.path.isfile(p):
        return os.path.getmtime(p)
    m = os.path.getmtime(p)
    for dp, dn, fn in os.walk(p):
        for f in fn + dn:
            try:
                m = max(m, os.path.getmtime(os.path.join(dp, f)))
            except OSError:
                pass
    return m


def root_files():
    return sorted(n for n in os.listdir(GAME) if os.path.isfile(os.path.join(GAME, n)))


def groups():
    g = {}
    rf = root_files()
    # G1 strays
    strays = ['foot.cpp', 'ion.cpp', '_listing.txt', 'build_report.txt', 'Assign sounds.bat', 'CABAL comparison.bat', 'CABAL raw lines.bat',
              'Game (2).exe', 'Language (2).dll', 'MPMODES.INI.yrparity-bak', 'rules.ini.support-powers']
    g['G1'] = [(GAME + '/' + n, WORK + '/archive/strays/' + n) for n in strays if n in rf]
    # G1b legacy install files
    legacy = ['CnCNet5', 'cncnet5.exe', 'ts-spawn.exe', 'Launcher.exe', 'tsconfig.exe', 'tsconfigFull.exe', 'TSComponents.exe', 'SUN.EXE',
              'unins000.exe', 'unins000.dat', 'BLOWFISH.DLL', 'ddraw.dll', 'ddraw.ini', 'cnc-ddraw.ini', 'aqrit.cfg', 'wsock32.dll']
    g['G1b'] = [(GAME + '/' + n, WORK + '/legacy-install/' + n) for n in legacy if os.path.lexists(GAME + '/' + n)]
    g['G2'] = [(GAME + '/discord_social_sdk', WORK + '/thirdparty/discord_social_sdk')]
    g['G3'] = [(GAME + '/' + n, WORK + '/source/' + n) for n in ['Chatter_untreated', 'New Sounds (Renegade)', 'Graphics', 'Extras', 'Documentation', '_parked']
               if os.path.isdir(GAME + '/' + n)]
    g['G3'] += [(GAME + '/_Gemini Plans', GAME + '/modernization/docs/_archive/_Gemini Plans')] if os.path.isdir(GAME + '/_Gemini Plans') else []
    mp3 = sorted(n for n in os.listdir(GAME + '/Music') if n.lower().endswith('.mp3'))
    g['G4'] = [(GAME + '/Music/' + n, WORK + '/music-src/' + n) for n in mp3]
    g['G5'] = [(GAME + '/cutscenes/' + n, WORK + '/cutscenes/' + n) for n in ['lossless', 'vqa', '_review_proxy'] if os.path.isdir(GAME + '/cutscenes/' + n)]
    # G6 build and INI backups
    fam = {}
    other = []
    for n in rf:
        m = re.match(r'^(Game\.exe|Game\.pdb|Game\.map|Language\.dll)\.(.+)$', n)
        if m:
            fam.setdefault(m.group(1), []).append(n)
        elif '.bak' in n.lower() or '.pre-' in n.lower():
            other.append(n)
    g['G6'] = []
    for f, names in sorted(fam.items()):
        names.sort(key=lambda n: os.path.getmtime(GAME + '/' + n), reverse=True)
        g['G6'] += [(GAME + '/' + n, ARCH + '/builds/' + n) for n in names[3:]]
    g['G6b'] = [(GAME + '/' + n, ARCH + '/root-ini/' + n) for n in other]
    # G7 asset backups (same relative path under the archive)
    rel = []
    for top in ['Speech', 'Cameos', 'MatMaps', 'Shell', 'Chatter', 'Captions']:
        base = GAME + '/' + top
        for dp, dn, fn in os.walk(base):
            keep = []
            for d in dn:
                if d == '_work' and top == 'Speech' or re.search(r'(_backup|backup_)', d) or (top == 'Captions' and False):
                    rel.append(os.path.join(dp, d))
                else:
                    keep.append(d)
            dn[:] = keep
            for f in fn:
                if re.search(r'\.(bak|bak-[^/]*|pre-[^/]*)$', f) or re.search(r'\.bak', f) or re.search(r'\.pre-', f):
                    rel.append(os.path.join(dp, f))
    for d in os.listdir(GAME):
        if re.match(r'^MatMaps_backup_', d):
            rel.append(GAME + '/' + d)
    rel = [p.replace('\\', '/') for p in rel]
    g['G7'] = [(p, ARCH + '/' + os.path.relpath(p, GAME).replace('\\', '/')) for p in sorted(set(rel))]
    # G7b caption tooling
    cap = [n for n in os.listdir(GAME + '/Captions') if n != 'en']
    g['G7b'] = [(GAME + '/Captions/' + n, GAME + '/modernization/tools/captions/_from_game/' + n) for n in sorted(cap)]
    # G8 crash folders and old debug logs
    ex = sorted((n for n in os.listdir(GAME + '/Exceptions') if n.startswith('exception-')), reverse=True)
    g['G8'] = [(GAME + '/Exceptions/' + n, ARCH + '/Exceptions/' + n) for n in ex[3:]]
    now = time.time()
    g['G8'] += [(GAME + '/Debug/' + n, ARCH + '/Debug/' + n) for n in sorted(os.listdir(GAME + '/Debug'))
                if n.upper().startswith('DEBUG_') and n.upper().endswith('.LOG') and now - os.path.getmtime(GAME + '/Debug/' + n) > 14 * DAY]
    # scratch folders under C:/Westwood, idle for more than a day
    sc = []
    for n in sorted(os.listdir('C:/Westwood')):
        p = 'C:/Westwood/' + n
        if n.startswith('_scratch_') or n in ('_old_vcursor.cpp',):
            if n == '_scratch_cleanup':
                continue
            if now - newest(p) > DAY:
                sc.append((p, WORK + '/_scratch/' + n))
    g['scratch'] = sc
    return g


def main(out):
    os.makedirs(out, exist_ok=True)
    for name, rows in groups().items():
        with open(os.path.join(out, name + '.csv'), 'w', encoding='utf-8', newline='') as f:
            for a, b in rows:
                f.write('"%s","%s"\n' % (a, b))
        print('%-8s %5d items %14d bytes' % (name, len(rows), sum(size(a) for a, _ in rows)))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'C:/Westwood/SUN-dist/_backup/stage4')
