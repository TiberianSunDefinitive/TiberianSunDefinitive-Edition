"""hd_api_run -- HD faithful cameo generation through the Gemini image API (model gemini-nano-banana-2.1).

Usage (Python launcher "py"; standard library plus Pillow only):

    py -I hd_api_run.py KEYFILE prep                      # build the derived reference crops (no API call)
    py -I hd_api_run.py KEYFILE models                    # GET the model metadata (one cheap call, no generation)
    py -I hd_api_run.py KEYFILE probe                     # one tiny generation to learn the request/response shape
    py -I hd_api_run.py KEYFILE gen ORCAICON              # next attempt for one subject
    py -I hd_api_run.py KEYFILE gen ORCAICON --extra "text appended to the prompt" --note "why"
    py -I hd_api_run.py KEYFILE show ORCAICON             # print the prompt and the input list, no API call

KEYFILE is the path of a file that holds the API key. The key is read at run time, sent only in the
x-goog-api-key header, and is never printed, logged, written or put in a URL. Any text that comes back from
the server is scrubbed of the key before it is shown or stored.

Only the prompt and the reference images (base64, inline) are sent. Outputs go to
graphics\\_cameo_study\\hd\\pilot_api\\<CAMEO>\\attempt<N>.png with attempt<N>.json (prompt, input file names,
model, finish reason, usage; no key). Every HTTP request is appended to pilot_api\\_calls.jsonl.
Nothing is installed into the game and no existing art is replaced.
"""
import os, sys, io, json, time, base64, argparse, urllib.request, urllib.error

HERE = os.path.dirname(os.path.abspath(__file__))
GFX = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'graphics'))
STUDY = os.path.join(GFX, '_cameo_study')
HD = os.path.join(STUDY, 'hd')
OUT = os.path.join(HD, 'pilot_api')
INP = os.path.join(OUT, '_inputs')
REFS = os.path.join(INP, 'refs')
ARCHIVE = os.path.join(STUDY, 'archive')
WIKI = os.path.join(STUDY, 'wiki')
CG = os.path.join(HD, 'cybergooch_refs')
CAND = os.path.join(STUDY, 'render_own', 'full_set', '_cand')
CALLS = os.path.join(OUT, '_calls.jsonl')

MODEL = 'gemini-nano-banana-2.1'
BASE = 'https://generativelanguage.googleapis.com/v1beta/models/' + MODEL
URL_GEN = BASE + ':generateContent'
URL_META = BASE

ASPECT = '4:3'
SIZE = '1K'

# ---------------------------------------------------------------------------------------------- subjects
# refs: list of (file, role text). The role text finishes the sentence "Image N is ...".
CG_ROLE = ('a 3D render of the same subject (reference render). Use it ONLY for true shape, part count, proportions, '
           'surface material and mechanical detail. NEVER copy its camera angle, pose, framing, margins, decals, numbers or background')
TS_ROLE = ('an official Tiberian Sun art render of the same subject. Use it ONLY for true shape, part count, proportions, '
           'colours and surface detail. NEVER copy its camera angle, pose, framing, margins, decals, numbers or background')

