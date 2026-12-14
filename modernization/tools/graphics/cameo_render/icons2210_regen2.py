"""icons2210_regen2 -- the one regeneration of the two special-2 icons the grader failed (wave 2200 lane icons2-2210, step 3).

The changes are those written in docs/_triage/icons2-2210-grades.md, section "special-2", under each failure:
UFOICON (the sprite's tan-black speckle copied as a square-pixel mosaic: a sprite with the hull smoothed, ports and the
amber light kept, and a layout guide from it) and CKODIAKICON (a straight cut, a floating K_LIGHT1 piece and stray
pixels: a sprite of the C_KODIAK frame plus only K_LIGHT1's running lights, and a layout guide with its left edge faded).

    py -I icons2210_regen2.py inputs   _inputs/icons2210/UFOICON_sprite_smooth/_layout_smooth, CKODIAKICON_sprite_wreck/_layout_wreck
    py -I icons2210_regen2.py jobs     _jobs/run2210_regen2.json (attempt2 of each; run2210_step3.json is not touched)
"""
import json
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2210_prep as P  # noqa: E402

STEP3 = P.STUDY + '/_jobs/run2210_step3.json'
JOBS = P.STUDY + '/_jobs/run2210_regen2.json'
UFO_SPRITE = P.IN + '/UFOICON_sprite_smooth.png'
UFO_LAYOUT = P.IN + '/UFOICON_layout_smooth.png'
KOD_SPRITE = P.IN + '/CKODIAKICON_sprite_wreck.png'
KOD_LAYOUT = P.IN + '/CKODIAKICON_layout_wreck.png'
FORGOTTEN = P.BG + '/bg_forgotten_ground.png'


# ---------------------------------------------------------------------------------------------------------------- inputs
def components(a):
    """8-connected labels of a boolean mask: (labels, {label: size})."""
    H, W = a.shape
    lab = np.zeros(a.shape, np.int32)
    n = 0
    sizes = {}
    for y0, x0 in zip(*np.nonzero(a)):
        if lab[y0, x0]:
            continue
        n += 1
        st = [(y0, x0)]
        lab[y0, x0] = n
        c = 0
        while st:
            y, x = st.pop()
            c += 1
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < H and 0 <= xx < W and a[yy, xx] and not lab[yy, xx]:
                        lab[yy, xx] = n
                        st.append((yy, xx))
        sizes[n] = c
    return lab, sizes


def big_parts(a, min_px):
    """the mask with only its components of at least min_px pixels."""
    lab, sizes = components(a)
    return np.isin(lab, [k for k, c in sizes.items() if c >= min_px])


def masked_median(rgb, valid, keep, k=5):
    """median over a k x k window of the valid pixels only (the grey background never bleeds in); `keep` pixels unchanged."""
    from numpy.lib.stride_tricks import sliding_window_view
    r = k // 2
    f = rgb.astype(np.float32).copy()
    f[~valid] = np.nan
    pad = np.pad(f, ((r, r), (r, r), (0, 0)), constant_values=np.nan)
    win = sliding_window_view(pad, (k, k), axis=(0, 1))          # H, W, 3, k, k
    med = np.nanmedian(win.reshape(win.shape[:3] + (-1,)), axis=3)
    out = rgb.astype(np.float32).copy()
    m = valid & ~keep
    out[m] = med[m]
    return np.clip(out, 0, 255).astype(np.uint8)


