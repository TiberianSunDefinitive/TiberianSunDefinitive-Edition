"""icons2119_prompts -- one generation prompt per selection icon of wave 2100 lane icons-2119, and the inventory files.

Writes:
  graphics/_cameo_study/hd/full/_jobs/run2119.json      the browser jobs, tech structures first (run10 job format)
  docs/_triage/icons-2119-inventory.json and .md        every selectable type without an icon, plus what was left out
Needs the reference pictures of icons2119_refs.py and the inventory rows of icons2119_inventory.py.
Every prompt carries the Standard Style Paragraph of _jobs/STYLE_GUIDE.md verbatim (read from that file).

    py -I icons2119_prompts.py
"""
import json
import os
import pickle
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2119_inventory as inv  # noqa: E402
import icons2119_plan as plan  # noqa: E402

MOD = inv.MOD
STUDY = MOD + '/graphics/_cameo_study/hd/full'
INPUTS = STUDY + '/_inputs/icons2119'
JOBS = STUDY + '/_jobs/run2119.json'
RAW = inv.DIST if hasattr(inv, 'DIST') else None
OUTDIR = 'F:/SUN-DEV/dist/_build/wave-2100/icons-2119/raw'


def style_paragraph():
    txt = open(STUDY + '/_jobs/STYLE_GUIDE.md', encoding='utf-8').read()
    m = re.search(r'## 2\. Standard Style Paragraph.*?\n> (.+?)\n', txt, re.S)
    return m.group(1).strip()


BACKDROP = {
    'bg_forgotten_ground': 'the dark neutral studio backdrop used for neutral, civilian and shared subjects (a dark wall with a soft green glow and a dark floor)',
    'bg_gdi_ground': 'the dark GDI faction studio backdrop (a dark blue-grey wall with a warm golden glow along its top edge and a dark floor)',
    'bg_nod_ground': 'the dark Nod faction studio backdrop (a dark charcoal wall with a deep red glow and a dark floor)',
}