SUBJECTS = {
    'ORCAICON': dict(
        label='Orca Fighter', theme='gdi', kind='sky', shadow='sky',
        desc=('the GDI Orca Fighter VTOL aircraft seen from above and in front, nose at the lower left: an angled silver-grey armour plate over the nose, '
              'flanked on each side by a short boxy rocket pod whose front face shows a cluster of red rocket tubes, small engine glows at the outer ends of the pods, '
              'one long thin tail boom running to the upper right and ending in a Y-shaped tail with three fins'),
        colour='desert gold and tan hull, silver-grey nose plate, red rocket tubes',
        add=('No glass bubble canopy, no side air intakes, no twin tail booms, no fins on a crossbar, no extra wings. '
             'The airframe has exactly one fuselage, two rocket pods and one tail boom.'),
        refs=[('refs/ORCA_fighter_official.png',
               'the official Tiberian Sun render of the Orca Fighter, upscaled (a single aircraft with its nose at the lower left and its tail boom to the upper right). It is the SAME airframe as Image 1: '
               'one fuselage, a silver angled nose plate, two side rocket pods with red rocket tubes, one single tail boom with a Y-shaped three-fin tail. '
               'Use it for the true airframe shape and surface detail. NEVER copy its camera angle, framing or background'),
              ('refs/ORCA_fighter_headon.png',
               'a second official Tiberian Sun render of the same Orca Fighter, seen head-on, upscaled. It shows the silver nose plate in the middle and the two rocket pods '
               'with their red rocket tubes and glowing engine ends on each side. Use it only to understand the nose plate and pods. NEVER copy its camera angle or background'),
              ('refs/ORCA_voxel_ingame.png',
               'the in-game Tiberian Sun voxel model of the Orca Fighter at about the same camera angle as Image 1. Use it only for the part layout '
               '(body, two side pods, single tail boom, tail). It is blocky and its tail differs slightly from Image 1: follow Image 1 for the exact pose and tail shape '
               'and replace the blocky voxel surface with smooth detailed 3D surface')]),
    'WEAPICON': dict(
        label='GDI War Factory', theme='gdi', kind='ground', shadow='ground',
        desc=('the COMPLETE GDI War Factory building from a high isometric camera angle: the tall gold armoured ramp wing at the left with a yellow-gold sloped ramp panel, '
              'the grey curved steel barrel vault roof of the vehicle bay at the right, the roof machinery and fans at the top, '
              'standing on its pale concrete foundation slab with the black-and-yellow hazard striped vehicle apron at the front right'),
        colour='gold and tan armour, grey steel, pale grey concrete base, yellow and black hazard stripes',
        add=('Keep the zoom of Image 1. The building sits on its pale concrete slab, and the black-and-yellow striped apron runs out at the bottom right exactly as far as Image 1 shows it, '
             'continuing off the frame edge where Image 1 does. Do not shrink the building to fit the whole slab and do not cut the slab or apron short of where Image 1 shows them.'),
        refs=[('../../cybergooch_refs/WEAPICON_cybergooch_ref.png', CG_ROLE + '. It shows the whole structure including its concrete base slab and hazard-striped apron: reproduce all of it'),
              ('refs/WEAP_ingame.png', 'the in-game Tiberian Sun War Factory with all its sprite layers and its base, at the same camera angle as Image 1 (small, soft). '
               'Copy its layers, base and hazard apron layout; take sharp detail from Image 2')]),
}

# Filled in below by add() so the table stays readable.


def add(cam, label, theme, kind, shadow, desc, colour, refs, extra_text=''):
    SUBJECTS[cam] = dict(label=label, theme=theme, kind=kind, shadow=shadow, desc=desc, colour=colour, refs=refs, add=extra_text)


add('SMCHICON', 'Wolverine', 'gdi', 'ground', 'ground',
    'the GDI Wolverine bipedal walker mech standing, seen from the front, with twin rotary gatling-gun arms, a boxy armoured torso and two bent legs',
    'desert gold and tan armour, dark grey joints and gun barrels',
    [('../../cybergooch_refs/SMCHICON_cybergooch_ref.png', CG_ROLE + ' (also ignore the muzzle flash and the number on the torso)')])
add('MMCHICON', 'Titan', 'gdi', 'ground', 'ground',
    'the GDI Titan medium walker mech striding, with a boxy armoured torso, a long thin gun barrel pointing to the lower left, and two bent legs; only ONE Titan',
    'desert gold and tan armour, dark grey gun barrel and joints',
    [('refs/MMCH_titan_lead.png', CG_ROLE + ' (one Titan only; ignore the numbers and the emblem painted on its legs and body, do not copy any of them)')],
    'The picture has exactly one Titan, with no numbers and no markings anywhere on it.')
add('BRRKICON', 'GDI Barracks', 'gdi', 'ground', 'ground',
    ('the COMPLETE GDI Barracks building from a high isometric camera angle: several tan and olive flat-roofed blocks with doors, '
     'a yellow flag on a pole at the upper right, AND its whole base, the pale concrete foundation slab under the building. No part of the structure or slab may be cropped or missing'),
    'tan and olive armoured blocks, gold trim, yellow flag, pale grey concrete base',
    [('../../cybergooch_refs/BRRKICON_cybergooch_ref.png', CG_ROLE + '. It shows the whole structure including its concrete base slab: reproduce all of it')],
    'Image 2 has no flag, but the yellow flag on its pole at the upper right of Image 1 must be kept.')
