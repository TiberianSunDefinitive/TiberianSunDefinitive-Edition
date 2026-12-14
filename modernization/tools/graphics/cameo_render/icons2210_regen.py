"""icons2210_regen -- the one regeneration of the three corrections the grader failed (wave 2200 lane icons2-2210, step 1).

The changes are those written in docs/_triage/icons2-2210-grades.md, section "Corrections", under each failure:
MECHBAYICON (sign size, heavy rim, lean), CAHOSPICON (pad and X rendered as paint, X height, sharp concrete, round
hatch, plant boxes) and CAARAYICON (dish 4 at the front corner, with a sprite whose front-corner object is redrawn as a
plain dish and a layout guide made from it; dish 3 tilted to the sky).

    py -I icons2210_regen.py inputs     _inputs/icons2210/CAARAYICON_sprite_dish.png and CAARAYICON_layout_dish.png
    py -I icons2210_regen.py jobs       _jobs/run2210_regen.json (attempt3 of each; run2210.json is not touched)
"""
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2210_prep as P  # noqa: E402

JOBS = P.STUDY + '/_jobs/run2210_regen.json'
DISH_SPRITE = P.IN + '/CAARAYICON_sprite_dish.png'
DISH_LAYOUT = P.IN + '/CAARAYICON_layout_dish.png'


# ---------------------------------------------------------------------------------------------------------------- inputs
def dish_sprite():
    """The 4x hard-pixel CAARAY sprite with the front-corner object (x 205-285, y 225-310) redrawn as a plain grey dish:
    a tilted ellipse, darker bowl, three dark struts to a small feed horn, a short pedestal; the thin pole at its left
    is the sprite's own and stays. Drawn at 1x game pixels (the sprite's 4x4 blocks) so it stays a hard-pixel sprite."""
    src = Image.open(P.IN19 + '/CAARAYICON_sprite.png').convert('RGB')
    W, H = src.size
    S = 16                                      # supersampling per game pixel
    w1, h1 = W // 4, H // 4
    big = Image.new('RGBA', (w1 * S, h1 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)

    def g(x, y):                                # 4x-sprite coordinates -> supersampled canvas
        return x / 4.0 * S, y / 4.0 * S

    # pedestal under the dish (dark grey block standing on the slab near the front corner)
    d.polygon([g(240, 282), g(258, 282), g(260, 304), g(238, 304)], fill=(70, 70, 72, 255))
    d.polygon([g(258, 282), g(266, 286), g(266, 300), g(260, 304)], fill=(52, 52, 54, 255))
    # the dish: a tilted ellipse (bowl tilted back to the sky, turned to the viewer and the right)
    cx, cy, ax, by, ang = 250.0, 262.0, 38.0, 26.0, np.radians(-18.0)
    t = np.linspace(0, 2 * np.pi, 180, endpoint=False)

    def ell(sx, sy, ox=0.0, oy=0.0):
        xs = cx + ox + sx * np.cos(t) * np.cos(ang) - sy * np.sin(t) * np.sin(ang)
        ys = cy + oy + sx * np.cos(t) * np.sin(ang) + sy * np.sin(t) * np.cos(ang)
        return [g(x, y) for x, y in zip(xs, ys)]

    d.polygon(ell(ax + 1, by + 1, 1, 2), fill=(44, 44, 46, 255))      # dark outer edge / back of the dish
    d.polygon(ell(ax, by), fill=(206, 206, 208, 255))                 # rim (lit)
    d.polygon(ell(ax - 5, by - 5, 1, 1), fill=(88, 88, 92, 255))      # bowl, shaded inside under the upper rim
    d.polygon(ell(ax - 11, by - 9, 4, 3), fill=(118, 118, 122, 255))  # lighter toward the lower right of the bowl
    d.polygon(ell(ax - 19, by - 14, 6, 5), fill=(148, 148, 152, 255))
    d.polygon(ell(ax - 27, by - 18, 8, 6), fill=(168, 168, 172, 255))
    # three dark feed struts from the rim to a small feed horn in front of the centre
    horn = (cx + 8, cy + 6)
    for k in (np.radians(200), np.radians(-40), np.radians(80)):
        rx = cx + ax * np.cos(k) * np.cos(ang) - by * np.sin(k) * np.sin(ang)
        ry = cy + ax * np.cos(k) * np.sin(ang) + by * np.sin(k) * np.cos(ang)
        d.line([g(rx, ry), g(*horn)], fill=(26, 26, 28, 255), width=int(S * 1.25))
    hx, hy = g(*horn)
    d.ellipse((hx - S * 1.8, hy - S * 1.5, hx + S * 1.8, hy + S * 1.5), fill=(30, 30, 32, 255))

    small = big.resize((w1, h1), Image.BOX)
    patch = np.asarray(small.resize((W, H), Image.NEAREST), np.float32)
    a = patch[..., 3:4] / 255.0
    a = (a > 0.45).astype(np.float32)           # hard pixels, no soft fringe
    out = np.asarray(src, np.float32) * (1 - a) + patch[..., :3] * a
    os.makedirs(P.IN, exist_ok=True)
    Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).save(DISH_SPRITE)
    P.layout(P.sprite_rgba(DISH_SPRITE), P.BG + '/bg_forgotten_ground.png').save(DISH_LAYOUT)
    print('wrote', DISH_SPRITE, DISH_LAYOUT)


# ------------------------------------------------------------------------------------------------------------------ jobs
def sub(p, old, new):
    assert p.count(old) == 1, (old[:60], p.count(old))
    return p.replace(old, new)