# Subject descriptions, written from the reference sprites (Image 2 of each job). Tech structures in full; the
# later batches are shorter and get a second look before their own run.
DESC = {
    # ---- tech structures
    'CAHOSPICON': 'the Tech Hospital, a large neutral civilian hospital: a stepped block of pale lilac-grey concrete wings with flat roofs '
                  'and dark horizontal window bands, laid out as a cross; the highest wing carries a cross-shaped roof with a round white '
                  'helipad marked with a yellow X; small rooftop plant boxes and one short vent stack; a narrow sunken courtyard in the lower '
                  'front wing. No red cross, no lettering, no signs.',
    'CTDAMICON': 'the Dam, a neutral hydro-electric dam: one curved concrete gravity wall with vertical buttress ribs and a gridded face, a '
                 'tall square concrete control tower with windows at its right end, three dark arched turbine outlets at its foot, and dark '
                 'blue river water filling the ground in front of the wall.',
    'MECHBAYICON': 'the Tech Mech Bay, a neutral vehicle repair workshop: a low single-storey industrial shed with an L-shaped plan and a '
                   'broad, gently pitched roof of weathered sand-and-rust metal sheeting, a round dark vent ring in the middle of the roof, a '
                   'row of blue-glazed windows and one open dark service bay in the front wall, a few pipes and small crates on the ground '
                   'in front.',
    'CA0008ICON': 'the Mutant Hovel, a Forgotten mutant shelter: one weathered grey corrugated-metal quonset hut (a half cylinder lying on '
                  'its side, its long axis running diagonally away to the right) with a dark door and a small boarded window in its side, '
                  'a cluster of green Tiberium crystals growing against it beside the door, a ramshackle lean-to, crates and a loose wooden '
                  'plank on the bare ground in front.',
    'CAARMRICON': 'the Civilian Armory, a neutral military compound: a square yard of dark ground inside a chain-link fence on posts; three '
                  'slate-grey concrete bunkers with sloped roofs and dark door slots (a long one on the right, two smaller ones at the '
                  'back and left); a small guard hut at the front corner with a striped yellow-and-black barrier arm; a tall flagpole '
                  'with a pale plain flag in the middle of the yard; two rows of steel tank traps (crossed girders) between the bunkers. '
                  'No national markings, no lettering.',
    'CAARAYICON': 'the Civilian Array, a neutral sensor station: on a grey concrete slab, a tall lattice antenna mast with crossed arms and '
                  'one large round radar dish turned to the upper left, a second smaller dish on a short tower at the left, a low pale '
                  'control building with a sloped front, and a row of small dark equipment cabinets and cable trays along the front edge.',
    'GAOLDCC3ICON': 'the Abandoned War Factory, the burnt-out ruin of a First Tiberium War weapons factory: a low wrecked industrial hall '
                    'of dark grey and white armour panels with a caved-in roof, two short squat towers at its back right, twisted girders '
                    'and broken slabs, half sunk into churned brown earth. A ruin that an engineer can still put to work: no fire, no smoke, '
                    'no people.',
    # ---- campaign and special structures
    'GACNSTICON': 'the Construction Yard: a long low hangar with a curved, ribbed silver-grey roof, four round fan vents in a row along the '
                  'roof with small amber lamps between them, a lowered crane boom at its front left, a wide front door, on a grey concrete '
                  'apron; its house-colour panels in neutral grey, so the one icon serves both sides.',
    'NTPYRAICON': 'the Nod Pyramid: a large stepped pyramid of dark bronze-black stone in three tiers, two glowing red triangular Nod '
                  'emblems set into the upper tier, a dark blue-violet glass capstone at the apex.',
    'GAICBMICON': 'the Deployed ICBM: a tall slender dark missile standing upright in a lattice launch gantry at the left end of a long low '
                  'tracked launcher bed of dark olive armour.',
    'GAOLDCC1ICON': 'the Old Construction Yard: a ruined, half-collapsed First Tiberium War construction yard, a long grey hall with a '
                    'curved roof and a broken crane, sunk into brown earth with rubble around it.',
    'GAOLDCC2ICON': 'the Old Temple: the ruin of a First Tiberium War Temple of Nod, broken grey and black spires and curved ribs rising '
                    'from a low cracked base, sunk into brown earth.',
    'GAOLDCC4ICON': 'the Old Refinery: the ruin of a First Tiberium War Tiberium refinery, a cracked pale grey dome and a squat tower beside '
                    'a broken archway, half buried in brown earth and rubble.',
    'GAOLDCC5ICON': 'the Old Advanced Power Plant: the ruin of a First Tiberium War advanced power plant, four broken round pale grey '
                    'cooling stacks around a cracked dome, in brown earth and rubble.',
    'GAOLDCC6ICON': 'the Old Silos: the ruin of First Tiberium War Tiberium silos, broken pale grey domed tanks lying in brown earth and rubble.',
    'GAKODKICON': 'the GDI Kodiak, the grounded GDI command ship: a long heavy sand-gold armoured spacecraft hull lying flat, a raised '
                  'bridge block in the middle, two big round engine pods at its left, a long armoured nose to the right, small white '
                  'running lights.',
    'NAMNTKICON': 'the Nod Montauk, the grounded Nod command ship: a long black armoured hull shaped like a beetle, two curved black-and-red '
                  'pincer prongs at its front left, rows of red fin blades along its back and sides.',
    'UFOICON': 'the Scrin Ship, a crashed alien vessel: a huge dark glossy hull of overlapping curved black plates with glowing blue-violet '
               'ports, its swept prow raised at the top left, half buried in the ground.',
    'CKODIAKICON': 'the Kodiak Crash: the wrecked sand-gold hull of the GDI Kodiak lying broken on the ground, torn armour plates, a small '
                   'flashing light on the wreck.',
    'DEFDICON': 'the Core Defender of CABAL in its building form: a huge dark violet-grey cyborg machine crouched on two blade legs, a long '
                'cannon arm reaching to the right, small glowing blue-white lights.',
    'OBL2ICON': 'the Obelisk of Darkness: a tall narrow dark gunmetal obelisk with a pointed tip, a few glowing blue slots down its face, on a '
                'small square base.',
    'COREICON': 'the CABAL Core: a round dark gunmetal citadel on a ring of buttress pillars, glowing blue-white spheres inside its frame and '
                'a large angled screen in a frame on top showing a blue glowing face.',
    'OBL1ICON': 'the CABAL Obelisk: a tall dark gunmetal tower leaning back, five dark slots down its face, a glowing blue tip, a stepped '
                'square base with blue lights.',
    'GADROPICON': 'the GDI Dropship Bay: a flat-roofed sand-gold GDI hangar block with a raised landing deck, a round landing pad painted with '
                  'a grey grid and a yellow-and-black hazard square at the front, a short antenna and a small radar ball on the roof.',
    # ---- civilian structures
    'CITY01ICON': 'Connelly Court Apartments: a seven-storey grey concrete apartment block with rows of square windows and two dark bands '
                  'of shop fronts at street level, a street lamp at its corner.',
    'CITY02ICON': 'Lightner\'s Luxury Suites: a tall hotel tower with a rounded corner, white and black horizontal window bands, a dark roof '
                  'top floor.',
    'CITY03ICON': 'an office building: a long eight-storey block of white and black horizontal window bands under a pale roof.',
    'CITY04ICON': 'the Westwood Stock Exchange: a dark glass-and-steel tower with tall vertical window strips and a smaller wing, a street '
                  'lamp beside it.',
    'CITY05ICON': 'the Daily Sun Times building: a stepped early-twentieth-century skyscraper of grey stone with rows of tall windows, '
                  'setbacks toward its top.',
    'CITY06ICON': 'the YEO-CA Cola Corp building: a block of white and black window bands beside a cracked white curved tower.',
    'CITY07ICON': 'urban housing: a low block of white and blue horizontal window bands with a billboard frame on its roof.',
    'CITY08ICON': 'Yee\'s Discount Liquor: a low single-storey city store with a dark flat roof and a long glazed front, a street lamp beside it.',
    'CITY09ICON': 'an abandoned warehouse: a three-storey cracked white and grey stone building with dark empty windows, rubble at its foot.',
    'CITY10ICON': 'an urban storefront: a square three-storey building with a blue-glazed upper facade and dark shop windows at street level.',
    'CITY11ICON': 'the Ambrose Lounge: two linked round towers with curving black window bands and cracked white caps.',
    'CITY12ICON': 'Bostic Tower: a round tower with curving black window bands beside a narrow white rounded wing.',
    'CITY13ICON': 'the Hewitt Hair Salon: a cluster of round white towers with curving black window bands.',
    'CITY14ICON': 'business offices: a single round white tower with curving black window bands and a cracked base.',
    'CITY15ICON': 'the 2nd National Bank: a long low cream stone building with tall ribbed pilasters, a cracked wall and a flat roof.',
    'CITY16ICON': 'a highrise hotel: a tall slab of cream stone with ribbed pilasters and a flat roof with a few rooftop boxes.',
    'CITY17ICON': 'the Projects: a tall ochre-brick housing block with dense rows of windows and a lower wing with a domed water tank.',
    'CITY18ICON': 'Archer Asylum: a large L-shaped ochre-brick institution with rows of windows and a flat roof with a water tower.',
    'CITY20ICON': 'a gas pump island: a small roofed island with two fuel pumps under a flat canopy.',
    'CITY21ICON': 'a gas station sign: a tall thin pole carrying a round dark sign with a yellow ring, on a small base.',
    'CITY22ICON': 'a church: a small dark-roofed stone church with a tall pointed steeple and round rose windows in its gables.',
    'ABAN01ICON': 'the WS Logging Company: a long abandoned timber mill of dark brown wooden halls with broken roofs, snow drifted around it.',
    'ABAN02ICON': 'the Pannullo Hacienda: an abandoned farm, a dark barn with two tall round silos with silver domes, snow around it.',
    'ABAN03ICON': 'an abandoned factory: a burnt-out timber industrial hall with its roof beams exposed, snow around it.',
    'ABAN04ICON': 'City Hall: an abandoned seven-storey grey concrete block with rows of windows, snow on its roof.',
    'ABAN05ICON': 'a hunting lodge: a long two-storey abandoned timber lodge with a snowy pitched roof and chimneys, a broken fence in front.',
    'ABAN06ICON': 'a local inn: an abandoned two-storey house with a steep snowy roof, a broken dormer and white walls.',
    'ABAN08ICON': 'an abandoned warehouse: a three-storey square block with blue window frames and a boarded shopfront, snow on its roof.',
    'ABAN09ICON': 'Tall\'s Residence: a small abandoned white house with a steep snowy gable roof and a porch.',
    'ABAN10ICON': 'Denzil\'s Last Chance Motel: an abandoned three-storey white block with dark windows, debris in the snow around it.',
    'ABAN11ICON': 'Miele Manor: a two-storey abandoned manor of dark timber with a snowy hipped roof.',
    'ABAN12ICON': 'Kettler\'s Place: a two-storey abandoned white house with a snowy roof and a small porch.',
    'ABAN13ICON': 'Long\'s Home: a small abandoned single-storey cottage with a snowy roof.',
    'ABAN14ICON': 'a local store: a small flat-roofed abandoned shop with two dark windows, snow on its roof.',
    'ABAN15ICON': 'Adam\'s House: a small abandoned timber house with a snowy pitched roof and boarded windows.',
    'CTVEGAICON': 'Vega\'s Pyramid: a stepped Mayan pyramid of sandstone terraces with one broad staircase up its front and a small temple '
                  'on its top.',
    'CAPYR01ICON': 'a pyramid: a smooth four-sided sandstone pyramid of the Egyptian kind.',
    'CAPYR02ICON': 'a pyramid: a weathered four-sided sandstone pyramid with a cracked face.',
    'CAPYR03ICON': 'a damaged pyramid: a four-sided sandstone pyramid with a broken crater near its apex and cracks down its faces.',
    'CA0001ICON': 'Rade\'s Roadhouse: a low wide prefabricated shelter of dark grey panels with a flat ribbed roof, a few antennae, '
                  'brown earth and debris around it.',
    'CA0002ICON': 'Sandberg and Son\'s: a prefabricated hall with glazed ochre-framed walls and a pale tower with a stack in its middle, '
                  'crates and barrels beside it.',
    'CA0003ICON': 'temporary housing: a long prefabricated dormitory with glazed ochre-framed walls and a flat roof.',
    'CA0004ICON': 'a waystation: a low prefabricated dark-panelled shelter with a covered walkway and a small turret, cables beside it.',
    'CA0005ICON': 'Ferbie\'s 4 Sale: a long low prefabricated dark-panelled shop with skylights in its roof.',
    'CA0006ICON': 'deluxe accommodations: a prefabricated dark-panelled lodge with a raised pale cabin and a row of skylights.',
    'CA0007ICON': 'a field generator: a low dark prefabricated block with a coiled black cable, a small dish and an antenna on its roof.',
    'CA0009ICON': 'a subterranean dwelling: a long pale grey half-cylinder shelter lying on its side, short vent pipes standing beside it, '
                  'barrels and loose planks around it.',
    'CA0010ICON': 'the Leary Traveller Inn: a cluster of prefabricated pale and dark modules around a tall thin antenna mast.',
    'CA0011ICON': 'a water tank: a large horizontal pale grey cylindrical tank on low supports, with a short tower and pipes at one end.',
    'CA0012ICON': 'a greenhouse: a long glass greenhouse with a sawtooth roof of blue-tinted panes on a pale frame.',
    'CA0013ICON': 'a water purifier: a dark industrial plant of black tanks, pipes and four tall slim stacks.',
    'CA0014ICON': 'an observation tower: a squat two-level prefabricated tower of dark panels with a glazed upper floor and a flat roof.',
    'CA0015ICON': 'a Port-A-Shack: a small pale prefabricated cabin with a pitched roof, a solar panel and a little vent.',
    'CA0016ICON': 'D\'s Dog House: a two-storey pale prefabricated cabin stack with pitched roofs, braced by thin poles.',
    'CA0017ICON': 'an energy transformer: a dark transformer block on a pale slab with a tall olive pylon carrying a crossbar of insulators '
                  'and a small antenna on top.',
    'SOLARICON': 'a solar panel: a long tilted row of blue photovoltaic panels in pale frames on slim A-frame legs.',
    # ---- vehicles
    'CARICON': 'a civilian automobile: a grey four-door sedan of the 2030s.',
    'BUSICON': 'a school bus: a long civilian bus with a flat pale roof and a dark front.',
    'WINIICON': 'a recreational vehicle: a white motorhome with a rounded roof pod and a dark windscreen.',
    'PICKICON': 'a pickup truck: a grey civilian pickup with an open load bed.',
    'HORVICON': 'the old harvester: a grey wheeled harvester with an open scoop of long tines at its front, a cab on top and five pairs of wheels.',
    'MONOENGICON': 'a locomotive: a long streamlined grey monorail engine with a dark cab front.',
    'MONOCARICON': 'a train car: a long plain grey monorail passenger car.',
    'TRUCKAICON': 'a truck: a white-cabbed civilian flatbed truck with an empty ochre load bed.',
    'TRUCKBICON': 'a loaded truck: a white-cabbed civilian truck carrying a large ochre cargo crate.',
    'VISSMLICON': 'a baby Visceroid: a small slimy green Tiberium blob creature with a few stubby limbs.',
    'VISLRGICON': 'an adult Visceroid: a large slimy green Tiberium blob creature with tentacle-like limbs.',
    'ICBMICON': 'the GDI Missile Launcher: a long tracked transporter-erector of dark olive armour carrying one black missile lying along its bed.',
    'JEEPICON': 'a light four-wheeled military jeep with a pintle-mounted machine gun behind the cab.',
    'CARGOCARICON': 'a cargo car: a long dark grey monorail freight car with black bands.',
    'FLOATERICON': 'a Tiberium Floater: a drifting jellyfish-like Tiberium creature, a glowing yellow core trailing a mass of long thin brown tendrils.',
    'FTNKICON': 'the Flame Tank: a tracked tank with two big rounded flame-thrower pods on its turret.',
    'DEFENDERICON': 'the Core Defender: a huge dark violet-grey cyborg walker of CABAL with a spiked back, two heavy arms and armoured legs.',
    # ---- infantry
    'CIV1ICON': 'a civilian: a red-haired man in a pale grey shirt and blue jeans.',
    'CIV2ICON': 'a civilian: a dark-haired man in a grey jacket and dark trousers.',
    'CIV3ICON': 'a civilian technician: a man in a white shirt and khaki trousers.',
    'DOGGIEICON': 'a Tiberian Fiend: a four-legged dark beast with green Tiberium crystal spikes growing out of its back.',
    'OXANNAICON': 'Oxanna Kristos, a Nod officer, in a black uniform with red trim.',
    'TRATOSICON': 'Tratos, the elder leader of the Forgotten mutants, in a long pale robe.',
}