add('IONCICON', 'Ion Cannon (SW)', 'gdi', 'ground', 'orbital',
    ('the GDI Ion Cannon uplink satellite seen diagonally: a long grey boom running from the upper left to the lower right, white round end nodes, '
     'two blue solar panels (one at the top left, one at the lower left), and a bright cyan ion beam leaving the lower right end toward the lower right corner'),
    'grey and white hull, blue solar panels, cyan beam',
    [])
add('MLTIICON', 'Multi-Missile (Nod SW)', 'nod', 'ground', 'orbital',
    ('the Nod Multi-Missile warhead missile seen diagonally: a cluster of three black-and-red rocket motor cylinders with white rounded ends at the lower left, '
     'a dark connecting body, and a fiery orange-white blast with a red outlined warhead frame at the upper right'),
    'black and red missiles, white end caps, orange flame',
    [])
add('PROICON', 'Banshee', 'nod', 'sky', 'sky',
    'the Nod Banshee hovering aircraft seen from above and in front, a swept wing-shaped body with red wings and a dark grey and metallic fuselage',
    'red wings, dark grey and metallic body',
    [('PROICON_ref.png', TS_ROLE + '. Ignore the motion blur and the Nod emblems: the right half of the hull is solid, sharp geometry, and no emblem or logo may be copied')])
add('E1ICON', 'Light Infantry', 'forgotten', 'ground', 'ground',
    'the GDI Light Infantry soldier, close portrait cropped at the knees, helmeted, in gold armour, holding a rifle that points to the left',
    'gold armour with dark grey gear',
    [('refs/E1_soldier_only.png', TS_ROLE + ' (use only the single central soldier; ignore any soldier fragment at its edges and its red-lit wall)')],
    'Exactly one soldier. Copy the rifle position and pose from Image 1, not from Image 2: the rifle points to the left.')
add('CYBIICON', 'Cyborg', 'nod', 'ground', 'ground',
    'the Nod Cyborg, a black armoured cyborg soldier, bare head with a dark visor at the eye, one arm extended to the left, seen from the front; the arm extended to the left ends in a multi-barrel chaingun, not an empty hand',
    'black and dark grey armour, small red and orange details',
    [('../../cybergooch_refs/CYBIICON_cybergooch_ref.png', CG_ROLE)])
add('GOSTICON', 'Ghost Stalker', 'gdi', 'ground', 'orbital',
    'the GDI Ghost Stalker, a portrait of a hooded figure in a red-brown hooded robe, face lit orange, with small green glints at the neck, shown from the chest up',
    'red-brown hood and robe, orange skin tones, small green accents',
    [('refs/GOST_portrait.png',
      'an official Tiberian Sun portrait of the same character, the Ghost Stalker, upscaled (a man with long dark hair, green Tiberium scales on the cheek and neck, a bandolier of '
      'gold and green cartridges across the chest and a tattooed arm). Use it ONLY for the face, the long dark hair that frames the face (it is the dark frame around the face in Image 1), the green '
      'scale marks, the bandolier and the warm orange-brown skin and clothing colours. NEVER copy its blue background, its pose, its framing, its crop or its lighting: Image 1 decides the pose, '
      'the chest-up framing, the size in the frame and the red-brown robe colours')])
add('LPSTICON', 'Mobile Sensor Array (deployed)', 'forgotten', 'ground', 'ground',
    ('the GDI Mobile Sensor Array in its DEPLOYED state: the truck base at the lower left, outrigger legs set on the ground, and a tall sensor mast rising straight up '
     'to the top edge of the frame with a small sensor dish at its tip'),
    'tan and gold frame, grey metal, dark tyres',
    [('refs/LPST_left_only.png', CG_ROLE + ' (one deployed unit only; ignore the buildings behind it)')],
    'Exactly one sensor array vehicle.')
