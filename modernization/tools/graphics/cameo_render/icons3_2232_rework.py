"""icons3_2232_rework -- the browser part of step 2 of lane icons3-2232 (wave 2200): NTPYRAICON, UFOICON, CKODIAKICON.

The owner's words (2026-12-11): "Nod pyramid needs Nod logo. Scrin ship and Kodiak crash need greater context (scene
reference)." CAHOSPICON is a local recolour made by another agent and is not handled here.

    py -I icons3_2232_rework.py refs     scene references into docs/_triage/shots-fixes-2200/icons3-2232/refs/
    py -I icons3_2232_rework.py inputs   generator inputs into graphics/_cameo_study/hd/full/_inputs/icons3-2232/
    py -I icons3_2232_rework.py jobs     _jobs/run2232_rework.json (+ raw/<STEM>/attempt<N>_prompt.txt beside each attempt)
    py -I icons3_2232_rework.py jobs_owner  _jobs/run2232_rework_owner.json: UFOICON and CKODIAKICON attempt 3 with the
                                         owner's in-game pictures as Image 1 (the old attempt3 prompts are kept as
                                         raw/<STEM>/superseded_attempt3_prompt_without_owner_picture.txt)

References are single frames of the game's own cutscenes (lossless FFV1 extracts made by tools/extract_vqa_lossless.py,
read with ffmpeg; nothing generative) and one existing in-game capture (bench/results/lightsview_all). Every frame
was looked at by eye; the ones that did not clearly show the object were rejected (see progress-icons3-2232.md).
"""
import json
import hashlib
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2210_prep as P  # noqa: E402
import icons2210_regen2 as R2  # noqa: E402

DEV = 'F:/SUN-DEV'
FFMPEG = 'C:/Program Files/ShareX/ffmpeg.exe'
LOSSLESS = DEV + '/work/cutscenes/lossless'
REFS = DEV + '/modernization/docs/_triage/shots-fixes-2200/icons3-2232/refs'
IN = P.STUDY + '/_inputs/icons3-2232'
JOBS = P.STUDY + '/_jobs/run2232_rework.json'
STEP3 = P.STUDY + '/_jobs/run2210_step3.json'
LIGHTS = DEV + '/modernization/bench/results/lightsview_all/sheets/C_KODIAK.png'
NOD_EMBLEM = 'C:/Westwood/SUN/Shell/NOD.PNG'          # read only

# name -> (movie folder/movie, second, crop box on the 640x400 frame or None, what it shows)
STILLS = {
    # was 'kodiak_cutscene_INTRO_128s_landed_intact': the frame shows two soldiers on red rocks, not the Kodiak (checker,
    # icons3-2232-check.md); renamed by icons3_2232_finish.py rename_ref and used nowhere
    'intro_128s_soldiers_not_kodiak': ('MOVIES01/INTRO', 128, None,
        'TS intro at 128 s: two soldiers walking on red rocks (NOT the Kodiak; not a reference)'),
    'kodiak_cutscene_INTRO_131s_liftoff_intact': ('MOVIES01/INTRO', 131, None,
        'TS intro: the intact Kodiak lifting off, three-quarter view: sand-gold armour panels, engine pods, jets'),
    'kodiak_cutscene_FSGDIINT_146s_flying_in_storm': ('MOVIES03/FSGDIINT', 146, (90, 15, 550, 385),
        'Firestorm GDI intro (EVA screen): the Kodiak flying low over barren hills in the ion storm, side view'),
    'kodiak_cutscene_FSGDIINT_158s_crash_on_hillside': ('MOVIES03/FSGDIINT', 158, (90, 15, 550, 385),
        'Firestorm GDI intro (EVA screen): the Kodiak hits the hillside and breaks up, a hull section tumbling in fire'),
    'scrin_cutscene_GDI_M05_02s_inside_crashed_ship_hall': ('MOVIES01/GDI_M05', 2, None,
        'GDI mission 5 briefing: inside the crashed Scrin ship: curved dark glossy ribs and plates, blue-violet light'),
    'scrin_cutscene_GDI_M05_24s_inside_crashed_ship_ribs': ('MOVIES01/GDI_M05', 24, None,
        'GDI mission 5 briefing: inside the crashed Scrin ship: a large curved ribbed glossy hull member, close'),
}
KODIAK_MAP = 'kodiak_map_lightsview_terrace_night_capture'   # crop of the existing in-game capture
NOD_REF = 'nod_emblem_game_Shell_NOD'


