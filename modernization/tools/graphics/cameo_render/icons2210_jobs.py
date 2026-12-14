"""icons2210_jobs -- browser jobs for the special, vehicle and infantry selection icons (wave 2200 lane icons2-2210, step 3).

Same job format, prompt builder and Standard Style Paragraph as the first batch (icons2119_prompts.py, run2119.json);
the descriptions of five icons are replaced after a second look at their reference pictures, and the two story
characters get their cutscene stills (icons2210_stills.py) as a fourth input. The icons are split, in batch order
special -> vehicle -> infantry, into chunks of at most eight (one browser agent per chunk).

Writes graphics/_cameo_study/hd/full/_jobs/run2210_step3.json and run2210_chunks.json. Does not touch run2119.json,
run2210.json (steps 1 and 2 of the lane), the tech or the civilian batch. (It wrote run2210.json until 2026-12-10, when
icons2210_prep.py rewrote that file with the step 1/2 jobs; the step 3 jobs now have a file of their own.)

    py -I icons2210_jobs.py
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2119_plan as plan  # noqa: E402
import icons2119_prompts as p19  # noqa: E402

JOBS = p19.STUDY + '/_jobs/run2210_step3.json'
CHUNKS = p19.STUDY + '/_jobs/run2210_chunks.json'
OLD = p19.STUDY + '/_jobs/run2119.json'
BATCHES = ['special', 'vehicle', 'infantry']
CHUNK_MAX = 8

DESC = dict(p19.DESC)
DESC.update({
    # The art is not green: unit palette remap ramp (Neutral house, Grey) plus the orange-brown ramp 182..191. The green
    # in play is the goo shader's glow and slime (spritefx SpriteFx_Tag_Visceroid).
    'VISSMLICON': 'a baby Visceroid: a small, low, shapeless blob of glistening wet flesh, mottled orange-brown and pale grey '
                  'with dark red-brown folds, as in Image 2, pushing out a few short stubby pseudopods; a faint green Tiberium '
                  'glow on its wet surface and a small smear of green slime on the floor behind it. No face, no eyes, no teeth.',
    'VISLRGICON': 'an adult Visceroid: a large heaving mass of glistening wet flesh, mottled orange-brown and pale grey with '
                  'dark red-brown folds, as in Image 2, reaching out across the floor with thick pseudopods; a faint green '
                  'Tiberium glow on its wet surface and a smear of green slime on the floor around it. No face, no eyes, no teeth.',
    'JEEPICON': 'a light four-wheeled military utility vehicle (a jeep) in plain grey: a squared bonnet, a boxy closed cab, a '
                'round gun ring with a short machine gun on the roof behind the cab, four big dark tyres.',
    'OXANNAICON': 'Oxanna Kristos, a Nod officer: a young woman with blonde hair tied back, a black beret with a small red Nod '
                  'emblem on its front, a black high-collared Nod uniform with the red shoulder panels of Image 2, dark '
                  'trousers. Her face and hair as in Image 4.',
    'TRATOSICON': 'Tratos, the elder leader of the Forgotten mutants: an old man with short grey hair and a weathered, lined '
                  'face set with small green Tiberium crystal growths on the cheek, the jaw and the forehead, as in Image 4; a '
                  'long pale grey coat-like robe over dark trousers and brown boots, as in Image 2.',
})

STILLS = {
    'OXANNAICON': 'three stills of this character from the game\'s own cutscenes (a close-up in her beret, seated at a command '
                  'console, in a news studio)',
    'TRATOSICON': 'three stills of this character from the game\'s own cutscenes (hooded on a monitor, in profile, a close-up '
                  'of his face)',
}


def chunks(stems):
    n = max(1, math.ceil(len(stems) / CHUNK_MAX))
    size = math.ceil(len(stems) / n)
    return [stems[i:i + size] for i in range(0, len(stems), size)]


def main():
    style = p19.style_paragraph()
    old = {j['subjects'][0]['cam']: j for j in json.load(open(OLD))}
    p19.DESC.clear()
    p19.DESC.update(DESC)
    jobs, plan_out, order = [], [], 0
    for batch in BATCHES:
        entries = [e for e in plan.ICONS if e['batch'] == batch]
        for ci, part in enumerate(chunks([e['stem'] for e in entries])):
            name = '%s-%d' % (batch, ci + 1)
            plan_out.append({'chunk': name, 'batch': batch, 'stems': part})
            for stem in part:
                e = next(x for x in entries if x['stem'] == stem)
                order += 1
                lay = p19.INPUTS + '/%s_layout.png' % stem
                spr = p19.INPUTS + '/%s_sprite.png' % stem
                inputs = [lay, spr, p19.STUDY + '/_inputs/%s.png' % e['backdrop']]
                text = p19.prompt(e, style)
                if stem in STILLS:
                    still = p19.INPUTS + '/%s_stills.png' % stem
                    inputs.append(still)
                    add = ('Image 4 is %s: use it only for the face, the hair and the build, so that the character is '
                           'recognisable; copy none of its backgrounds, lighting or framing, and take the outfit and its '
                           'colours from Image 2. ') % STILLS[stem]
                    text = text.replace(' Camera: ', ' ' + add + 'Camera: ', 1)
                assert text.endswith(style)
                raw = os.path.dirname(old[stem]['output'])
                n = 1
                while os.path.exists('%s/attempt%d.png' % (raw, n)):
                    n += 1
                jobs.append({
                    'id': 'r2210_%s' % stem, 'order': order, 'batch': batch, 'chunk': name, 'kind': 'single',
                    'new_cameo': True, 'faction': e['backdrop'].split('_')[1], 'backdrop': e['backdrop'], 'aspect': '4:3',
                    'subjects': old[stem]['subjects'], 'inputs': inputs,
                    'inputs_exist': all(os.path.exists(i) for i in inputs),
                    'prompt': text, 'output': '%s/attempt%d.png' % (raw, n), 'art_change': old[stem]['art_change'],
                })
    if os.path.exists(JOBS) and '--force' not in sys.argv:
        sys.exit('%s exists (attempt numbers are fixed once sent); pass --force to rebuild' % JOBS)
    json.dump(jobs, open(JOBS, 'w'), indent=1)
    json.dump(plan_out, open(CHUNKS, 'w'), indent=1)
    missing = [j['id'] for j in jobs if not j['inputs_exist']]
    print('jobs', len(jobs), 'missing inputs', missing)
    for c in plan_out:
        print(c['chunk'], len(c['stems']), ' '.join(c['stems']))


if __name__ == '__main__':
    main()