add('HANDICON', 'Hand of Nod', 'nod', 'ground', 'ground',
    ('the Nod Hand of Nod barracks: a black and dark grey structure shaped like a giant hand with finger-like pylons at the lower right, glowing red stripes on its flowing wing-like roof, '
     'a tall thin antenna mast at the upper right'),
    'black, dark grey and glowing red',
    [('../../cybergooch_refs/HANDICON_cybergooch_ref.png', CG_ROLE + ' (ignore the small human figure and the dome)')],
    'Show the ground under the fingers as Image 1 does; include a slab only where Image 1 shows one. No dome unless Image 1 shows it, and no human figure.')
add('TICKICON', 'Tick Tank', 'nod', 'ground', 'ground',
    'the Nod Tick Tank, a low angular red and black tracked tank seen from the front left above, with a flat top hull, a small turret at the front left, and a silver spiked ram at the front left of the hull',
    'red hull plates with dark gunmetal and worn black',
    [('refs/TICK_wiki_render.png', TS_ROLE),
     ('../../../render_own/full_set/_cand/TICKICON_vox.png', 'the in-game Tiberian Sun voxel of the Tick Tank, only for its part layout (hull, turret, barrel, tracks); do not copy its blocky surface')])
add('TWR1ICON', 'Vulcan Cannon Upgrade', 'gdi', 'ground', 'ground',
    ('the GDI Vulcan Cannon tower upgrade icon: a twin-barrel gold-and-grey Vulcan cannon turret floating at the top, a white downward arrow below it, '
     'and a round stone tower pad with a violet top at the bottom'),
    'gold and grey turret, white arrow, grey-brown pad with violet top',
    [('refs/TWR1_vulcan_sprite.png', 'the in-game Tiberian Sun sprite of the Vulcan Cannon turret, enlarged (small and soft, so only its design matters): a gold-framed boxy turret with a bundle of grey rotary barrels. '
      'Use it only for the turret design and colours; never copy its angle, red base or background')])
add('WALLICON', 'Concrete Wall Section', 'gdi', 'ground', 'ground',
    'a GDI concrete wall section: a run of four pale grey concrete blocks with gold-yellow edge caps running diagonally from the upper left to the lower right, running off the frame edges',
    'pale grey concrete, gold-yellow edge caps',
    [('WALLICON_ref.png', 'the in-game Tiberian Sun wall sprite of the same wall (small). Use it for block shape and colours only; never copy its backdrop')])

ORDER = ['ORCAICON', 'WEAPICON', 'SMCHICON', 'MMCHICON', 'BRRKICON', 'IONCICON', 'MLTIICON', 'PROICON', 'E1ICON',
         'CYBIICON', 'GOSTICON', 'LPSTICON', 'HANDICON', 'TICKICON', 'TWR1ICON', 'WALLICON']

SHADOW = {
    'ground': 'with a soft floor shadow directly beneath the subject',
    'sky': 'airborne with no floor shadow',
    'orbital': 'with no floor shadow and no green grid lines remaining',
}


def build_inputs(cam):
    s = SUBJECTS[cam]
    files = [(os.path.join(INP, cam + '_orig8x.png'), None)]
    for rel, role in s['refs']:
        files.append((os.path.normpath(os.path.join(INP, rel)), role))
    files.append((os.path.join(INP, 'bg_%s_%s.png' % (s['theme'], s['kind'])), None))
    return files


