"""icons2210_regen3 -- the one regeneration of the vehicle-1 icon the grader failed (wave 2200 lane icons2-2210, step 3).

The changes are those written in docs/_triage/icons2-2210-grades.md, section "vehicle-1", under BUSICON (whole engine
hood black, enlarged past its layout guide, plain roof): inputs unchanged, two prompt sentences replaced.

    py -I icons2210_regen3.py jobs     _jobs/run2210_regen3.json (attempt2 of BUSICON; run2210_step3.json is not touched)
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2210_prep as P  # noqa: E402

STEP3 = P.STUDY + '/_jobs/run2210_step3.json'
JOBS = P.STUDY + '/_jobs/run2210_regen3.json'


def sub(p, old, new):
    assert p.count(old) == 1, (old[:60], p.count(old))
    return p.replace(old, new)


BUS = [
    ('Subject: a school bus: a long civilian bus with a flat pale roof and a dark front.',
     'Subject: a school bus, exactly as in Image 2: a long boxy civilian bus with a short engine hood in front of the '
     'windscreen. The whole body, the flat roof AND the top of the engine hood and its fenders are the same pale grey '
     'paint as in Image 2, with the hood\'s panel seams as thin dark lines; only the front face of the nose (the grille '
     'and the big rounded front bumper block below it) is dark charcoal. The engine hood is NOT black. A long dark '
     'window band runs along the side under the roof edge, with a thin brown strip above it; small dark lamp blocks sit '
     'at the four corners of the roof; the rear bumper is dark; one front wheel under the hood and one rear wheel show '
     'on the visible side. The roof is semi-matte painted steel with dust, grime streaks and edge wear like the sides, '
     'not a clean plain panel.'),
    ('Framing: the subject fills most of the width of the frame and stands on the floor in the lower part of the '
     'picture; do not zoom out, do not shrink the subject or add empty margins.',
     'Framing: the bus has exactly the size and place it has in Image 1: from about 21% to 79% of the frame width and '
     'from about 23% to 84% of the frame height, standing on the floor with the dark floor and wall visible all round '
     'it; do not zoom in and do not enlarge it toward the frame edges.'),
]


def jobs():
    old = {j['id']: j for j in json.load(open(STEP3, encoding='utf-8'))}
    out = []
    for order, (stem, changes) in enumerate((('BUSICON', BUS),), 1):
        j = json.loads(json.dumps(old['r2210_' + stem]))
        p = j['prompt']
        for a, b in changes:
            p = sub(p, a, b)
        n = P.next_attempt(stem)
        j.update(id='r2210_regen_' + stem, order=order, batch='vehicle-regen', prompt=p,
                 regen_of=old['r2210_' + stem]['output'], grades='docs/_triage/icons2-2210-grades.md#vehicle-1',
                 inputs_exist=all(os.path.exists(x) for x in j['inputs']),
                 output='%s/%s/attempt%d.png' % (P.RAW, stem, n))
        out.append(j)
    json.dump(out, open(JOBS, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    for j in out:
        print(j['id'], j['output'], 'inputs_exist', j['inputs_exist'])


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'jobs':
        if os.path.exists(JOBS) and '--force' not in sys.argv:
            sys.exit('run2210_regen3.json exists (attempt numbers are fixed once sent); pass --force to rebuild')
        jobs()
    else:
        print(__doc__)