def ufo_inputs():
    rgba = P.sprite_rgba(P.IN19 + '/UFOICON_sprite.png')
    rgb = rgba[..., :3].astype(np.int32)
    valid = rgba[..., 3] > 0
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    L = rgb.mean(2)
    port = valid & (b > r + 25) & (b > g + 15) & (L > 60)                   # blue-violet ports and lens
    amber = valid & (r > 150) & (r > b + 40) & (L > 120)                    # the warm light at the left
    amber = big_parts(amber, 40)                                            # the glow, not the hull's warm flecks
    port = big_parts(port, 6)
    keep = port | amber
    km = Image.fromarray((keep * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3))
    keep = (np.asarray(km) > 127) & valid & ((L > 90) | port)               # grow the lights by their bright halo only
    sm = masked_median(rgb.astype(np.uint8), valid, keep, 5)
    out = np.concatenate([sm, rgba[..., 3:4]], 2)
    h, w = out.shape[:2]
    big = Image.fromarray(out, 'RGBA').resize((w * 4, h * 4), Image.NEAREST)
    bg = Image.new('RGBA', big.size, P.GREY + (255,))
    Image.alpha_composite(bg, big).convert('RGB').save(UFO_SPRITE)
    P.layout(out, FORGOTTEN).save(UFO_LAYOUT)
    print('UFO: %d hull pixels smoothed, %d light pixels kept' % ((valid & ~keep).sum(), keep.sum()))


def kodiak_rgba():
    """C_KODIAK frame 0 plus only the K_LIGHT1 pixels that lie on the hull (its running lights), aligned by canvas
    centres like icons2119_refs.compose_building; K_LIGHT2 left out; alpha components under 4 pixels dropped."""
    import icons2119_refs as R
    inv = R.inv
    art, _, _ = inv.merge(inv.ART_FILES)
    terrain = art.get('C_KODIAK', {}).get('TerrainPalette', '')[:1].lower() in inv.YES
    pal = R.palette('ISOTEM.PAL') if terrain else R.neutral_remap(R.palette('UNITTEM.PAL'))
    W, H, fr = R.shp_frames('C_KODIAK', 'T')
    main = R.frame_rgba(W, H, fr[0], pal)
    W2, H2, fr2 = R.shp_frames('K_LIGHT1', 'T')
    li = R.frame_rgba(W2, H2, fr2[0], pal)
    CW, CH = max(W, W2), max(H, H2)
    canv = np.zeros((CH, CW, 4), np.uint8)
    oy, ox = (CH - H) // 2, (CW - W) // 2
    canv[oy:oy + H, ox:ox + W] = main
    hull = canv[..., 3] > 0
    lay = np.zeros_like(canv)
    oy, ox = (CH - H2) // 2, (CW - W2) // 2
    lay[oy:oy + H2, ox:ox + W2] = li
    lay[~hull] = 0                                   # the separate piece and its dot are off the hull: gone
    kept = int((lay[..., 3] > 0).sum())
    canv = R.over(canv, lay)
    # drop isolated specks (components of fewer than 4 pixels, 8-connected)
    a = canv[..., 3] > 0
    lab, sizes = components(a)
    small = [k for k, c in sizes.items() if c < 4]
    canv[np.isin(lab, small)] = 0
    print('Kodiak: palette %s, K_LIGHT1 pixels kept on the hull %d, specks removed %d, components %d'
          % ('ISOTEM' if terrain else 'UNITTEM neutral', kept, len(small), len(sizes)))
    return R.crop(canv, 2), R


def kodiak_inputs():
    rgba, R = kodiak_rgba()
    R.on_grey(rgba, 4).save(KOD_SPRITE)
    fade = rgba.copy()
    ys, xs = np.nonzero(fade[..., 3] > 0)
    x0 = xs.min()
    for i in range(6):                               # fade the leftmost 6 game pixels into the backdrop
        col = fade[:, x0 + i, 3].astype(np.float32)
        fade[:, x0 + i, 3] = (col * (i + 0.5) / 6.0).astype(np.uint8)
    P.layout(fade, FORGOTTEN).save(KOD_LAYOUT)


# ------------------------------------------------------------------------------------------------------------------ jobs
def sub(p, old, new):
    assert p.count(old) == 1, (old[:60], p.count(old))
    return p.replace(old, new)


