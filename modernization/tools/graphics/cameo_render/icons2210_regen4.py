"""icons2210_regen4 -- the one regeneration of each vehicle-2 icon the grader failed (wave 2200 lane icons2-2210, step 3).

The changes are those written in docs/_triage/icons2-2210-grades.md, section "vehicle-2", under TRUCKAICON, TRUCKBICON,
VISSMLICON and VISLRGICON: inputs unchanged, the named prompt sentences replaced word for word.

    py -I icons2210_regen4.py jobs     _jobs/run2210_regen4.json (attempt2 of each; run2210_step3.json is not touched)
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2210_prep as P  # noqa: E402

STEP3 = P.STUDY + '/_jobs/run2210_step3.json'
JOBS = P.STUDY + '/_jobs/run2210_regen4.json'


def sub(p, old, new):
    assert p.count(old) == 1, (old[:60], p.count(old))
    return p.replace(old, new)


def sub_span(p, start, end, new):
    """Replace the text from `start` through `end` (both occurring once, end after start)."""
    assert p.count(start) == 1, (start[:60], p.count(start))
    i = p.index(start)
    j = p.index(end, i)
    assert p.count(end) == 1, (end, p.count(end))
    return p[:i] + new + p[j + len(end):]


CAB = ('It is a cab-over truck, exactly as in Image 2: the cab is a tall box with a flat, upright front face and NO engine '
       'hood or bonnet in front of it; the front wheel sits under the cab. The cab\'s top part and roof are one pale '
       'grey-white painted block with a thin mid-grey band along its front top edge; the cab\'s front face and its sides '
       'below that block are black-charcoal painted steel. One wide windscreen of dark smoked glass with a faint '
       'lavender-blue tint runs across the upper half of the front face (a single smooth pane with two wipers); below it '
       'a dark grey bumper band carries two square white headlights at the lower corners of the front face. A black '
       'upright exhaust stack with a curved top stands behind the cab at its left rear corner.')

TRUCKA = [
    ('Subject: a truck: a white-cabbed civilian flatbed truck with an empty ochre load bed.',
     'Subject: a civilian flatbed truck. ' + CAB + ' Behind the cab is a long open flatbed, empty: a floor of '
     'ochre-yellow planks inside a low pale grey painted steel side rail on each side, the rails rising a little at the '
     'front and rear ends; one front wheel under the cab and two rear wheels close together under the bed show on the '
     'visible side. Image 2 is a low-resolution voxel model: its square blocks, stair-stepped edges and patchwork of '
     'lighter and darker squares (on the windscreen, the front face, the cab sides and the bed) are NOT the design and '
     'must not be copied: render a real truck whose every surface is smooth, continuous painted steel or glass with '
     'fine wear, dust and grime; no square or block pattern, no translucent or see-through parts, no glossy plastic.'),
]

TRUCKB = [
    ('Subject: a loaded truck: a white-cabbed civilian truck carrying a large ochre cargo crate.',
     'Subject: a loaded civilian truck. ' + CAB + ' Behind the cab a flatbed with low pale grey painted steel side '
     'rails carries one large closed ochre-yellow cargo crate that fills the bed from just behind the cab to the rear '
     'end and stands taller than the cab roof, with darker brown edge battens along all its edges as in Image 2; one '
     'front wheel under the cab and two rear wheels close together under the bed show on the visible side. Image 2 is '
     'a low-resolution voxel model: its square blocks, stair-stepped edges and patchwork of lighter and darker squares '
     'are NOT the design and must not be copied: render a real truck whose every surface is smooth, continuous painted '
     'steel, wood or glass with fine wear, dust and grime; no square or block pattern, no translucent or see-through '
     'parts, no glossy plastic.'),
]

CAMERA_OLD = ('Camera: a camera in front, to the left and above, three-quarter view, as the vehicle cameos show their '
              'vehicles; camera angle and zoom come from Image 1.')
CAMERA_NEW = ('Camera: a camera in front, to the left and well above, looking down at the creature at about 35 to 40 '
              'degrees, the same as the vehicle cameos show their vehicles: its top and the floor around it are seen '
              'from above, as in Image 1; NOT a low camera near floor level; zoom comes from Image 1.')
FRAMING_OLD = ('Framing: the subject fills most of the width of the frame and stands on the floor in the lower part of '
               'the picture; do not zoom out, do not shrink the subject or add empty margins.')

SKIN = ('Its skin is mottled in the colours of Image 2 in roughly equal amounts: large patches of pale-to-mid cool grey '
        'skin and patches of dull orange-brown and rust, with a few small brighter amber spots, and dark red-brown to '
        'near-black in the creases and on the underside; the grey covers about half of the body as broad patches, not '
        'only thin veins. The colours are muted like weathered flesh, NOT a glowing bright yellow-orange, not a '
        'fireball. The surface is wet with a soft sheen and a few small highlights.')
NOFACE = 'No face: no eyes, no eye sockets, no round holes or pits, no dark glossy balls or orbs on or in the body, no mouth, no teeth'

VISSML = [
    ('sub', CAMERA_OLD, CAMERA_NEW),
    ('sub', FRAMING_OLD,
     'Framing: the Visceroid has the size and place of the blur in Image 1, from about 21% to 76% of the frame width, '
     'lying on the floor in the lower part of the picture with floor visible all round it.'),
    ('span', 'Subject: a baby Visceroid:', 'No face, no eyes, no teeth.',
     'Subject: a baby Visceroid: a small, low, rounded blob of wet flesh lying flat on the floor, about half as high as '
     'it is wide, like one soft dome, pushing out only three or four short stubby pseudopods close to its body; its top '
     'is one smooth rounded mound, not a pile of large lobes. ' + SKIN + ' A faint green Tiberium glow on its wet '
     'surface and a small smear of green slime on the floor behind it. ' + NOFACE + '; the folds are shallow creases.'),
]

VISLRG = [
    ('sub', CAMERA_OLD, CAMERA_NEW),
    ('sub', FRAMING_OLD,
     'Framing: the body of the Visceroid has the size and place of the blur in Image 1, from about 23% to 77% of the '
     'frame width, lying on the floor in the lower part of the picture; only the tips of its pseudopods reach further '
     'out, to about 15% and 85% of the width.'),
    ('span', 'Subject: an adult Visceroid:', 'No face, no eyes, no teeth.',
     'Subject: an adult Visceroid: a large heaving mass of wet flesh, clearly bigger and taller than a baby Visceroid: '
     'a high irregular body of several swollen lobes, with five or six thick long pseudopods reaching out across the '
     'floor to both sides and to the front. ' + SKIN + ' A faint green Tiberium glow on its wet surface and a smear of '
     'green slime on the floor around it. ' + NOFACE + ', no muzzle; the folds are shallow creases.'),
]


def apply(p, changes):
    for c in changes:
        if len(c) == 2:
            p = sub(p, *c)
        elif c[0] == 'sub':
            p = sub(p, c[1], c[2])
        else:
            p = sub_span(p, c[1], c[2], c[3])
    return p


def jobs():
    old = {j['id']: j for j in json.load(open(STEP3, encoding='utf-8'))}
    out = []
    for order, (stem, changes) in enumerate((('TRUCKAICON', TRUCKA), ('TRUCKBICON', TRUCKB),
                                             ('VISSMLICON', VISSML), ('VISLRGICON', VISLRG)), 1):
        j = json.loads(json.dumps(old['r2210_' + stem]))
        p = apply(j['prompt'], changes)
        n = P.next_attempt(stem)
        j.update(id='r2210_regen_' + stem, order=order, batch='vehicle-regen', prompt=p,
                 regen_of=old['r2210_' + stem]['output'], grades='docs/_triage/icons2-2210-grades.md#vehicle-2',
                 inputs_exist=all(os.path.exists(x) for x in j['inputs']),
                 output='%s/%s/attempt%d.png' % (P.RAW, stem, n))
        out.append(j)
    json.dump(out, open(JOBS, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    for j in out:
        print(j['id'], j['output'], 'inputs_exist', j['inputs_exist'], 'len', len(j['prompt']))


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'jobs':
        if os.path.exists(JOBS) and '--force' not in sys.argv:
            sys.exit('run2210_regen4.json exists (attempt numbers are fixed once sent); pass --force to rebuild')
        jobs()
    else:
        print(__doc__)
