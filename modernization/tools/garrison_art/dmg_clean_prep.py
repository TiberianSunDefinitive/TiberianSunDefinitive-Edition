"""dmg_clean_prep.py KEY1 ...: prepare paired 4:3 inputs for damaged clean buildings (unfortified ruins).

For each damaged key <NAME>_<T|A>1 in fitted/, writes:
  inputs/c_<KEY1>_small.png          Image 1: approved damaged fortified art (neutral grey accent) on #0000FF
  inputs/c_<KEY1>_ref.png            Image 2: un-melted bicubic 1999 bare damaged sprite (frame 1), same framing
  inputs/c_<KEY1>.json               metadata compatible with clean_merge.py
  inputs/prompts/prompt_c_<KEY1>.txt tailored de-fortification prompt preserving all battle damage
"""
import json, os, sys
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import prep as P
import clean_prep as CP

SMALL = (1168, 876)

PROMPT_TMPL = """EDIT Image 1 IN PLACE: take ALL added military fortifications away from this battle-damaged ruin. Image 1 is one finished isometric pre-rendered 3D ruined building on flat pure blue #0000FF. Return the exact same picture, same 4:3 framing, same size, position, camera angle, and flat #0000FF background, showing the bare battle-damaged ruin BEFORE soldiers fortified it.

REMOVE COMPLETELY (only added military fortifications):
- ALL khaki burlap sandbags and spilled sandbag fragments;
- ALL riveted steel barricade plates with firing slits (rendered neutral grey in Image 1);
- ALL hanging cloth banners or torn cloth banner remnants;
- ALL nailed wooden barricade planks, corrugated barricade sheets, military ammo crates, barbed-wire coils, and loose barricade I-beams lying outside the walls.
Keep original building wreckage, broken walls, collapsed slabs, exposed rebar/rafters, rubble piles, original yard props/poles/fences/lamps, and snow visible in Image 2. Nothing of the removed fortifications or their shadows remains; where they stood on bare ground there is only flat pure blue #0000FF.

BEHIND THEM, reconstruct the bare ruined building matching Image 2 (the bare 1999 damaged sprite in the exact same framing):
- Image 2 shows WHERE the bare ruined wall bases, broken openings, ground rubble, snow drifts, and clean silhouette edges sit (do NOT copy Image 2's pixelation or blur).
- Match Image 1's exact crisp late-1990s 3ds Max 3D surface quality, lighting from upper left, materials, weathering, rust chips, soot, and matte snow.
- DO NOT repair, clean up, or rebuild the battle damage! Keep every collapse, crater, crack, soot stain, broken roof, exposed beam, and rubble pile completely unchanged.

CHANGE NOTHING ELSE. Every pixel of the building not covered by removed fortifications stays identical to Image 1.
{SNOW_NOTE}
ORIGINAL BUILDING CONTEXT: {BUILDING}

Add nothing new: no new rubble, objects, people, text, ground, pavement, or cast shadows on the blue. Background stays perfectly flat #0000FF.
"""


def run(key1):
    d = os.path.join(P.OUT, 'fitted', key1)
    f = json.load(open(d + '/fit.json'))
    I = os.path.join(P.OUT, 'inputs')
    os.makedirs(os.path.join(I, 'prompts'), exist_ok=True)
    box = f['box']
    bw, bh = box[2] - box[0], box[3] - box[1]
    sc = min(P.GW * 0.94 / bw, P.GH * 0.94 / bh)
    w, h = round(bw * sc), round(bh * sc)
    at = [(P.GW - w) // 2, (P.GH - h) // 2, w, h]

    # Image 1: fitted damaged master4x (neutral grey where accent was) on flat blue
    m = np.asarray(Image.open(d + '/master4x.png').convert('RGBA'))
    CP.paste(m, at).resize(SMALL, Image.LANCZOS).save(os.path.join(I, f'c_{key1}_small.png'))

    # Image 2: bare 1999 damaged sprite (frame 1), bicubic on blue (crisp layout, no clay smear)
    o, _ = P.body(f['name'], f['th'], f['frame'])
    o = P.crop(o, (o.shape[1] // 2, o.shape[0] // 2), box, 0)
    s = np.empty((P.GH, P.GW, 3), np.uint8); s[:] = P.BLUE
    c1 = np.where(o[..., 3:] > 0, o[..., :3], np.array(P.BLUE, np.uint8)).astype(np.uint8)
    s[at[1]:at[1] + h, at[0]:at[0] + w] = np.asarray(Image.fromarray(c1).resize((w, h), Image.BICUBIC))
    Image.fromarray(s).resize(SMALL, Image.LANCZOS).save(os.path.join(I, f'c_{key1}_ref.png'))

    # Metadata compatible with clean_merge.py
    json.dump(
        dict(size=[P.GW, P.GH], cells=[dict(name=f['name'], th=f['th'], frame=f['frame'], box=box, cell=[0, 0, P.GW, P.GH], at=at, scale=sc)]),
        open(os.path.join(I, f'c_{key1}.json'), 'w'),
        indent=1,
    )

    ds = json.load(open(os.path.join(P.OUT, 'descriptions.json'), encoding='utf-8'))
    ds_pod = json.load(open(os.path.join(P.OUT, 'descriptions_pod.json'), encoding='utf-8'))
    key0 = key1[:-1] + '0'
    key0_t = key1[:-3] + '_T0'
    desc = ds_pod.get(key0) or ds.get(key0) or ds_pod.get(key0_t) or ds.get(key0_t) or ''
    snow_note = (
        '\nSNOW NOTE: Preserve the exact matte, crisp, settled blue-white snow, dusting, drifts, and icicles of Image 1; '
        'restore clean snow or bare ground behind removed sandbags exactly where Image 2 shows snow vs blue background.\n'
        if f['th'] == 'A' else ''
    )
    prompt = PROMPT_TMPL.replace('{BUILDING}', desc).replace('{SNOW_NOTE}', snow_note)
    open(os.path.join(I, 'prompts', f'prompt_c_{key1}.txt'), 'w', encoding='utf-8').write(prompt)
    print(f'{key1}: ok box={box}')


if __name__ == '__main__':
    keys = sys.argv[1:]
    if not keys:
        keys = sorted(k for k in os.listdir(os.path.join(P.OUT, 'fitted')) if k.endswith(('T1', 'A1')))
    for k in keys:
        run(k)
