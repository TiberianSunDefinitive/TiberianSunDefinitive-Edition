"""Rebuild the project's game-data archives from game-src (the editable source of the game data).

    py -I pack_game_data.py [--src <game-src dir>] [--out <dir>] [--archive NAME ...] [--folders A,B]
                            [--stock-dir <game dir>] [--no-stock-check]

game-src holds one folder per archive: <src>/SUNFIRST, <src>/PCACHE, <src>/EXPAND99, <src>/EXPAND98, <src>/EXPAND97.
SUNFIRST.MIX holds the project files that share a name with a stock file (stock-named INI, SHP and MAP files): the engine
mounts it ahead of PATCH.MIX, so its members win over every stock archive; its stock id collisions are listed as overrides. Every file below
such a folder becomes one archive member, stored under its path relative to that folder with backslashes (the way
the engine spells it: `Speech/EVA/X.wav` and `Taunts/TAUNTS.INI` as `Speech[backslash]EVA[backslash]X.wav`, `AIRPICON.SHP`). Files named README*, *.md, *.txt,
*.csv are notes and are not packed. The archives are plain TS MIX (write_mix.py), read back and compared byte for
byte with their sources, and checked against the ids of the stock archives in --stock-dir (default: the game folder
of modernization/paths.json); a project name with the id of a stock file stops the build, because the archive would
then silently replace that stock file.

--archive  build only the named archives (default: every folder found in game-src)
--folders  keep only members below these top-level folders of the archive (comma separated; `.` = members at the
           archive root). Used by the public package, which takes only part of EXPAND98.
--out      where the archives and their <name>.names.json go (default: <dist>/_build/game-data). Nothing is
           written into the game folder unless --out says so.
The project archives already in the game folder are skipped by the stock id check.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE)))
import write_mix  # noqa: E402

try:
    import sunpaths  # noqa: E402
except Exception:  # run from a copy without the setting
    sunpaths = None

ARCHIVES = ('SUNFIRST.MIX', 'PCACHE.MIX', 'EXPAND99.MIX', 'EXPAND98.MIX', 'EXPAND97.MIX')
# Archives whose members are MEANT to take the place of a stock file of the same name (the engine mounts SUNFIRST.MIX
# ahead of PATCH.MIX): a stock id collision there is listed, not an error.
OVERRIDING = ('SUNFIRST.MIX',)
NOTE_EXT = ('.md', '.txt', '.csv')


def collect(src, name, folders=None):
    base = os.path.join(src, name[:-4])
    ents = []
    for dp, dn, fn in os.walk(base):
        dn.sort()
        for f in sorted(fn):
            if f.lower().endswith(NOTE_EXT):
                continue
            full = os.path.join(dp, f)
            rel = os.path.relpath(full, base).replace(os.sep, chr(92))
            if folders is not None:
                top = rel.split(chr(92))[0] if chr(92) in rel else '.'
                if top not in folders:
                    continue
            ents.append((rel, full))
    return ents


def main(argv):
    a = argv[1:]
    if '-h' in a or '--help' in a:
        print(__doc__)
        return 0

    def opt(flag, default=None):
        return a[a.index(flag) + 1] if flag in a else default

    dev = sunpaths.dev() if sunpaths else 'C:/Westwood/SUN-dev'
    game = sunpaths.game() if sunpaths else 'C:/Westwood/SUN'
    dist = sunpaths.dist() if sunpaths else 'C:/Westwood/SUN-dev/dist'
    src = os.path.abspath(opt('--src', dev + '/game-src'))
    out = os.path.abspath(opt('--out', dist + '/_build/game-data'))
    stock_dir = opt('--stock-dir', game)
    names = []
    i = 0
    while i < len(a):
        if a[i] == '--archive':
            names.append(a[i + 1].upper() if a[i + 1].upper().endswith('.MIX') else a[i + 1].upper() + '.MIX')
            i += 2
        else:
            i += 1
    names = names or [n for n in ARCHIVES if os.path.isdir(os.path.join(src, n[:-4]))]
    folders = set(opt('--folders').split(',')) if opt('--folders') else None
    if not names:
        print('nothing to pack: no archive folder in', src)
        return 2
    os.makedirs(out, exist_ok=True)
    stock = None
    if '--no-stock-check' not in a:
        stock = write_mix.stock_ids(stock_dir, skip=set(ARCHIVES))
        print('stock ids: %d (project archives skipped)' % len(stock))
    bad = 0
    for n in names:
        ents = collect(src, n, folders)
        if not ents:
            print('%s: no files' % n)
            bad += 1
            continue
        outp = os.path.join(out, n)
        write_mix.write_mix(outp, ents)
        probs = write_mix.check_archive(outp, dict(ents))
        coll = write_mix.collisions([e[0] for e in ents], stock) if stock is not None else {}
        print('%s: %d members, %d bytes, read-back problems %d, stock id collisions %d' % (
            n, len(ents), os.path.getsize(outp), len(probs), len(coll)))
        for p in probs:
            print('  PROBLEM', p)
        meant = n in OVERRIDING
        for k, w in coll.items():
            print('  OVERRIDES' if meant else '  COLLISION', k, '->', ', '.join(w))
        bad += len(probs) + (0 if meant else len(coll))
    print('written to', out)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
