"""Prepare the game's generated ground sets for the FinalSun map editor (reads only; writes a new folder).

The game writes its generated sets to <game or scratch folder>/Cache/LatGen/editor/<THEATRE>/ whenever a theatre
with generated sets loads: the tile files of each set (16 flat tiles of a ground set, or one slope per stock slope of a
slope set), <THEATRE>_latgen.ini (the [TileSetNNNN] sections) and
<THEATRE>_latgen.txt. This tool checks that export against the editor's theatre file and writes, into <out>:
  - a copy of the editor's theatre INI with the generated sections added at the end (the editor's own file is not
    changed);
  - the tile files, to copy where the editor reads loose tile art (the Tiberian Sun folder it is pointed at).

Run: py -I editor_files.py <export folder> <editor theatre ini> <out folder> [sheet.png]
  for example: py -I editor_files.py C:/Westwood/SUN/Cache/LatGen/editor/TEMPERAT
                   C:/Westwood/SUN-work/source/Extras/FinalSun/temperat.ini C:/Westwood/SUN-dist/_build/finalsun-latgen
"""
import sys, os, re, glob, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tsdata


def main():
    export, editor_ini, out = sys.argv[1], sys.argv[2], sys.argv[3]
    add = [p for p in glob.glob(os.path.join(export, '*_latgen.ini'))]
    if len(add) != 1:
        print('no <THEATRE>_latgen.ini in', export)
        return 1
    add_text = open(add[0], 'rb').read().decode('latin1')
    sections = re.findall(r'^\[TileSet(\d{4})\]', add_text, re.M)
    if not sections:
        print('the export names no tile set')
        return 1
    first = int(sections[0])
    need = re.search(r'tile sets 0 to (\d+) with (\d+) tiles', add_text)
    want_sets, want_tiles = int(need.group(1)) + 1, int(need.group(2))

    text = open(editor_ini, 'rb').read().decode('latin1')
    suffix = os.path.splitext(glob.glob(os.path.join(export, '*01.*'))[0])[1][1:]
    th = tsdata.Theatre(None, suffix, text)
    print('editor file: %d tile sets, %d tiles; the export starts at set %d, tile %d' % (len(th.sets), th.tile_count, first, want_tiles))
    if len(th.sets) != want_sets or th.tile_count != want_tiles:
        print('MISMATCH: the editor file must hold exactly %d sets and %d tiles before the generated sets.' % (want_sets, want_tiles))
        print('Set FirstSet= and FirstTile= of the theatre in LATGEN.INI to %d and %d, or use the matching editor file.' % (len(th.sets), th.tile_count))
        return 1

    os.makedirs(out, exist_ok=True)
    body = add_text[add_text.index('[TileSet%04d]' % first):]
    merged = text.rstrip('\r\n') + '\r\n\r\n; Generated ground sets (from the game: ' + os.path.basename(add[0]) + ')\r\n' + body
    open(os.path.join(out, os.path.basename(editor_ini)), 'wb').write(merged.encode('latin1'))
    tiles = sorted(glob.glob(os.path.join(export, '*.' + suffix)))
    bad = 0
    for p in tiles:
        data = open(p, 'rb').read()
        t = tsdata.Tmp(data)
        c = t.cells[0] if t.cells else None
        # A flat tile of a ground set, or tile N of a slope set: the stock slope of ramp type N.
        number = int(re.search(r'(\d\d)\.[^.]+$', p).group(1))
        ok = (t.cx, t.cy, t.w, t.h) == (1, 1, 48, 24) and c is not None and len(c['pix']) == 576 and c['ramp'] in (0, number)
        bad += 0 if ok else 1
        shutil.copyfile(p, os.path.join(out, os.path.basename(p)))
    check = tsdata.Theatre(None, suffix, merged)
    print('wrote %s with %d sets, %d tiles; %d tile files copied, %d not a valid one-cell tile' % (
        os.path.join(out, os.path.basename(editor_ini)), len(check.sets), check.tile_count, len(tiles), bad))
    for i in range(want_sets, len(check.sets)):
        files = [q for q in tiles if os.path.basename(q).lower().startswith(check.sets[i][1].lower())]
        cells = [tsdata.Tmp(open(q, 'rb').read()).cells[0] for q in files]
        print('  set %d %r file %s tiles %d..%d: %d files, ramp types %s, land types %s' % (i, check.sets[i][0], check.sets[i][1], check.sets[i][3],
              check.sets[i][3] + check.sets[i][2] - 1, len(files), sorted(set(c['ramp'] for c in cells)), sorted(set(c['tile_type'] for c in cells))))

    if len(sys.argv) > 4:
        from PIL import Image, ImageDraw
        pal = tsdata.palette(suffix)
        S, PER = 3, 10
        bw, bh = 48 * S + 8, 48 * S + 22
        rows = (len(tiles) + PER - 1) // PER
        sheet = Image.new('RGB', (PER * bw + 8, rows * bh + 26), (38, 38, 38))
        d = ImageDraw.Draw(sheet)
        d.text((8, 4), 'The exported tile files as the editor will show them, from set %d: a ground set (tile 1 plain, 2 to 16 pieces) or a slope set (tile N = stock slope N)' % first, fill=(255, 255, 255))
        for i, p in enumerate(tiles):
            c = tsdata.Tmp(open(p, 'rb').read()).cells[0]
            im = Image.new('RGB', (48, 48), (0, 0, 255))
            rect = tsdata.diamond_to_rect(c['pix'])
            for y in range(24):
                for x in range(48):
                    if rect[y][x]:
                        im.putpixel((x, y + 24), pal[rect[y][x]])
            if c['extra'] is not None:
                for y in range(c['eh']):
                    for x in range(c['ew']):
                        v = c['extra'][x + y * c['ew']]
                        bx, by = c['ex'] - c['x'] + x, c['ey'] - c['y'] + y + 24
                        if v and 0 <= bx < 48 and 0 <= by < 48:
                            im.putpixel((bx, by), pal[v])
            x0 = 8 + (i % PER) * bw
            y0 = 24 + (i // PER) * bh
            d.text((x0, y0), '%s land %d ramp %d' % (os.path.basename(p), c['tile_type'], c['ramp']), fill=(170, 200, 255))
            sheet.paste(im.resize((48 * S, 48 * S), Image.NEAREST), (x0, y0 + 12))
        sheet.save(sys.argv[4])
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
