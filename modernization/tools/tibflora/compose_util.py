from flora import Canvas


def sheet(tiles, cols, gap=3, bg=(0, 0, 0)):
    rows = [tiles[i:i + cols] for i in range(0, len(tiles), cols)]
    cw = [max(rows[r][c].w for r in range(len(rows)) if c < len(rows[r])) for c in range(cols)]
    hs = [max(t.h for t in r) for r in rows]
    s = Canvas(sum(cw) + gap * cols, sum(hs) + gap * len(rows), bg)
    y = 0
    for r, h in zip(rows, hs):
        x = 0
        for c, t in enumerate(r):
            s.paste(t, x, y)
            x += cw[c] + gap
        y += h + gap
    return s