ROLE = {'tech': 'a neutral tech structure an engineer can capture', 'special': 'a structure placed by missions and modes, never built',
        'civilian': 'a civilian structure', 'vehicle': 'a civilian or mission vehicle', 'infantry': 'a civilian or story character'}

NEEDS = {
    'OXANNAICON': 'cutscene stills of Oxanna Kristos (face, hair, costume) must be added as an input before this job runs',
    'TRATOSICON': 'cutscene stills of Tratos (face, hair, costume) must be added as an input before this job runs',
    'JEEPICON': 'the voxel render failed (JEEP.HVA has no usable frame): a reference picture must be made before this job runs; '
                'rules [JEEP] has no Name= and no Owner=, so it may never appear in play',
    'VISSMLICON': 'the reference sprite was drawn with the wrong palette (orange); the creature is green',
    'VISLRGICON': 'the reference sprite was drawn with the wrong palette (orange); the creature is green',
}


def prompt(entry, style):
    kind = entry['kind']
    bdtext = BACKDROP[entry['backdrop']]
    desc = DESC[entry['stem']]
    if kind == 'building':
        cam = ('the camera of the game: high above and in front, the structure seen as the game draws it on its isometric '
               'map, whole, base and every layer included')
        frame = 'the whole structure fills nearly the whole width of the frame and sits on the floor in the lower part of the picture'
        sprite = 'the same in-game sprite at four times its size with hard pixels (when two views are shown: temperate art left, snow art right)'
    elif kind == 'infantry':
        cam = 'a camera at chest height, the figure in three-quarter view turned to the left, framed like the infantry cameos (cut at the knees)'
        frame = 'the figure fills the height of the frame'
        sprite = 'the in-game sprite at five times its size with hard pixels: its eight standing facings, for the outfit and colours only'
    else:
        cam = 'a camera in front, to the left and above, three-quarter view, as the vehicle cameos show their vehicles'
        frame = 'the subject fills most of the width of the frame and stands on the floor in the lower part of the picture'
        sprite = 'the in-game art (a render of its voxel model, or its sprite at five times its size) for the design and colours only'
    return (
        'Create ONE image, 4:3 landscape: a new high-definition Tiberian Sun selection icon (a sidebar cameo) of %s, %s. '
        'Image 1 is a LAYOUT GUIDE, not a design: the game\'s own art of this subject, enlarged and blurred on purpose and placed on the '
        'backdrop where the subject of this icon goes. It is the authority for the camera, the position and size of the subject in the '
        'frame and its main colours. Its blur and blocky shapes are NOT the design: render a clean, sharp, detailed subject. '
        'Image 2 is %s: use it for the design, the shapes, the part count and the paint; copy none of its grey background%s. '
        'Image 3 is %s: use exactly this backdrop, filling the whole picture behind the subject, with a soft grounded floor shadow under '
        'the subject. Camera: %s; camera angle and zoom come from Image 1. Framing: %s; do not zoom out, do not shrink the subject or add '
        'empty margins. Subject: %s Nothing else in the picture: no people unless named, no vehicles unless named, no text, no numbers, no '
        'signs, no logos. %s'
    ) % (entry['label'], ROLE[entry['batch']], sprite,
         ' and none of the snow' if kind == 'building' else '', bdtext, cam, frame, desc, style)