def build_prompt(cam, extra=''):
    s = SUBJECTS[cam]
    files = build_inputs(cam)
    n_bg = len(files)
    refs_txt = ''
    for i, (_, role) in enumerate(files[1:-1], start=2):
        refs_txt += 'Image %d is %s. ' % (i, role)
    if not s['refs']:
        refs_txt = ('No other reference exists for this subject: Image 1 is the original Tiberian Sun cameo and is the only authority, '
                    'so keep every shape, part and colour exactly as drawn in it. ')
    p = ('High-definition, faithful re-rendering of the Tiberian Sun game build icon in Image 1 (%s). '
         'Image 1 is the original 64x48 cameo enlarged with hard pixels: treat it as the strict authority for subject identity, pose, viewing angle, '
         'proportions, screen position, size in the frame, lighting direction and colours (%s). '
         'Keep exactly the same subject, design, pose, viewing angle, position and size in the 4:3 frame (matching Image 1\'s bounding box, proportions and edge contacts, '
         'do not zoom out or shrink to add margins), while rendering clean smooth 3D geometry with zero low-resolution pixel blocks. '
         '%s'
         'Render it as a clean, detailed, late-1990s pre-rendered 3D military sci-fi game icon, slightly gritty, crisp edges, readable silhouette, plausible mechanical detail '
         'consistent with the reference. Show the whole subject: every part visible in Image 1 must be present and no part may be added, removed or merged. '
         '%s'
         'Replace the entire background with Image %d (the supplied dark low-contrast faction studio backdrop) %s. '
         'No text, no numbers, no markings, no border, no logo, no extra objects, no redesign, not mirrored, not zoomed out, not cartoon, not photographic.'
         % (s['desc'], s['colour'], refs_txt, (s.get('add', '') + ' ') if s.get('add') else '', n_bg, SHADOW[s['shadow']]))
    if extra:
        p += ' ' + extra.strip()
    return p


# ---------------------------------------------------------------------------------------------- API plumbing
class Api:
    def __init__(self, keyfile):
        with open(keyfile, 'r', encoding='utf-8') as f:
            self._key = f.read().strip()
        if not self._key:
            raise SystemExit('key file is empty')

    def scrub(self, text):
        return text.replace(self._key, '***') if isinstance(text, str) else text

    def request(self, url, body=None, tag='', max_tries=7, max_wait=1200):
        """POST (body given) or GET. Returns (status, json, headers). Retries 429/5xx with backoff. Logs every HTTP request."""
        data = json.dumps(body).encode('utf-8') if body is not None else None
        delay = 8.0
        last = None
        for attempt in range(1, max_tries + 1):
            req = urllib.request.Request(url, data=data, method='POST' if data else 'GET')
            req.add_header('x-goog-api-key', self._key)
            if data:
                req.add_header('Content-Type', 'application/json')
            status, payload, hdrs, err = None, None, {}, None
            try:
                with urllib.request.urlopen(req, timeout=300) as r:
                    status = r.status
                    hdrs = dict(r.headers)
                    payload = json.loads(r.read().decode('utf-8'))
            except urllib.error.HTTPError as e:
                status = e.code
                hdrs = dict(e.headers or {})
                raw = e.read().decode('utf-8', 'replace')
                try:
                    payload = json.loads(raw)
                except Exception:
                    payload = {'raw': self.scrub(raw)[:2000]}
            except Exception as e:  # network error, timeout
                status = 0
                err = self.scrub('%s: %s' % (type(e).__name__, e))
            self._log(tag, status, payload, err, attempt)
            last = (status, payload, hdrs, err)
            if status == 200:
                return last
            retryable = status in (0, 429) or 500 <= status < 600
            if not retryable or attempt == max_tries:
                return last
            wait = delay
            ra = hdrs.get('Retry-After') or hdrs.get('retry-after')
            if ra and ra.isdigit():
                wait = max(wait, float(ra))
            # Google error bodies can say "retryDelay": "34s"
            try:
                for d in (payload or {}).get('error', {}).get('details', []):
                    rd = d.get('retryDelay')
                    if rd and rd.endswith('s'):
                        wait = max(wait, float(rd[:-1]) + 1)
            except Exception:
                pass
            if wait > max_wait:
                print('HTTP %s: server asks for a %.0f s wait, longer than the %d s limit; giving up on this call.' % (status, wait, max_wait))
                return last
            print('HTTP %s (try %d/%d); waiting %.0f s' % (status, attempt, max_tries, wait))
            time.sleep(wait)
            delay = min(delay * 2, 240)
        return last

    def _log(self, tag, status, payload, err, attempt):
        rec = dict(t=time.strftime('%Y-%m-%dT%H:%M:%S'), tag=tag, try_no=attempt, http=status)
        if isinstance(payload, dict):
            um = payload.get('usageMetadata')
            if um:
                rec['usage'] = um
            e = payload.get('error')
            if e:
                rec['error'] = self.scrub(json.dumps({k: e.get(k) for k in ('code', 'status', 'message')})[:600])
        if err:
            rec['net_error'] = err
        os.makedirs(OUT, exist_ok=True)
        with open(CALLS, 'a', encoding='utf-8') as f:
            f.write(json.dumps(rec) + '\n')


