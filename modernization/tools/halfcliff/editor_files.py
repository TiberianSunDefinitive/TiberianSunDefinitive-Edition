"""Prepare the half cliff set and its ramp set for the FinalSun map editor (reads only; writes a new folder).

Run:  py -I editor_files.py <TEMPERATE|SNOW> <editor theatre ini> <staged root> <out folder>
  for example: py -I editor_files.py TEMPERATE F:/SUN-DEV/work/source/Extras/FinalSun/temperat.ini
                   F:/SUN-DEV/dist/_build/wave-4000/halfcliff2-4001 F:/SUN-DEV/dist/_build/wave-4000/halfcliff2-4001/editor/TEMPERATE

The game reads the two sets at fixed tile numbers (code/halfcliff.h: set 100 at tile 1300, set 101 at tile 1340) and
fills the numbers before them itself. A map editor numbers tiles by counting the sections of its theatre file, so
its file needs sections that take up those numbers. This tool writes, into <out>:
  - a copy of the editor's theatre file with filler sections up to set 99 holding exactly the tiles up to 1299
    ("Unused NN", file stem HCNone, not to be placed), then [TileSet0100] and [TileSet0101] and the two [General]
    keys, taken from the staged game theatre file. The editor's own file is not changed. Where the game appends
    generated ground sets to the theatre (LATGEN.INI names a FirstSet for it), the file given here must be the
    one tools/latgen/editor_files.py merged them into: the tool refuses the plain editor file, because its
    fillers would sit on the generated sets' tile numbers. build.py runs the two tools in that order.
  - the tile files: HCliff*, HRamp* from the staged tiles, and HCNoneNN, copies of the theatre's first clear tile,
    one for each tile number a filler section names.
The written theatre file is for the EDITOR ONLY. The game must keep its own file (staged theatre/), which has no
filler sections: with them the game's generated ground sets would move to other tile numbers.
A map made with it stores tiles 1300..1347 for the pieces, which is what the game reads.
"""
import sys, os, re, glob, shutil
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'latgen'))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import tsdata

SUFFIX = {'TEMPERATE': 'tem', 'SNOW': 'sno'}
GAME_INI = {'TEMPERATE': 'TEMPERAT.INI', 'SNOW': 'SNOW.INI'}
CLIFF_SET, CLIFF_FIRST, RAMP_SET, RAMP_FIRST = 100, 1300, 101, 1340
PER_SET = 99            # a set's files are numbered with two digits


def section_text(text, name):
    a = text.index('[%s]' % name)
    b = text.find('\n[', a + 1)
    # keep the comment lines that lead into the next section out of this one
    body = text[a:b if b >= 0 else len(text)]
    lines = body.replace('\r\n', '\n').split('\n')
    while lines and (lines[-1].strip() == '' or lines[-1].lstrip().startswith(';')):
        lines.pop()
    return '\r\n'.join(lines) + '\r\n'