def frame(movie, sec, dst, box):
    subprocess.run([FFMPEG, '-v', 'error', '-y', '-ss', str(sec), '-i', '%s/%s.mkv' % (LOSSLESS, movie),
                    '-frames:v', '1', dst], check=True)
    im = Image.open(dst).convert('RGB')
    if box:
        im = im.crop(box)
    im.save(dst)
    return im


def refs():
    os.makedirs(REFS, exist_ok=True)
    for name, (movie, sec, box, _) in STILLS.items():
        im = frame(movie, sec, '%s/%s.png' % (REFS, name), box)
        print(name, im.size)
    sheet = Image.open(LIGHTS).convert('RGB')
    m = sheet.crop((322, 62, 638, 324))                 # panel "lit 1, frame 232", without the unit at its top
    m.save('%s/%s.png' % (REFS, KODIAK_MAP))
    print(KODIAK_MAP, m.size)
    e = Image.open(NOD_EMBLEM).convert('RGBA')
    e.save('%s/%s.png' % (REFS, NOD_REF))


def fit_h(im, h):
    return im.resize((round(im.width * h / im.height), h), Image.LANCZOS)


def row(ims, h, gap=12):
    ims = [fit_h(i, h) for i in ims]
    out = Image.new('RGB', (sum(i.width for i in ims) + gap * (len(ims) - 1), h), (0, 0, 0))
    x = 0
    for i in ims:
        out.paste(i, (x, 0))
        x += i.width + gap
    return out


def ufo_tone():
    """grades special-3: one black-bronze material, light and shade only; ports and amber light exactly as before."""
    orig = P.sprite_rgba(P.IN19 + '/UFOICON_sprite.png')
    smooth = P.sprite_rgba(P.IN + '/UFOICON_sprite_smooth.png')
    rgb = orig[..., :3].astype(np.int32)
    valid = orig[..., 3] > 0
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    L0 = rgb.mean(2)
    port = valid & (b > r + 25) & (b > g + 15) & (L0 > 60)
    amber = valid & (r > 150) & (r > b + 40) & (L0 > 120)
    amber = R2.big_parts(amber, 40)
    port = R2.big_parts(port, 6)
    keep = port | amber
    km = Image.fromarray((keep * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3))
    keep = (np.asarray(km) > 127) & valid & ((L0 > 90) | port)      # the same masks as icons2210_regen2.ufo_inputs
    L = smooth[..., :3].astype(np.float32).mean(2)
    SIGMA = 3.0
    hull = valid & ~keep
    w = hull.astype(np.float32)
    k = np.exp(-0.5 * (np.arange(-9, 10) / SIGMA) ** 2)
    k /= k.sum()

    def blur(a):                                                    # separable Gaussian inside the mask
        a = np.apply_along_axis(lambda v: np.convolve(v, k, 'same'), 0, a)
        return np.apply_along_axis(lambda v: np.convolve(v, k, 'same'), 1, a)
    Ls = blur(L * w) / np.maximum(blur(w), 1e-3)                    # Gaussian inside the hull mask only
    # a straight map of the smoothed sprite's brightness, and a rank map of it, both left tan-and-black blotches
    # (the speckle's mid-scale pattern), the fault of attempt 2. Large-scale form shading only: sigma SIGMA game px.
    lo, hi = np.percentile(Ls[hull], 3), np.percentile(Ls[hull], 97)
    t = np.clip((Ls - lo) / max(hi - lo, 1.0), 0, 1)
    Lmap = 12 + 83 * t                                              # narrow dark range L 12-95
    base = np.array([70, 55, 38], np.float32)                       # its brightest
    col = base[None, None, :] * (Lmap / 95.0)[..., None]
    out = orig.copy()
    out[hull, :3] = np.clip(col[hull], 0, 255).astype(np.uint8)
    h, w_ = out.shape[:2]
    big = Image.fromarray(out, 'RGBA').resize((w_ * 4, h * 4), Image.NEAREST)
    bg = Image.new('RGBA', big.size, P.GREY + (255,))
    Image.alpha_composite(bg, big).convert('RGB').save(IN + '/UFOICON_sprite_tone.png')
    P.layout(out, R2.FORGOTTEN).save(IN + '/UFOICON_layout_tone.png')
    print('UFO tone: %d hull pixels toned, %d light pixels kept' % (hull.sum(), keep.sum()))