def mime_for(path):
    return 'image/png' if path.lower().endswith('.png') else 'image/jpeg'


def make_body(prompt, files):
    parts = []
    for i, (path, _) in enumerate(files, start=1):
        parts.append({'text': 'Image %d:' % i})
        with open(path, 'rb') as f:
            parts.append({'inlineData': {'mimeType': mime_for(path), 'data': base64.b64encode(f.read()).decode('ascii')}})
    parts.append({'text': prompt})
    return {
        'contents': [{'role': 'user', 'parts': parts}],
        'generationConfig': {
            'responseModalities': ['IMAGE', 'TEXT'],
            'imageConfig': {'aspectRatio': ASPECT, 'imageSize': SIZE},
        },
    }


def extract(payload):
    """-> (images [(mime, bytes)], texts [str], finish_reasons [str], block info)"""
    imgs, texts, fins = [], [], []
    for c in (payload.get('candidates') or []):
        if c.get('finishReason'):
            fins.append(c['finishReason'])
        for p in ((c.get('content') or {}).get('parts') or []):
            idata = p.get('inlineData') or p.get('inline_data')
            if idata and idata.get('data'):
                imgs.append((idata.get('mimeType') or idata.get('mime_type') or 'image/png', base64.b64decode(idata['data'])))
            elif p.get('text'):
                texts.append(p['text'])
    return imgs, texts, fins, payload.get('promptFeedback')


def save_png(raw, path):
    from PIL import Image
    im = Image.open(io.BytesIO(raw))
    im.load()
    im.convert('RGB').save(path)
    return im.size


def next_attempt(cam):
    d = os.path.join(OUT, cam)
    os.makedirs(d, exist_ok=True)
    n = 1
    while os.path.exists(os.path.join(d, 'attempt%d.json' % n)):
        n += 1
    return n


def run_gen(api, cam, extra, note, dry=False):
    prompt = build_prompt(cam, extra)
    files = build_inputs(cam)
    for p, _ in files:
        if not os.path.exists(p):
            raise SystemExit('missing input: ' + p)
    if dry:
        print(prompt)
        for p, _ in files:
            print(' input:', os.path.basename(p))
        return None
    n = next_attempt(cam)
    d = os.path.join(OUT, cam)
    body = make_body(prompt, files)
    t0 = time.time()
    status, payload, hdrs, err = api.request(URL_GEN, body, tag='%s attempt%d' % (cam, n))
    side = dict(cam=cam, attempt=n, model=MODEL, prompt=prompt, extra=extra, note=note,
                input_files=[os.path.basename(p) for p, _ in files],
                image_config=body['generationConfig'], http_status=status, seconds=round(time.time() - t0, 1))
    if status != 200 or not isinstance(payload, dict):
        side['error'] = api.scrub(json.dumps(payload)[:1500]) if payload else err
        side['images'] = []
        _write_json(os.path.join(d, 'attempt%d.json' % n), side)
        print('FAILED %s attempt%d: HTTP %s %s' % (cam, n, status, (side['error'] or '')[:300]))
        return None
    imgs, texts, fins, fb = extract(payload)
    side['finish_reason'] = fins
    side['prompt_feedback'] = fb
    side['model_text'] = [api.scrub(t) for t in texts]
    side['usage'] = payload.get('usageMetadata')
    side['model_version'] = payload.get('modelVersion')
    saved = []
    for k, (mime, raw) in enumerate(imgs):
        name = 'attempt%d.png' % n if k == 0 else 'attempt%d_%d.png' % (n, k + 1)
        size = save_png(raw, os.path.join(d, name))
        saved.append(dict(file=name, mime=mime, size=list(size)))
    side['images'] = saved
    _write_json(os.path.join(d, 'attempt%d.json' % n), side)
    if not saved:
        print('NO IMAGE %s attempt%d: finish=%s feedback=%s text=%s' % (cam, n, fins, fb, ' '.join(texts)[:300]))
        return None
    print('OK %s attempt%d: %s finish=%s usage=%s' % (cam, n, saved, fins, json.dumps(side['usage'])))
    return n