def main():
    th, editor_ini, staged, out = sys.argv[1].upper(), sys.argv[2], sys.argv[3], sys.argv[4]
    suffix = SUFFIX[th]
    text = open(editor_ini, 'rb').read().decode('latin1')
    t = tsdata.Theatre(None, suffix, text)
    sets, tiles = len(t.sets), t.tile_count
    print('editor file %s: %d tile sets, %d tiles' % (editor_ini, sets, tiles))
    if sets > CLIFF_SET or tiles > CLIFF_FIRST or (sets == CLIFF_SET and tiles != CLIFF_FIRST):
        print('DOES NOT FIT: the half cliff set needs set %d to start at tile %d.' % (CLIFF_SET, CLIFF_FIRST))
        return 1
    # LATGEN.INI: a loose copy in the game folder, else the project's source copy (the stock archives hold none).
    latgen = tsdata.read('LATGEN.INI')
    if latgen is None:
        try:
            from sunpaths import DEV as dev_dir
        except Exception:
            dev_dir = 'F:/SUN-DEV'
        source = os.path.join(dev_dir, 'game-src', 'EXPAND99', 'LATGEN.INI')
        latgen = open(source, 'rb').read() if os.path.isfile(source) else None
    if latgen is None:
        print('NOT WRITTEN: LATGEN.INI not found, so it is unknown whether the game appends generated ground sets to %s.' % th)
        return 2
    lat = tsdata.parse_ini(latgen.decode('latin1')).get(th, {}) if latgen else {}
    if 'FirstSet' in lat:
        first_set, first_tile = int(lat['FirstSet']), int(lat.get('FirstTile', -1))
        if sets <= first_set:
            print('NOT WRITTEN: the game appends generated ground sets to %s from set %d, tile %d (LATGEN.INI), and this editor '
                  'file ends at set %d, tile %d. Fillers would take the generated sets\' tile numbers. Merge them first with '
                  'tools/latgen/editor_files.py and give that file.' % (th, first_set, first_tile, sets - 1, tiles - 1))
            return 2
        if t.sets[first_set][3] != first_tile:
            print('DOES NOT FIT: set %d of the editor file starts at tile %d, the game\'s first generated set at %d.' % (
                first_set, t.sets[first_set][3], first_tile))
            return 1
        print('generated ground sets present: sets %d..%d, tiles %d..%d' % (first_set, sets - 1, first_tile, tiles - 1))
    fillers, gap = CLIFF_SET - sets, CLIFF_FIRST - tiles
    if gap > fillers * PER_SET:
        print('DOES NOT FIT: %d tile numbers to fill with %d sets of at most %d.' % (gap, fillers, PER_SET))
        return 1
    counts = [gap // fillers + (1 if i < gap % fillers else 0) for i in range(fillers)] if fillers else []
    game = open(os.path.join(staged, 'theatre', GAME_INI[th]), 'rb').read().decode('latin1')
    add = ['', '; Filler sets: they only take up the set and tile numbers before the half cliff set, which the game',
           '; reads at tile %d whatever precedes it. Do not place them. (tools/halfcliff/editor_files.py)' % CLIFF_FIRST]
    for i, n in enumerate(counts):
        add += ['[TileSet%04d]' % (sets + i), 'SetName = Unused %d' % (sets + i), 'FileName = HCNone', 'TilesInSet = %d' % n,
                'AllowToPlace = no', 'Morphable = false', 'ShadowCaster = false', '']
    merged = text.rstrip('\r\n') + '\r\n' + '\r\n'.join(add) + '\r\n' + section_text(game, 'TileSet%04d' % CLIFF_SET) + '\r\n' + \
        section_text(game, 'TileSet%04d' % RAMP_SET)
    m = re.search(r'^CliffSet\s*=.*\r?\n', merged, re.M)
    merged = merged[:m.end()] + 'HalfCliffSet = %d\r\nHalfCliffRamps = %d\r\n' % (CLIFF_SET, RAMP_SET) + merged[m.end():]

    check = tsdata.Theatre(None, suffix, merged)
    assert len(check.sets) == RAMP_SET + 1, len(check.sets)
    assert check.sets[CLIFF_SET][3] == CLIFF_FIRST and check.sets[RAMP_SET][3] == RAMP_FIRST, (check.sets[CLIFF_SET], check.sets[RAMP_SET])
    assert check.sets[CLIFF_SET][1] == 'HCliff' and check.sets[RAMP_SET][1] == 'HRamp'
    for i in range(sets):
        assert check.sets[i] == t.sets[i], i        # no editor set moved

    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, os.path.basename(editor_ini)), 'wb').write(merged.encode('latin1'))
    copied = 0
    for stem in ('HCliff', 'HRamp'):
        for p in sorted(glob.glob(os.path.join(staged, 'tiles', stem + '*.' + suffix))):
            shutil.copyfile(p, os.path.join(out, os.path.basename(p)))
            copied += 1
    game_theatre = tsdata.theatre(th)
    clear = tsdata.read(game_theatre.tile_file(game_theatre.set_of('ClearTile'), 0))
    blanks = max(counts) if counts else 0
    for k in range(blanks):
        open(os.path.join(out, 'HCNone%02d.%s' % (k + 1, suffix)), 'wb').write(clear)
    print('wrote %s: %d sets, %d tiles; %d filler sets (%d..%d) holding %d tile numbers (%s);' % (
        os.path.join(out, os.path.basename(editor_ini)), len(check.sets), check.tile_count, fillers, sets, CLIFF_SET - 1, gap,
        ', '.join(str(n) for n in counts)))
    print('  half cliff set %d tiles %d..%d, ramp set %d tiles %d..%d; %d piece files and %d HCNone files copied' % (
        CLIFF_SET, CLIFF_FIRST, CLIFF_FIRST + check.sets[CLIFF_SET][2] - 1, RAMP_SET, RAMP_FIRST, RAMP_FIRST + check.sets[RAMP_SET][2] - 1,
        copied, blanks))
    print('  for the editor only: the game keeps its own theatre file')
    return 0


if __name__ == '__main__':
    sys.exit(main())
