"""Stage 7 of the project cleanup: copy the loose sources of the packed kinds into game-src, verify, write the move list.

    py -I stage7_lists.py copy    copies every selected file to <DEV>/game-src/<ARCHIVE>/<relative path>, compares SHA-256
    py -I stage7_lists.py moves   writes the move list (from,to) for move_group.py: the loose originals go to
                                  <DIST>/_archive/packed-loose/<same relative path> (whole folders where every file in them
                                  is packed, single files elsewhere)
The selection is tools/mix/pack_project_archives.py select() (the kinds proven to load from an archive).
"""
import csv
import hashlib
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'mix'))
import sunpaths  # noqa: E402
import pack_project_archives as ppa  # noqa: E402

GAME = sunpaths.game()
DEV = sunpaths.dev()
DIST = sunpaths.dist()
SRC = os.path.join(DEV, 'game-src')
LOOSE = os.path.join(DIST, '_archive', 'packed-loose')


def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def selection():
    out = []
    for arch, ents in ppa.select(GAME).items():
        for name, src in ents:
            out.append((arch, name, os.path.normpath(src)))
    return out


def copy():
    n = bad = 0
    for arch, name, src in selection():
        dst = os.path.join(SRC, arch[:-4], name.replace(chr(92), os.sep))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if not os.path.exists(dst):
            shutil.copy2(src, dst)
        if sha(src) != sha(dst):
            print('HASH DIFFERS', src)
            bad += 1
        n += 1
    print('copied/verified %d files into %s, mismatches %d' % (n, SRC, bad))
    return 1 if bad else 0


def moves(out_csv):
    sel = selection()
    packed = {os.path.normcase(s) for _, _, s in sel}
    rows = []
    done = set()
    # whole folders where every file below is packed
    for top in ('Ambient', 'Chatter', 'Taunts', 'Speech/EVA', 'Speech/CABAL', 'Speech/Duel/EVA', 'Speech/Duel/CABAL'):
        d = os.path.normpath(os.path.join(GAME, *top.split('/')))
        allf = [os.path.join(dp, f) for dp, dn, fn in os.walk(d) for f in fn]
        if allf and all(os.path.normcase(os.path.normpath(f)) in packed for f in allf):
            rows.append((d, os.path.normpath(os.path.join(LOOSE, *top.split('/')))))
            done.add(os.path.normcase(d) + os.sep)
        else:
            print('folder not wholly packed, files moved one by one:', top)
    for _, _, s in sel:
        if any(os.path.normcase(s).startswith(d) for d in done):
            continue
        rel = os.path.relpath(s, GAME)
        rows.append((s, os.path.join(LOOSE, rel)))
    with open(out_csv, 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        for r in rows:
            w.writerow(r)
    print('%d rows (%d files covered) -> %s' % (len(rows), len(sel), out_csv))
    return 0


if __name__ == '__main__':
    if len(sys.argv) >= 2 and sys.argv[1] == 'copy':
        sys.exit(copy())
    if len(sys.argv) >= 3 and sys.argv[1] == 'moves':
        sys.exit(moves(sys.argv[2]))
    print(__doc__)