def main():
    style = style_paragraph()
    rows = inv.main()
    jobs = []
    for i, e in enumerate(sorted(plan.ICONS, key=lambda e: plan.BATCHES.index(e['batch']))):
        lay = INPUTS + '/%s_layout.png' % e['stem']
        spr = INPUTS + '/%s_sprite.png' % e['stem']
        job = {
            'id': 'r2119_%s' % e['stem'], 'order': i + 1, 'batch': e['batch'], 'kind': 'single', 'new_cameo': True,
            'faction': e['backdrop'].split('_')[1], 'backdrop': e['backdrop'], 'aspect': '4:3',
            'subjects': [{'cell': 'whole image', 'cam': e['stem'], 'label': e['label'], 'types': e['types']}],
            'inputs': [lay, spr, STUDY + '/_inputs/%s.png' % e['backdrop']],
            'inputs_exist': os.path.exists(lay) and os.path.exists(spr),
            'prompt': prompt(e, style),
            'output': OUTDIR + '/%s/attempt1.png' % e['stem'],
            'art_change': ['[%s] Cameo=%s' % (img, e['stem']) for img in sorted({r['image'] for r in rows if r['id'] in e['types']})],
        }
        if e['stem'] in NEEDS:
            job['needs'] = NEEDS[e['stem']]
        jobs.append(job)
    missing = [j['id'] for j in jobs if not j['inputs_exist']]
    json.dump(jobs, open(JOBS, 'w'), indent=1)

    # stems must not shadow a file the game already has
    idx, _ = pickle.load(open(MOD + '/tools/mix/index.pkl', 'rb'))
    sys.path.insert(0, MOD + '/snapshots/pre-buildanim2/tools')
    from mixread import tsid
    clash = [e['stem'] for e in plan.ICONS if tsid(e['stem'] + '.SHP') in idx or os.path.exists(inv.GAME + '/Cameos/%s.PNG' % e['stem'])]

    stem_of = {t: e for e in plan.ICONS for t in e['types']}
    out = {'lane': 'icons-2119', 'how_the_hud_picks': {
        'selection_well': 'code/hud.cpp Paint_Bar_Selection: Fetch_Cameo(Cameo_Stem_For_Player(_SelType), Sidebar_Cameo_For_Player(_SelType))',
        'stem': 'code/hud.cpp Cameo_Stem_For_House: Effective_Cameo_Type(), then art NodCameo= for a Nod player, else CameoFilename '
                '(art Cameo= of the type\'s image section, code/techtype.cpp Read_INI)',
        'picture': 'code/hud.cpp Fetch_Cameo / Decode_Bitmap_For_Stem: Cameos/<STEM>.PNG beside Game.exe, then <STEM>.PNG, <STEM>.PCX in the '
                   'archives, then the SHP shape; no Cameo= key leaves CameoFilename empty and CameoData = XXICON.SHP, a blank grey plate',
        'engine_change_needed': False,
        'why_no_engine_change': 'The art Cameo= key is read for every techno type whether or not it can be built, and Fetch_Cameo looks up '
                                'Cameos/<STEM>.PNG by the stem even when <STEM>.SHP does not exist (Retrieve_Cameo then falls back to the '
                                'XXICON shape, used only for the base size 64x48). A new icon needs Cameos/<STEM>.PNG plus one art line '
                                '[<image>] Cameo=<STEM>; both are data, staged at install time (step 4).'},
        'tech_batch_first': [e['stem'] for e in plan.ICONS if e['batch'] == 'tech'],
        'icons': [], 'types_without_icon': [], 'left_out': [], 'stem_clashes': clash, 'jobs_missing_inputs': missing}
    for e in plan.ICONS:
        out['icons'].append({k: e[k] for k in ('batch', 'stem', 'label', 'types', 'image', 'backdrop')} | {
            'sprite_ref': INPUTS + '/%s_sprite.png' % e['stem'], 'layout_ref': INPUTS + '/%s_layout.png' % e['stem'],
            'job': 'r2119_%s' % e['stem'], 'needs': NEEDS.get(e['stem'], '')})
    order = {b: i for i, b in enumerate(plan.BATCHES)}
    for r in rows:
        if r['status'] == 'has_icon':
            continue
        e = stem_of.get(r['id'])
        rec = {k: r[k] for k in ('id', 'name', 'kind', 'group', 'owner', 'image', 'art_cameo', 'status', 'reason', 'defined_in')}
        rec['sprite'] = (INPUTS + '/%s_sprite.png' % e['stem']) if e else ''
        if e and r['selectable']:
            rec['batch'] = e['batch']
            rec['planned_stem'] = e['stem']
            out['types_without_icon'].append(rec)
        else:
            rec['why_left_out'] = ('not selectable (%s)' % (r['notes'] or 'Selectable=no') if not r['selectable']
                                   else 'has the original classic cameo %s.SHP (HTOL demo only)' % r['stem'] if r['status'] == 'classic_only'
                                   else 'no art that the reference renderer could draw')
            out['left_out'].append(rec)
    out['types_without_icon'].sort(key=lambda r: (order[r['batch']], r['planned_stem'], r['id']))
    T = inv.T
    json.dump(out, open(T + '/icons-2119-inventory.json', 'w'), indent=1)
    write_md(out, T + '/icons-2119-inventory.md')
    print('jobs', len(jobs), 'icons', len(plan.ICONS), 'types', len(out['types_without_icon']), 'left out', len(out['left_out']),
          'clash', clash, 'missing inputs', missing)