UFO = [
    ('use it for the design, the shapes, the part count and the paint',
     'use it for the design, the shapes and the part count; its colours give only the dark bronze-black and the '
     'blue-violet light'),
    ('Subject: the Scrin Ship, a crashed alien vessel: a huge dark glossy hull of overlapping curved black plates with '
     'glowing blue-violet ports, its swept prow raised at the top left, half buried in the ground.',
     'Subject: the Scrin Ship, a crashed alien vessel sunk into the floor, with exactly the parts of Image 2: the long '
     'swept prow plate raised at the top, curving from the far left over to the right and down, carrying a cluster of '
     'round blue-violet ports, a second smaller cluster at its right and an oval blue-violet lens under its right tip; '
     'the dark neck under it; the louvred rib block at the left middle with a warm amber light at its lower left; a '
     'tall oval blue-violet port on the central body and a curved blue-violet port on the swept body at the right; the '
     'rounded front hull section with curved blue grooves at the front right; two flat stepped plates splayed on the '
     'ground at the left. The hull is smooth, continuous, glossy black-bronze alien plating with a fine metallic sheen, '
     'like the shell of a dark beetle; warm bronze highlights roll along its edges and ribs. It has NO speckle, NO '
     'square pixels, NO blocky camouflage, NO mosaic and NO glitter anywhere. The ports are recessed lenses of light '
     'with depth, a bright core fading to deep blue-violet and a soft glow on the plates around them, not flat '
     'lavender shapes.'),
]

KOD = [
    ('Subject: the Kodiak Crash: the wrecked sand-gold hull of the GDI Kodiak lying broken on the ground, torn armour '
     'plates, a small flashing light on the wreck.',
     'Subject: the Kodiak Crash: one large wrecked section of the GDI Kodiak\'s weathered sand-gold hull lying broken '
     'on the floor, as in Image 2: a flat armoured deck with a long dark slatted grille in its middle and two raised '
     'hatch blocks at its back corners; its front edge bent down over a dark open underside full of torn ribs and '
     'cables; a tilted ribbed side wall at the lower left sinking into the ground; torn plates and cables spilling out '
     'at the right end; two short rows of three small white running lights on the deck and one small blinking '
     'green-white lamp on the deck\'s back edge. The wreck is one solid, connected object resting on the floor. The '
     'straight vertical line where Image 2 ends at the left, and its straight cut lines at the lower left, are only '
     'the edge of the game\'s picture, not the wreck\'s shape: never cut the hull with a straight line; the hull\'s '
     'left end breaks off in a ragged, crumpled edge of bent plates half buried in the ground. Nothing floats: no '
     'separate piece above or behind the wreck, and no loose single coloured specks, dots or squares in the air or on '
     'the hull.'),
]


def jobs():
    old = {j['id']: j for j in json.load(open(STEP3, encoding='utf-8'))}
    out = []
    for order, (stem, changes, ins) in enumerate((('UFOICON', UFO, [UFO_LAYOUT, UFO_SPRITE]),
                                                  ('CKODIAKICON', KOD, [KOD_LAYOUT, KOD_SPRITE])), 1):
        j = json.loads(json.dumps(old['r2210_' + stem]))
        p = j['prompt']
        for a, b in changes:
            p = sub(p, a, b)
        j['inputs'][0:2] = ins
        n = P.next_attempt(stem)
        j.update(id='r2210_regen_' + stem, order=order, batch='special-regen', prompt=p,
                 regen_of=old['r2210_' + stem]['output'], grades='docs/_triage/icons2-2210-grades.md#special-2',
                 inputs_exist=all(os.path.exists(x) for x in j['inputs']),
                 output='%s/%s/attempt%d.png' % (P.RAW, stem, n))
        out.append(j)
    json.dump(out, open(JOBS, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    for j in out:
        print(j['id'], j['output'], 'inputs_exist', j['inputs_exist'])


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'inputs':
        os.makedirs(P.IN, exist_ok=True)
        ufo_inputs()
        kodiak_inputs()
    elif cmd == 'jobs':
        if os.path.exists(JOBS) and '--force' not in sys.argv:
            sys.exit('run2210_regen2.json exists (attempt numbers are fixed once sent); pass --force to rebuild')
        jobs()
    else:
        print(__doc__)