MECH = [
    ('about one sixth as wide as the whole building;',
     'The sign is BIG: the disc is a little WIDER than the open service bay door directly below it (as in Image 2, where '
     'the dark ring is wider than the bay opening), about one sixth of the whole building\'s width, the largest single '
     'object at the front of the roof. Do not make it smaller than the bay door.'),
    ('a thick dark charcoal rim around a plain white face;',
     'a HEAVY dark charcoal rim: on each side the rim band is about a quarter of the disc\'s diameter, so the white face '
     'fills only the middle half of the disc, like the heavy rim of the game\'s own sign in Image 4 and the dark ring '
     'around the small white centre in Image 2; it leans back a little, so it looks somewhat wider than tall; the white '
     'face is brightest in its lower middle.'),
    (' its lower edge sits on the roof edge', ' Its lower edge sits on the roof edge'),
]

HOSP = [
    ('the pad is a clean, solid white painted disc lying flat on the roof, seen in the isometric view as a flat ellipse '
     'about 2.4 times as wide as it is tall; no roof joints, tile lines or grid lines cross the pad, and the paint is '
     'clean, not speckled.',
     'the pad is a white painted disc lying flat on the roof, seen in the isometric view as a flat ellipse about 2.4 '
     'times as wide as it is tall. The pad and the X are paint on the concrete roof, rendered with the same 3D CG '
     'lighting and surface as the roof around them: a gentle light falloff across the disc from the upper left, a faint '
     'fine concrete tooth showing through the paint, soft edges where the paint meets the concrete; the white is a '
     'bright off-white just below pure white (never a flat clipped white); the yellow X has the same falloff and tooth. '
     'NOT a flat 2D graphic, NOT a sticker, NOT vector shapes. Still no roof joints, tile lines or grid lines across the '
     'pad and no weathering speckle.'),
    ('its full height half of the pad\'s height,',
     'its full height half of the pad\'s height, so the arm ends stay a quarter of the pad\'s height away from the rim '
     'at the top and at the bottom,'),
    ('Colour: flat bright safety-yellow paint,', 'Colour: bright safety-yellow paint,'),
    ('No red cross, no lettering, no signs.',
     'No red cross, no lettering, no signs. Roofs and walls in fine cast-concrete micro-texture with crisp panel edges '
     'and soft ambient occlusion in the seams, as sharp as the rest of the icon set; NOT smooth airbrushed panels with '
     'blotchy stain patches. Right of the pad, a low ROUND grey roof hatch (a short round cap, as in Image 2), not a '
     'square box; small rooftop plant boxes on the lower wings.'),
]

ARAY = [
    ('tilted back so its bowl faces the sky and the front-left, with crossed feed struts;',
     'tilted well back so its bowl faces mostly up to the sky and to the front-left, with crossed feed struts;'),
    ('(4) at the front right of the slab, low down, to the right of the control building (the bottom centre-right of '
     'Image 2): a large grey satellite dish, the widest of the four (about a quarter of the station\'s width), standing '
     'on a short pedestal close to the ground, its bowl tilted back toward the sky and turned toward the viewer and the '
     'right, so it is seen as a tilted ellipse; dark feed struts converge from its rim to a small feed horn in front of '
     'its centre, and a thin upright support pole stands at its left. Dish 4 is a dish: NOT a fan, NOT a propeller, NOT '
     'a turbine, NOT a machine, NOT an angular housing, NOT a cable junction.',
     '(4) dish 4 stands AT THE FRONT CORNER of the slab, the slab\'s lowest and nearest corner in the picture, directly '
     'in front of the right end of the low grey control building and partly overlapping it: a large grey satellite dish, '
     'the widest of the four (about a quarter of the station\'s width), on a short pedestal on the slab next to that '
     'corner, its lower rim coming down nearly to the slab\'s front edge, so it is the nearest and lowest object in the '
     'picture; its bowl is tilted back toward the sky and turned toward the viewer and the right, seen as a tilted '
     'ellipse; three dark feed struts converge from its rim to a small feed horn in front of its centre; a thin upright '
     'pole stands at its left. Nothing else stands at the front corner: NO rounded hoods, NO humped housings, NO pillar '
     'block, NO flat angled panel or plate, NO tripod mast there: dish 4 takes that whole place. The right-hand part of '
     'the slab beside the dark cabinets has NO dish, only the small low dark box of Image 2. Exactly four dishes. Dish 4 '
     'is a dish: NOT a fan, NOT a propeller, NOT a turbine, NOT a machine, NOT an angular housing, NOT a cable junction.'),
]


def jobs():
    old = {j['id']: j for j in json.load(open(P.JOBS, encoding='utf-8'))}
    out = []
    for order, (stem, changes) in enumerate((('MECHBAYICON', MECH), ('CAHOSPICON', HOSP), ('CAARAYICON', ARAY)), 1):
        j = json.loads(json.dumps(old['r2210_' + stem]))
        p = j['prompt']
        for a, b in changes:
            p = sub(p, a, b)
        if stem == 'CAARAYICON':
            j['inputs'][0:2] = [DISH_LAYOUT, DISH_SPRITE]
        n = P.next_attempt(stem)
        j.update(id='r2210_regen_' + stem, order=order, batch='corrections-regen', prompt=p,
                 regen_of=old['r2210_' + stem]['output'], grades='docs/_triage/icons2-2210-grades.md#corrections',
                 inputs_exist=all(os.path.exists(x) for x in j['inputs']),
                 output='%s/%s/attempt%d.png' % (P.RAW, stem, n))
        out.append(j)
    json.dump(out, open(JOBS, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    for j in out:
        print(j['id'], j['output'], 'inputs_exist', j['inputs_exist'])


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'inputs':
        dish_sprite()
    elif cmd == 'jobs':
        if os.path.exists(JOBS) and '--force' not in sys.argv:
            sys.exit('run2210_regen.json exists (attempt numbers are fixed once sent); pass --force to rebuild')
        jobs()
    else:
        print(__doc__)
