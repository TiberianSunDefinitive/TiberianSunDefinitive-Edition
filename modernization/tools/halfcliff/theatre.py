"""Write a COPY of a theatre control file with the half-height cliff set and its ramp set added.

Run:  py -I theatre.py <TEMPERATE|SNOW> <out folder>

The stock file is read from the game's archives (read only). Added, and nothing else changed:
  [General]      HalfCliffSet = 100, HalfCliffRamps = 101
  [TileSet0100]  Half Cliff Set, files HCliff01..40, 40 tiles
  [TileSet0101]  Half Cliff Ramps, files HRamp01..08, 8 tiles
The numbers are the same in every theatre and do not follow from what the file holds: the engine reads the two
sets at fixed tile numbers (code/halfcliff.h: 1300..1339 and 1340..1347, the numbers up to 1379 kept for more
ramp pieces) and fills the set and tile numbers between the theatre's last and them with empty ones. An engine
without that step (26.12.17 and older) never reaches the two sections and ignores the two keys.
The sections carry ShadowCaster = false: the stock cliff shadow shapes are drawn for 4-level faces.
"""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'latgen'))
import tsdata

INI = {'TEMPERATE': ('TEMPERAT.INI', 'TEM'), 'SNOW': ('SNOW.INI', 'SNO')}
CLIFF_SET, CLIFF_FIRST, CLIFF_TILES, CLIFF_STEM = 100, 1300, 40, 'HCliff'
RAMP_SET, RAMP_FIRST, RAMP_TILES, RAMP_STEM = 101, 1340, 8, 'HRamp'
FIXED_END = 1380


def main():
    th, out = sys.argv[1].upper(), sys.argv[2]
    name = INI[th][0]
    text = tsdata.read(name, loose=False).decode('latin1')
    t = tsdata.Theatre(name, INI[th][1], text)
    if len(t.sets) > CLIFF_SET or t.tile_count > CLIFF_FIRST:
        raise SystemExit('%s already holds %d sets and %d tiles: the fixed numbers are taken' % (name, len(t.sets), t.tile_count))
    cliff = t.ini['TileSet%04d' % t.set_of('CliffSet')]
    ramp = t.ini['TileSet%04d' % t.set_of('SlopeSetPieces')]
    sections = ['', ';', '; Half-height cliff set: the forty cliff shapes of the Cliff Set, in its order, with a face 2 levels tall.',
                '; Read at tile 1300 in every theatre (HalfCliffSet in [General]); the set numbers before it are left empty.', ';',
                '[TileSet%04d]' % CLIFF_SET, 'SetName = Half Cliff Set', 'FileName = %s' % CLIFF_STEM, 'TilesInSet = %d' % CLIFF_TILES,
                'Morphable = false', 'ShadowCaster = false',
                'LowRadarColor = %s' % cliff['LowRadarColor'], 'HighRadarColor = %s' % cliff['HighRadarColor'],
                'AllowBurrowing=false', 'RequiredForRMG = true', '',
                ';', '; Ramp pieces of the half cliff set: a lane 2 cells long with the end of the cliff line beside it,',
                '; two pieces (the lane\'s two sides) for each of the four directions. Read at tile 1340 (HalfCliffRamps).', ';',
                '[TileSet%04d]' % RAMP_SET, 'SetName = Half Cliff Ramps', 'FileName = %s' % RAMP_STEM, 'TilesInSet = %d' % RAMP_TILES,
                'Morphable = false', 'ShadowCaster = false',
                'LowRadarColor = %s' % ramp['LowRadarColor'], 'HighRadarColor = %s' % ramp['HighRadarColor'],
                'RequiredForRMG = true', '']
    # The set sections end where the animation sections begin; the new sections go right after the last set.
    a = text.index('[TileSet%04d]' % (len(t.sets) - 1))
    b = text.find('\r\n\r\n', a)
    new = text[:b + 2] + '\r\n'.join(sections) + text[b + 2:]
    key = 'CliffSet = %s\r\n' % t.general['CliffSet']
    assert new.count(key) == 1
    new = new.replace(key, key + 'HalfCliffSet = %d\r\nHalfCliffRamps = %d\r\n' % (CLIFF_SET, RAMP_SET))
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, name), 'wb').write(new.encode('latin1'))
    chk = tsdata.parse_ini(new)
    assert chk['TileSet%04d' % CLIFF_SET]['FileName'] == CLIFF_STEM and chk['TileSet%04d' % RAMP_SET]['FileName'] == RAMP_STEM
    for k, v in t.ini.items():              # every stock section unchanged, [General] but for the two keys
        got = dict(chk.get(k))
        if k == 'General':
            assert got.pop('HalfCliffSet') == str(CLIFF_SET) and got.pop('HalfCliffRamps') == str(RAMP_SET)
        assert got == v, k
    again = tsdata.Theatre(name, INI[th][1], new)
    assert len(again.sets) == len(t.sets) and again.tile_count == t.tile_count      # the stock run of sets ends where it did
    print('%s: %s written to %s; stock file %d sets, %d tiles; added set %d (tiles %d..%d) and set %d (tiles %d..%d, kept up to %d)' %
          (th, name, out, len(t.sets), t.tile_count, CLIFF_SET, CLIFF_FIRST, CLIFF_FIRST + CLIFF_TILES - 1,
           RAMP_SET, RAMP_FIRST, RAMP_FIRST + RAMP_TILES - 1, FIXED_END - 1))
    return 0


if __name__ == '__main__':
    sys.exit(main())