def write_md(out, path):
    L = ['# icons-2119 inventory: selectable types without a selection icon', '',
         'Wave 2100, item 11, step 1. Made by `modernization/tools/graphics/cameo_render/icons2119_inventory.py`, '
         '`icons2119_refs.py` and `icons2119_prompts.py` (run in that order; the last writes this file and '
         '`graphics/_cameo_study/hd/full/_jobs/run2119.json`).', '',
         '## How the HUD picks the icon of a selected object', '']
    h = out['how_the_hud_picks']
    L += ['- Selection well: %s.' % h['selection_well'], '- Stem: %s.' % h['stem'], '- Picture: %s.' % h['picture'], '',
          '**Engine change: none needed.** ' + h['why_no_engine_change'], '',
          'Sources: rules = game-folder `rules.ini`, `firestrm.ini`, `EXPAND99/YRPARITY.INI`, `TSPIKE.INI`, `DROPSHIP.INI`, `HTOL.INI`; '
          'art = `SUNFIRST/art.ini`, stock `ARTFS.INI`, and the art sections of the overlays. Map files that add their own types were '
          'not scanned. "Selectable" follows rules `Selectable=` (default yes); buildings that turn into an overlay or a tile, and '
          '`InvisibleInGame=yes`, are counted as not selectable.', '',
          'Types that share one art image share one icon (the engine reads `Cameo=` from the image section). Types whose art is the same '
          'design under two names also share one: the two Tech Mech Bays (`CITY19`, `ABAN16`), the gas pumps, gas station signs and '
          'churches of the city and snow sets, and the four solar panels.', '',
          'Tech batch: the engine\'s own test (`BuildingTypeClass::Is_Tech_Structure`, `rmgtech.h` `Is_Tech`: capturable, not a bridge '
          'hut, and a tech role) picks the Hospital, the Armory, the Civilian Array (`CASENSOR`), both Tech Mech Bays and the Mutant Hovel. '
          'Added to the batch: the Abandoned War Factory (`CAOLDWF`, `TechBuilding=yes`, engineer-captured; it shares the art image '
          '`GAOLDCC3` with the Old Weapons Factory) and the Dam (`CTDAM`), which `YRPARITY.INI` lists among the tech structures although '
          'rules do not make it capturable. The Tiberium Spike (`TSPIKE`) already has its icon (`TSPKICON`).', '',
          '## Icons to make, tech structures first (%d icons for %d types)' % (len(out['icons']), len(out['types_without_icon'])), '',
          '| batch | stem | label | rules types | art image | backdrop | needs |', '|---|---|---|---|---|---|---|']
    for e in out['icons']:
        L.append('| %s | `%s` | %s | %s | `%s` | %s | %s |' % (e['batch'], e['stem'], e['label'], ', '.join('`%s`' % t for t in e['types']),
                                                           e['image'], e['backdrop'].replace('bg_', '').replace('_ground', ''), e['needs']))
    L += ['', '## Every selectable type without an icon', '', '| batch | type | name | kind | owner | art image | why it has no icon | planned stem |',
          '|---|---|---|---|---|---|---|---|']
    for r in out['types_without_icon']:
        L.append('| %s | `%s` | %s | %s | %s | `%s` | %s | `%s` |' % (r['batch'], r['id'], r['name'], r['kind'], r['owner'] or '-', r['image'],
                                                                 r['reason'], r['planned_stem']))
    L += ['', '## Left out', '', '| type | name | why |', '|---|---|---|']
    for r in out['left_out']:
        L.append('| `%s` | %s | %s |' % (r['id'], r['name'], r['why_left_out']))
    L += ['', '## References and prompts', '',
          '- Reference pictures: `graphics/_cameo_study/hd/full/_inputs/icons2119/<STEM>_sprite.png` (the game art, hard pixels) and '
          '`<STEM>_layout.png` (layout guide, blurred on purpose, the run 10 convention for icons without an original cameo).',
          '- Jobs: `graphics/_cameo_study/hd/full/_jobs/run2119.json`, one per icon, in batch order; inputs: layout guide, sprite, '
          'backdrop; every prompt carries the Standard Style Paragraph of `_jobs/STYLE_GUIDE.md` verbatim; outputs go to '
          '`dist/_build/wave-2100/icons-2119/raw/<STEM>/attemptN.png`.',
          '- No outside render of these structures is in the study archive (`_cameo_study/wiki`, `archive`, `cybergooch_refs`); the '
          'in-game art is the only subject reference. The accepted Tiberium Spike icon (`TSPKICON`) is the nearest style match for a '
          'neutral tech structure.',
          '- Installing an icon needs, besides `Cameos/<STEM>.PNG`, the art line listed in the job (`art_change`), for example '
          '`[CAHOSP] Cameo=CAHOSPICON`.', '']
    if out['stem_clashes']:
        L += ['Stem clashes: ' + ', '.join(out['stem_clashes']), '']
    open(path, 'w', encoding='utf-8').write('\n'.join(L))


if __name__ == '__main__':
    main()
