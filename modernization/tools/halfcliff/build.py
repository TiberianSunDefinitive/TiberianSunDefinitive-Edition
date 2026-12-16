"""Regenerate everything the half-height cliff lane stages, with one command (lane halfcliff2-4001).

Run:  py -I build.py [out root, default <DIST>/_build/wave-4000/halfcliff2-4001]

Writes, for TEMPERATE and SNOW, reading the game's archives only:
  tiles/    HCliff01..40 (+ lettered alternates) and HRamp01..08, .tem and .sno   (derive.py, ramps.py)
  theatre/  TEMPERAT.INI and SNOW.INI with the two sets added                     (theatre.py)
  map/      halfclif.map (temperate) and halfclis.map (snow), the test maps       (make_map.py)
  editor/<THEATRE>/  the FinalSun editor's theatre file with filler sets and the two sets, and the tile files
            (editor_files.py; from <WORK>/source/Extras/FinalSun, the editor's own file is not changed). Where the
            game writes generated ground sets for the theatre (<game>/Cache/LatGen/editor/<name>, or the folder in
            the environment variable HALFCLIFF_LATGEN_EXPORT_<THEATRE>), tools/latgen/editor_files.py merges those
            sets and their tile files in first, so the editor file numbers its tiles as the game does.
  sheets/   ramps_<theatre>.png: each pair of ramp pieces laid in a half cliff line, as the tool composed it
  MANIFEST.txt  every file with its size and SHA-1
Nothing is installed and game-src is not written.
"""
import sys, os, subprocess, hashlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
try:
    from sunpaths import DIST as DIST_DIR
except Exception:
    DIST_DIR = 'F:/SUN-DEV/dist'
try:
    from sunpaths import WORK as WORK_DIR
except Exception:
    WORK_DIR = 'F:/SUN-DEV/work'
try:
    from sunpaths import GAME as GAME_DIR
except Exception:
    GAME_DIR = 'C:/Westwood/SUN'
EDITOR_INI = {'TEMPERATE': 'temperat.ini', 'SNOW': 'snow.ini'}
LATGEN_EXPORT = {'TEMPERATE': 'TEMPERAT', 'SNOW': 'SNOW'}     # the game's folder names under Cache/LatGen/editor


def run(*args, allow=()):
    print('>', ' '.join(args))
    done = subprocess.run([sys.executable, '-I'] + list(args), cwd=HERE)
    if done.returncode != 0 and done.returncode not in allow:
        raise subprocess.CalledProcessError(done.returncode, args)
    return done.returncode


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(DIST_DIR, '_build', 'wave-4000', 'halfcliff2-4001')
    tiles, theatre, maps, sheets = (os.path.join(out, d) for d in ('tiles', 'theatre', 'map', 'sheets'))
    os.makedirs(sheets, exist_ok=True)
    for th, map_name in (('TEMPERATE', 'halfclif.map'), ('SNOW', 'halfclis.map')):
        run('derive.py', th, tiles, '2', 'croptop', 'HCliff')
        run('ramps.py', th, tiles, 'HRamp', os.path.join(sheets, 'ramps_%s.png' % th.lower()))
        run('theatre.py', th, theatre)
        run('make_map.py', os.path.join(maps, map_name), '1300', '0', th, '1340')
        editor_ini = os.path.join(WORK_DIR, 'source', 'Extras', 'FinalSun', EDITOR_INI[th])
        if os.path.exists(editor_ini):
            editor_out = os.path.join(out, 'editor', th)
            export = os.environ.get('HALFCLIFF_LATGEN_EXPORT_' + th) or os.path.join(GAME_DIR, 'Cache', 'LatGen', 'editor', LATGEN_EXPORT[th])
            if os.path.isdir(export):
                # The generated ground sets first: their merged file is what the half cliff fillers are counted from.
                run(os.path.join('..', 'latgen', 'editor_files.py'), export, editor_ini, editor_out)
                editor_ini = os.path.join(editor_out, EDITOR_INI[th])
            # 2 = refused because the generated sets are missing from the file: nothing is written for this theatre.
            if run('editor_files.py', th, editor_ini, out, editor_out, allow=(2,)) == 2:
                print('EDITOR FILES NOT WRITTEN for %s: no generated ground export at %s' % (th, export))
        else:
            print('no editor theatre file at %s: editor files not written' % editor_ini)
    lines = []
    for root, dirs, files in os.walk(out):
        dirs.sort()
        for f in sorted(files):
            if f == 'MANIFEST.txt':
                continue
            p = os.path.join(root, f)
            d = open(p, 'rb').read()
            lines.append('%s  %8d  %s' % (hashlib.sha1(d).hexdigest(), len(d), os.path.relpath(p, out).replace(os.sep, '/')))
    open(os.path.join(out, 'MANIFEST.txt'), 'w').write('\n'.join(lines) + '\n')
    print('%d files under %s' % (len(lines), out))
    return 0


if __name__ == '__main__':
    sys.exit(main())