def _write_json(path, obj):
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(obj, f, indent=2, ensure_ascii=False)


# ---------------------------------------------------------------------------------------------- reference prep
def prep_refs():
    from PIL import Image
    os.makedirs(REFS, exist_ok=True)
    # Orca Fighter: official render crop (top-left aircraft in Orcatp.png), upscaled
    im = Image.open(os.path.join(WIKI, 'Orcatp.png')).convert('RGB').crop((40, 225, 320, 355))
    im.resize((im.width * 4, im.height * 4), Image.LANCZOS).save(os.path.join(REFS, 'ORCA_fighter_official.png'))
    # Orca Fighter in-game voxel render, same pose as the cameo
    im = Image.open(os.path.join(CAND, 'ORCAICON_vox.png')).convert('RGB')
    im.resize((512, 384), Image.LANCZOS).save(os.path.join(REFS, 'ORCA_voxel_ingame.png'))
    # Titan lead walker
    im = Image.open(os.path.join(CG, 'MMCHICON_cybergooch_ref.png')).convert('RGB')
    im.crop((90, 0, 1040, 1560)).save(os.path.join(REFS, 'MMCH_titan_lead.png'))
    # Tick Tank official render
    im = Image.open(os.path.join(WIKI, 'Tick Tank 3.jpg')).convert('RGB')
    im.save(os.path.join(REFS, 'TICK_wiki_render.png'))
    # Ghost Stalker official portrait (wiki_refs3), upscaled 4x
    im = Image.open(os.path.join(ARCHIVE, 'wiki_refs3', 'Ghostalker.jpg')).convert('RGB')
    im.resize((im.width * 4, im.height * 4), Image.LANCZOS).save(os.path.join(REFS, 'GOST_portrait.png'))
    print('refs written to', REFS)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('keyfile')
    ap.add_argument('cmd', choices=['prep', 'models', 'probe', 'gen', 'show'])
    ap.add_argument('cam', nargs='?')
    ap.add_argument('--extra', default='')
    ap.add_argument('--note', default='')
    a = ap.parse_args()
    if a.cmd == 'prep':
        prep_refs()
        return
    if a.cmd == 'show':
        run_gen(None, a.cam, a.extra, a.note, dry=True)
        return
    api = Api(a.keyfile)
    if a.cmd == 'models':
        st, pl, _, err = api.request(URL_META, None, tag='models-get')
        print('HTTP', st)
        if isinstance(pl, dict):
            print(api.scrub(json.dumps(pl, indent=1))[:3000])
        else:
            print(err)
    elif a.cmd == 'probe':
        body = {'contents': [{'role': 'user', 'parts': [{'text': 'A small flat grey square with a thin white border on a black background.'}]}],
                'generationConfig': {'responseModalities': ['IMAGE', 'TEXT'], 'imageConfig': {'aspectRatio': ASPECT, 'imageSize': SIZE}}}
        st, pl, _, err = api.request(URL_GEN, body, tag='probe')
        print('HTTP', st)
        if isinstance(pl, dict):
            imgs, texts, fins, fb = extract(pl)
            os.makedirs(os.path.join(OUT, '_probe'), exist_ok=True)
            for k, (m, raw) in enumerate(imgs):
                print('image', k, m, save_png(raw, os.path.join(OUT, '_probe', 'probe%d.png' % k)))
            print('finish', fins, 'feedback', fb, 'text', [t[:200] for t in texts])
            print('usage', json.dumps(pl.get('usageMetadata')), 'modelVersion', pl.get('modelVersion'))
            if st != 200:
                print(api.scrub(json.dumps(pl)[:1500]))
        else:
            print(err)
    else:
        if a.cam not in SUBJECTS:
            raise SystemExit('unknown subject; choose from ' + ', '.join(ORDER))
        run_gen(api, a.cam, a.extra, a.note)


if __name__ == '__main__':
    main()