def inputs():
    os.makedirs(IN, exist_ok=True)
    ufo_tone()
    # Nod emblem flattened on a neutral mid grey (the upload is a plain RGB picture)
    e = Image.open(NOD_EMBLEM).convert('RGBA')
    pad = 40
    bg = Image.new('RGBA', (e.width + 2 * pad, e.height + 2 * pad), (150, 150, 150, 255))
    bg.alpha_composite(e, (pad, pad))
    bg.convert('RGB').save(IN + '/NTPYRAICON_nod_emblem.png')
    # scene sheets (Image 4)
    S = lambda n: Image.open('%s/%s.png' % (REFS, n)).convert('RGB')
    top = row([S('kodiak_cutscene_INTRO_131s_liftoff_intact'), S('kodiak_cutscene_FSGDIINT_158s_crash_on_hillside')], 300)
    bot = fit_h(S(KODIAK_MAP), 300)
    sheet = Image.new('RGB', (top.width, 300 + 12 + 300), (0, 0, 0))
    sheet.paste(top, (0, 0))
    sheet.paste(bot, ((top.width - bot.width) // 2, 312))
    sheet.save(IN + '/CKODIAKICON_scene.png')
    row([S('scrin_cutscene_GDI_M05_02s_inside_crashed_ship_hall'),
         S('scrin_cutscene_GDI_M05_24s_inside_crashed_ship_ribs')], 300).save(IN + '/UFOICON_scene.png')
    for n in ('UFOICON_sprite_tone', 'UFOICON_layout_tone', 'NTPYRAICON_nod_emblem', 'CKODIAKICON_scene', 'UFOICON_scene'):
        print(n, Image.open('%s/%s.png' % (IN, n)).size)


# ------------------------------------------------------------------------------------------------------------------ jobs
def style_paragraph():
    txt = open(P.STUDY + '/_jobs/STYLE_GUIDE.md', encoding='utf-8').read()
    m = re.search(r'## 2\. Standard Style Paragraph.*?\n> (.+?)\n', txt, re.S)
    return m.group(1).strip()


FORGOTTEN_PLATE = ('Image 3 is the dark neutral studio backdrop used for neutral, civilian and shared subjects (a dark wall '
                   'with a soft green glow and a dark floor): use exactly this backdrop, filling the whole picture behind '
                   'the subject, with a soft grounded floor shadow under the subject.')
LAYOUT = ('Image 1 is a LAYOUT GUIDE, not a design: the game\'s own art of this subject, enlarged and blurred on purpose and '
          'placed on the backdrop where the subject of this icon goes. It is the authority for the camera, the position and '
          'size of the subject in the frame. Its blur and blocky shapes are NOT the design: render a clean, sharp, '
          'detailed subject.')
CAMERA = ('Camera: the camera of the game: high above and in front, the object seen as the game draws it on its isometric '
          'map, whole; camera angle and zoom come from Image 1. Framing: the whole object with its crash site fills nearly '
          'the whole width of the frame and sits on the floor in the lower part of the picture; do not zoom out, do not '
          'shrink the subject or add empty margins.')


def prompt_ntpyra():
    return (
        'Edit Image 1 and change only one thing in it. Image 1 is a finished high-definition Tiberian Sun selection icon '
        '(a sidebar cameo) of the NOD Pyramid, 4:3 landscape: a large stepped pyramid of dark bronze-black stone with a '
        'blue-violet glass capstone, standing on the dark Nod faction studio backdrop (a dark charcoal wall with a deep '
        'red glow and a dark floor). Keep everything in Image 1 exactly as it is: the camera, the framing, the size and '
        'place of the pyramid, every tier, panel seam and bevelled edge, the stone texture, the ochre grime, the '
        'capstone, the brown-earth skirt at the base, the light from the upper left, the floor shadow and the backdrop. '
        'The one change: the two red marks on the upper tier must be the Nod emblem. Today they are plain red '
        'triangular plates with a small inner outline, one on the upper tier\'s left front face and one on its right '
        'front face. Replace each plate with the Brotherhood of Nod emblem of Image 2, the game\'s own emblem: a red '
        'segmented scorpion tail curled into a ring with its sting, inside a red hexagonal outline frame. Copy the '
        'emblem\'s shapes from Image 2 as they are; do not invent another logo, do not simplify it to a triangle, and '
        'draw both emblems the same way round as Image 2, never mirrored. Image 3 is the game\'s own sprite of the '
        'pyramid at four times its size with hard pixels: it shows where the two marks sit and how large they are (the '
        'two red marks on the upper tier, one on each front face, each about half as tall as the upper tier at that '
        'place); use it only for the place and size of the marks. Each emblem is centred where its triangle is centred '
        'in Image 1 and is about the same size as that triangle. Each emblem lies on its own face of the pyramid and is '
        'drawn in that face\'s perspective, foreshortened and sloping with the face exactly as the triangle is now, as '
        'part of the surface: a deep weathered crimson enamel inlay set flush into the stone, with fine edge wear, a '
        'little of the stone\'s grime over it and the face\'s own light (the emblem on the lit left face a little '
        'brighter, the one on the right face in its shade), not a flat sticker, no glow and no halo around it. The '
        'stone of the face around each emblem stays as it is in Image 1. Image 4 is the Nod faction backdrop of this '
        'icon; the backdrop of Image 1 already is this backdrop: leave it unchanged. Nothing else in the picture: no '
        'people, no vehicles, no text, no numbers, no signs; the two Nod emblems are the only marking. '
        + style_paragraph())


def prompt_ufo():
    return (
        'Create ONE image, 4:3 landscape: a new high-definition Tiberian Sun selection icon (a sidebar cameo) of the '
        'Scrin Ship, a structure placed by missions, never built. What it is: the wreck of an alien spacecraft of the '
        'Scrin that crashed on Earth and lies half buried where it struck the ground: the crash site that GDI and Nod '
        'fight over in the campaign. How large: huge; on the map it covers six by four cells, a larger footprint than a '
        'War Factory, and its raised prow stands about as high as a four-storey building. What it is made of: one '
        'continuous alien hull of smooth, curved, organic-looking plates and ribs of glossy near-black metal with a faint '
        'warm bronze sheen, like the shell of a dark beetle; light comes from recessed blue-violet ports, and there is one '
        'warm amber light. '
        + LAYOUT + ' Image 2 is the game\'s own sprite of the ship at four times its size with hard pixels, re-coloured to '
        'one dark material so that only its light and shade remain: use it for the design, the shapes and the part count; '
        'take only the blue-violet and amber lights from its colours. The hull\'s colour comes from this text, not from '
        'Image 1 or Image 2: the lighter and darker areas of the hull in Images 1 and 2 are only light and shade, never a '
        'paint pattern. ' + FORGOTTEN_PLATE + ' Image 4 is a scene reference: two stills from the game\'s own cutscene '
        'inside this crashed ship (the briefing of GDI mission 5): they show what the ship is made of: smooth curved '
        'glossy dark plates and ribs, grown together like an organism, with blue-violet light glowing out of recesses. '
        'Use Image 4 only for the material, its gloss and the kind of light; the icon shows the ship from outside, with '
        'the camera of Image 1, and copies nothing else of the interior. ' + CAMERA + ' Subject: the crashed Scrin Ship '
        'with exactly the parts of Image 2: the long swept prow plate raised at the top, curving from the far left over '
        'to the right and down, carrying a cluster of round blue-violet ports, a second smaller cluster at its right and '
        'an oval blue-violet lens under its right tip; the dark neck under it; the louvred rib block at the left middle '
        'with a warm amber light at its lower left; a tall oval blue-violet port on the central body and a curved '
        'blue-violet port on the swept body at the right; the rounded front hull section with curved blue grooves at the '
        'front right; two flat stepped plates splayed on the ground at the left. The whole hull is ONE uniform material '
        'and colour everywhere: glossy near-black bronze alien plating with a fine metallic micro-texture. Its form shows '
        'only through smooth specular highlights and warm bronze reflections rolling along the curved plates, edges and '
        'ribs, lit from the upper left, and through soft shadow in the seams. The dark central body and neck carry the '
        'same glossy highlights, not flat black. It has NO camouflage, NO patches, NO blotches, NO stains, NO rust, NO '
        'tan, brown or olive areas, NO speckle, NO square pixels, NO mosaic and NO glitter anywhere. The ports are '
        'recessed lenses of light with depth, a bright core fading to deep blue-violet and a soft glow on the plates '
        'around them. The crash site: the ship lies in its own impact on the studio floor: its lower edges and the two '
        'splayed plates are sunk into a shallow crater of broken, cracked dark earth and rock, with a ragged rim of '
        'upturned ground around them and a few small chunks of rock and torn hull plate lying near it, all inside the '
        'frame and no wider than the ship; no straight cut edge of the hull lies on top of the floor. Two earlier '
        'pictures of this icon failed and must not be repeated: the first copied the sprite\'s speckle as a square-pixel '
        'mosaic; the second painted tan-and-black camouflage blotches on the hull and laid the hull\'s straight cut edges '
        'on top of an unbroken floor. Nothing else in the picture: no people, no vehicles, no text, no numbers, no signs, '
        'no logos. ' + style_paragraph())


def prompt_kodiak():
    return (
        'Create ONE image, 4:3 landscape: a new high-definition Tiberian Sun selection icon (a sidebar cameo) of the '
        'Kodiak Crash, a structure placed by missions, never built. What it is: the wreck of the Kodiak, GDI\'s heavy '
        'armoured command aircraft (a flying command ship as large as a big transport plane, a boxy armoured hull held up '
        'by hover-jet engine pods instead of wings), shot down in an ion storm and crashed into the ground; the icon shows '
        'one large broken section of its hull lying where it came down. How large: on the map the wreck covers three by '
        'three cells, the size of a large building. What it is made of: thick armour plates painted a weathered sand-gold '
        'ochre, steel framing, slatted grilles, and dark machinery, ribs and cables where it is torn open. '
        + LAYOUT + ' Image 2 is the game\'s own sprite of the wreck at four times its size with hard pixels: use it for '
        'the design, the shapes, the part count and the paint; copy none of its grey background. The straight vertical '
        'line where Image 2 ends at the left, and its straight cut lines at the lower left, are only the edge of the '
        'game\'s picture, not the wreck\'s shape. ' + FORGOTTEN_PLATE + ' Image 4 is a scene reference. Top left: the '
        'intact Kodiak in the game\'s intro movie: its sand-gold armour panels, boxy hull and engine pods. Top right: its '
        'crash in the game\'s Firestorm intro movie: it strikes a barren hillside and breaks apart. Bottom: the wreck as '
        'the game draws it on a map at night, with the ground around it (its straight edges are again only the edge of '
        'the game\'s picture, and its blue night tint is not the paint). Use Image 4 to understand what the object is, '
        'its paint and panels, and that it is a crashed aircraft lying in the ground; the shapes and part count come from '
        'Image 2, the camera and framing from Image 1. ' + CAMERA + ' Subject: the Kodiak Crash: one large wrecked '
        'section of the GDI Kodiak\'s weathered sand-gold hull lying broken on the ground, as in Image 2: a flat armoured '
        'deck with a long dark slatted grille in its middle and two raised hatch blocks at its back corners; its front '
        'edge bent down over a dark open underside full of torn ribs and cables; a tilted ribbed side wall at the lower '
        'left sinking into the ground; torn plates and cables spilling out at the right end; two short rows of three '
        'small white running lights on the deck and one small blinking green-white lamp on the deck\'s back edge. The '
        'wreck is one solid, connected object; never cut the hull with a straight line; its left end breaks off in a '
        'ragged, crumpled edge of bent plates. The crash site: the hull has ploughed into the ground on the studio floor '
        'and lies sunk in a gouged furrow of torn dark earth and rock, pushed up in a ragged rim along its left and front '
        'edges, with scorch marks on the ground around it, a few bent hull plates and small pieces of debris lying on the '
        'ground beside it and at most a thin wisp of smoke; all of it inside the frame. Nothing floats: no separate piece '
        'above or behind the wreck, and no loose single coloured specks, dots or squares in the air or on the hull. Two '
        'earlier pictures of this icon must not be repeated: the first cut the hull with a straight vertical line copied '
        'from the edge of the game\'s picture, hung a broken piece in the air and scattered loose coloured pixel squares; '
        'the second showed the wreck lying on a clean, unbroken floor like a model in a showroom, with nothing that says '
        'it is a crashed aircraft. Nothing else in the picture: no people, no vehicles, no text, no numbers, no signs, '
        'no logos. ' + style_paragraph())


# ---------------------------------------------------------------- prompts written from the owner's two pictures (20:48/20:52)
JOBS_OWNER = P.STUDY + '/_jobs/run2232_rework_owner.json'
OWNER_KODIAK = REFS + '/OWNER_kodiak_crash_scene.png'
OWNER_UFO = REFS + '/OWNER_scrin_ship_crash_scene.png'
PLATE_END = ('Image 2 is the dark neutral studio backdrop used for neutral, civilian and shared subjects (a dark wall with '
             'a soft green glow and a dark floor): use exactly this backdrop, filling the whole picture behind the '
             'subject, with a soft grounded floor shadow under the subject. ')
FRAMING = ('Framing, as every icon of this batch: the subject is placed on the studio backdrop of Image 2, fills nearly '
           'the whole width of the frame and sits on the floor in the lower part of the picture; nothing is cut off by '
           'the edges of the frame, and there are no empty margins; the backdrop\'s wall stays visible above and behind '
           'the subject. ')


def prompt_ufo_owner():
    return (
        'Create ONE image, 4:3 landscape: a new high-definition Tiberian Sun selection icon (a sidebar cameo) of the '
        'Scrin Ship, a structure placed by missions, never built. What it is: the crash site of a large alien spacecraft '
        'of the Scrin that came down on Earth at a shallow angle, ploughed a long trench into the ground and lies at the '
        'end of it inside its own impact crater. How large: huge; the ship\'s body covers six by four cells of the game\'s '
        'map, more than a War Factory, and with its trench and the long spine at its front end the site is about twice '
        'as long as the body. What it is made of: one continuous alien hull of overlapping curved plates and ribs, grown '
        'together like the shell and ribs of a dark beetle, of very dark, almost black, glossy metal with a cold '
        'blue-violet sheen in its highlights; light glows out of large blue-violet patches set into the plates, and there '
        'is one small bright warm-white light at mid-hull. '
        'Image 1 is the FIRST and binding reference: the game\'s own picture of this crash site as it lies on its '
        'mission map, seen with the game\'s camera. It shows: the ship lying in a long impact trench that runs from the '
        'upper left to the lower right; the hull very dark, almost black, and glossy, built of overlapping curved plates '
        'and ribs; a raised swept prow plate at the top of the body carrying large blue-violet glowing patches; more '
        'large blue-violet glowing patches along the side of the body and a round blue-violet glowing lens low at its '
        'front; a ribbed, louvred section on the left of the body with the small bright light beside it; the lower right '
        'end of the ship running out into a long, thin, pointed, segmented spine that lies in the ground; the concentric '
        'curved ridges of the impact crater around the front of the body and around the spine; dark churned earth all '
        'around, darkest inside the trench. Copy the ship, its trench and its crater from Image 1: their shapes, parts, '
        'colours and how they lie, and the camera. Everything else in Image 1 belongs to the mission, not to the ship, '
        'and must NOT appear: no red-topped towers, no light posts or lamps, no tanks or other vehicles, no crates, '
        'girders, pipes or containers, no blue Tiberium crystals, no rock cliffs. '
        'Image 3 is the game\'s own sprite of the ship\'s body alone (without its trench and spine) at four times its '
        'size with hard pixels, re-coloured to one dark material: use it only to see the parts of the body more '
        'clearly; its brownish tint, its blocky pixels and its grey background are not the design, and the colour of '
        'the hull comes from Image 1 and this text. Image 4 is two stills from the game\'s cutscene inside this crashed '
        'ship (the briefing of GDI mission 5): they show the material close up: smooth curved glossy dark plates and '
        'ribs with blue-violet light glowing out of recesses. Use Image 4 only for the material, its gloss and the kind '
        'of light; the icon shows the ship from outside. '
        'Camera: the camera of Image 1, the game\'s camera, high above and in front, the site seen as the game draws it '
        'on its isometric map. ' + FRAMING + 'The subject here is the whole crash site: the ship with its trench and '
        'its crater. The trench is cut into the studio floor from the left back of the picture toward the ship, the '
        'ship lies at its end, its spine runs out toward the lower right into the concentric ridges of the crater, and '
        'the dark churned earth of trench and crater ends in a ragged edge on the studio floor inside the frame. '
        'The hull is the one near-black glossy plated material everywhere; its form shows through smooth specular '
        'highlights with a cold blue-violet sheen rolling along the curved plates and ribs, lit from the upper left, '
        'and through soft shadow in the seams. The glowing patches are recessed lenses of light with depth, a bright '
        'core fading to deep blue-violet, with a soft glow on the plates around them. '
        'Two earlier pictures of this icon failed and must not be repeated: the first copied the sprite\'s speckle as '
        'a square-pixel mosaic; the second painted tan-and-black camouflage blotches on the hull and set the ship on '
        'an unbroken floor with no trench, no crater and no spine, so that it did not read as a crashed ship. The hull '
        'has NO camouflage, NO tan, brown or olive patches, NO blotches, NO rust, NO speckle, NO square pixels and NO '
        'mosaic. Nothing else in the picture: no people, no vehicles, no structures, no text, no numbers, no signs, no '
        'logos. ' + PLATE_END + style_paragraph())


def prompt_kodiak_owner():
    return (
        'Create ONE image, 4:3 landscape: a new high-definition Tiberian Sun selection icon (a sidebar cameo) of the '
        'Kodiak Crash, a structure placed by missions, never built. What it is: the crash site of the Kodiak, GDI\'s '
        'heavy armoured command aircraft (a flying command ship as large as a big transport plane: a long boxy armoured '
        'hull with a raised bridge, carried by large hover-jet engine pods instead of wings), shot down in an ion storm; '
        'it struck the ground at the foot of a rock cliff and broke into several pieces. How large: the main hull '
        'section covers three by three cells of the game\'s map, the size of a large building; each broken-off piece '
        'is about as large as a tank. What it is made of: thick armour plates painted a weathered sand-gold ochre, '
        'steel framing, slatted grilles, and dark machinery, ribs and cables where it is torn open. '
        'Image 1 is the FIRST and binding reference: the game\'s own picture of this crash site as it lies on its map, '
        'seen with the game\'s camera. It shows: the wreck is several pieces, not one hull. The large main hull section, '
        'a boxy sand-gold armoured block with a raised bridge at its back, a flat deck with a dark slatted grille and a '
        'dark open gap low at its front, lies broken and tilted at the foot of a line of grey-brown rock cliff that runs '
        'behind it from the back middle down to the right; a large rounded sand-gold engine pod lies torn off against '
        'its front left corner; a long broken-off hull section lies on the ground to its left; another broken-off '
        'section lies further to the right, along the foot of the cliff; thin dark smoke rises from the top of the main '
        'hull, and a thinner wisp between it and the left piece; the ground around and between the pieces is dark and '
        'scorched, with small scattered debris. Copy from Image 1 the pieces, their shapes, their sizes and where they '
        'lie against each other, the cliff foot, the scorched ground, the smoke and the camera. Leave out the water, '
        'the trees, the bushes and the open ground at the edges of Image 1. '
        'Image 3 is the game\'s own sprite of the main hull section at four times its size with hard pixels: use it '
        'only to see the main hull\'s panels, its grille and its hatch blocks more clearly; its blocky pixels, its '
        'straight cut edges and its grey background are not the design. Image 4 is a still from the game\'s intro '
        'movie with the intact Kodiak in flight: use it only to understand what the aircraft was, and for its sand-gold '
        'armour panels and its engine pods; the icon shows it wrecked. '
        'Camera: the camera of Image 1, the game\'s camera, high above and in front, the site seen as the game draws it '
        'on its isometric map. ' + FRAMING + 'The subject here is the whole crash site: the main hull with the engine '
        'pod against it sits a little right of the centre, the long broken-off section lies at the left, the other '
        'section at the right; a short stretch of the rock cliff rises behind the main hull and runs down to the right '
        'behind the right-hand section, no higher than the main hull\'s bridge, and ends inside the frame; the dark '
        'scorched ground lies under and between all the pieces and fades into the studio floor in a ragged edge inside '
        'the frame; thin smoke rises from the main hull. Every piece is solid, broken metal with ragged torn edges, '
        'lying on the ground; nothing floats. '
        'Two earlier pictures of this icon must not be repeated: the first cut the hull with a straight vertical line '
        'copied from the edge of the game\'s picture, hung a broken piece in the air and scattered loose coloured pixel '
        'squares; the second showed one whole-looking hull section standing on a clean floor like a model in a '
        'showroom, with no broken-off pieces, no scorched ground, no smoke and no cliff, so that it did not read as a '
        'crashed aircraft. No straight cut edges, no loose coloured specks or pixel squares. Nothing else in the '
        'picture: no people, no vehicles, no units, no structures, no text, no numbers, no signs, no logos. '
        + PLATE_END + style_paragraph())


def jobs_owner():
    """UFOICON and CKODIAKICON, attempt 3, with the owner's picture as Image 1 (the r2232 jobs of 20:44 had no owner
    picture; the UFO one was sent but its picture never taken, the Kodiak one never sent)."""
    base = {j['id']: j for j in json.load(open(JOBS, encoding='utf-8'))}
    spec = [
        ('UFOICON', prompt_ufo_owner(), [OWNER_UFO, P.BG + '/bg_forgotten_ground.png', IN + '/UFOICON_sprite_tone.png',
                                         IN + '/UFOICON_scene.png'],
         'owner\'s in-game picture of the crash site first; trench, crater and spine; mission objects left out'),
        ('CKODIAKICON', prompt_kodiak_owner(), [OWNER_KODIAK, P.BG + '/bg_forgotten_ground.png',
                                                P.IN + '/CKODIAKICON_sprite_wreck.png',
                                                REFS + '/kodiak_cutscene_INTRO_131s_liftoff_intact.png'],
         'owner\'s in-game picture of the crash site first; several pieces, cliff foot, scorch, smoke'),
    ]
    out = []
    for order, (stem, p, ins, why) in enumerate(spec, 1):
        j = json.loads(json.dumps(base['r2232_' + stem]))
        n = 3
        assert p.endswith(style_paragraph()) and all(os.path.exists(x) for x in ins)
        d = '%s/%s' % (P.RAW, stem)
        assert not os.path.exists('%s/attempt%d.png' % (d, n))
        old = '%s/attempt%d_prompt.txt' % (d, n)
        kept = '%s/superseded_attempt%d_prompt_without_owner_picture.txt' % (d, n)
        if os.path.exists(old) and not os.path.exists(kept):
            os.replace(old, kept)
        j.update(id='r2232o_' + stem, order=order, prompt=p, inputs=ins, inputs_exist=True,
                 output='%s/attempt%d.png' % (d, n), change=why, owner_picture_first=True,
                 supersedes=j['id'], prompt_sha256=hashlib.sha256(p.encode('utf-8')).hexdigest())
        open(old, 'w', encoding='utf-8').write(
            p + '\n\n# made from the owner\'s picture (Image 1), 2026-12-11\n# inputs, in upload order:\n'
            + '\n'.join('# Image %d: %s' % (i + 1, x) for i, x in enumerate(ins)) + '\n')
        out.append(j)
    json.dump(out, open(JOBS_OWNER, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    for j in out:
        print(j['id'], j['output'], 'sha', j['prompt_sha256'][:16], 'len', len(j['prompt']))


def jobs():
    old = {j['id']: j for j in json.load(open(STEP3, encoding='utf-8'))}
    spec = [
        ('NTPYRAICON', prompt_ntpyra(), [P.RAW + '/NTPYRAICON/attempt1.png', IN + '/NTPYRAICON_nod_emblem.png',
                                         P.IN19 + '/NTPYRAICON_sprite.png', P.BG + '/bg_nod_ground.png'],
         'edit of attempt1: the two red marks become the game\'s Nod emblem (Shell/NOD.PNG); all else as attempt1'),
        ('UFOICON', prompt_ufo(), [IN + '/UFOICON_layout_tone.png', IN + '/UFOICON_sprite_tone.png',
                                   P.BG + '/bg_forgotten_ground.png', IN + '/UFOICON_scene.png'],
         'scene context (cutscene stills of the ship\'s interior material), toned input per special-3 grades, crash site'),
        ('CKODIAKICON', prompt_kodiak(), [P.IN + '/CKODIAKICON_layout_wreck.png', P.IN + '/CKODIAKICON_sprite_wreck.png',
                                          P.BG + '/bg_forgotten_ground.png', IN + '/CKODIAKICON_scene.png'],
         'scene context (intro and Firestorm intro stills, map capture), crash site on the plate'),
    ]
    out = []
    for order, (stem, p, ins, why) in enumerate(spec, 1):
        j = json.loads(json.dumps(old['r2210_' + stem]))
        n = P.next_attempt(stem)
        assert p.endswith(style_paragraph())
        j.update(id='r2232_' + stem, order=order, batch='icons3-2232-rework', chunk='rework', prompt=p, inputs=ins,
                 inputs_exist=all(os.path.exists(x) for x in ins), output='%s/%s/attempt%d.png' % (P.RAW, stem, n),
                 rework_of=sorted(f for f in os.listdir(P.RAW + '/' + stem) if f.endswith('.png')),
                 owner_words={'NTPYRAICON': 'Nod pyramid needs Nod logo.'}.get(
                     stem, 'Scrin ship and Kodiak crash need greater context (scene reference).'),
                 change=why, prompt_sha256=hashlib.sha256(p.encode('utf-8')).hexdigest())
        open('%s/%s/attempt%d_prompt.txt' % (P.RAW, stem, n), 'w', encoding='utf-8').write(
            p + '\n\n# inputs, in upload order:\n' + '\n'.join('# Image %d: %s' % (i + 1, x) for i, x in enumerate(ins)) + '\n')
        out.append(j)
    json.dump(out, open(JOBS, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    for j in out:
        print(j['id'], j['output'], 'inputs_exist', j['inputs_exist'], 'sha', j['prompt_sha256'][:16], 'len', len(j['prompt']))


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'refs':
        refs()
    elif cmd == 'inputs':
        inputs()
    elif cmd == 'jobs':
        if os.path.exists(JOBS) and '--force' not in sys.argv:
            sys.exit('run2232_rework.json exists (attempt numbers are fixed once sent); pass --force to rebuild')
        jobs()
    elif cmd == 'jobs_owner':
        jobs_owner()
    else:
        print(__doc__)
