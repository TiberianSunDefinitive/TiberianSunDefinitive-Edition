"""Features that take sounds but are not rules objects, and the extra sound keys on units and structures.

Read only. Called by assign_data.GameData.load(). Everything here is built from the live files: the rules layers
(rules.ini, firestrm.ini, YRPARITY.INI), art.ini, SPATIAL.INI, the Speech folder, and the engine's own tables in
OpenTS-src/code (vox.hh, vox.cpp). README.md ("Features") says how each list was found.

Item keys: feature:<ID>, upper case. Slots added here:
  announce / announce_cabal   Speech\\EVA\\<VOX_NAME>.wav / Speech\\CABAL\\<VOX_NAME>.wav (the loose Definitive lines)
  ambient                     the Sample= of a SPATIAL.INI profile
  k:<Key>                     one rules key that takes sound names (the slot info says section, key, list or not)
"""

import csv
import os
import re
from collections import OrderedDict
import assign_data as A

# categories (item "kind" of a feature) in list order
FEATURE_KINDS = OrderedDict([
	('eva_super', 'Announcer: ready and superweapon lines'),
	('eva_lost', 'Announcer: lost and under attack'),
	('eva_build', 'Announcer: build and production'),
	('eva_capture', 'Announcer: captured and garrison'),
	('eva_mode', 'Announcer: game modes and match'),
	('eva_other', 'Announcer: other'),
	('super', 'Superweapons'),
	('ui', 'Command and UI sounds'),
	('messages', 'Messages and network lobby'),
	('world', 'World sounds from the rules'),
	('weather', 'Weather and ion storm'),
	('crate', 'Crates'),
	('garrison', 'Garrison (Definitive)'),
	('anim', 'Animation sounds (art.ini)'),
	('amb_weather', 'Ambient: weather and ion storm'),
	('amb_base', 'Ambient: base and structures'),
	('amb_env', 'Ambient: environment'),
	('amb_ground', 'Ambient: ground and surfaces'),
	('amb_other', 'Ambient: other'),
])

# sound keys the engine reads on a unit or structure section (techtype.cpp, objtype.cpp, builtype.cpp): key -> label
TYPE_KEYS = OrderedDict([
	('CrushSound', 'Crush sound'), ('AuxSound1', 'Aux sound 1'), ('AuxSound2', 'Aux sound 2'),
	('DeploySound', 'Deploy sound'), ('UndeploySound', 'Undeploy sound'),
	('CloakSound', 'Cloak sound'), ('UncloakSound', 'Uncloak sound'),
	('EnterTransportSound', 'Enter transport sound'), ('LeaveTransportSound', 'Leave transport sound'),
	('GateUpSound', 'Gate up sound'), ('GateDownSound', 'Gate down sound'),
])
LIST_KEYS = {'VoiceComment', 'IceCrackSounds', 'PropulsionSoundEffect', 'CreditTicks'}

# Which per-type keys the engine reads for each kind: objtype.cpp (CrushSound), techtype.cpp (AuxSound1/2, Cloak,
# Uncloak, Enter/LeaveTransport), builtype.cpp (DeploySound/UndeploySound into the aux sounds, GateUp/GateDown) and
# infatype.cpp (VoiceComment). A key the type does not set still gets a slot, marked optional, so a sound can be given.
KIND_KEYS = {
	'infantry': ['CrushSound', 'CloakSound', 'UncloakSound', 'EnterTransportSound', 'LeaveTransportSound', 'AuxSound1', 'AuxSound2'],
	'vehicle': ['CrushSound', 'CloakSound', 'UncloakSound', 'EnterTransportSound', 'LeaveTransportSound', 'AuxSound1', 'AuxSound2'],
	'aircraft': ['CloakSound', 'UncloakSound', 'EnterTransportSound', 'LeaveTransportSound', 'AuxSound1', 'AuxSound2'],
	'building': ['DeploySound', 'UndeploySound', 'GateUpSound', 'GateDownSound', 'CloakSound', 'UncloakSound'],
}

# the global features: id -> (kind, name, meta, [(section, key, label)])
GLOBAL = OrderedDict([
	('UI', ('ui', 'Command and UI sounds',
		'[AudioVisual] of the rules, read by rules.cpp. Played when a unit is told to stop, guard, scatter or deploy, when something is scolded '
		'or sold, on interface clicks and beeps (hud.cpp, beacon.cpp, options.cpp), the radar going on and off (radar.cpp) and the credit counter (credits.cpp).',
		[('AudioVisual', 'StopSound', 'Stop command'), ('AudioVisual', 'GuardSound', 'Guard command'),
		 ('AudioVisual', 'ScatterSound', 'Scatter command'), ('AudioVisual', 'DeploySound', 'Deploy command'),
		 ('AudioVisual', 'ScoldSound', 'Scold'), ('AudioVisual', 'SellSound', 'Sell'),
		 ('AudioVisual', 'GenericClick', 'Interface click'), ('AudioVisual', 'GenericBeep', 'Interface beep'),
		 ('AudioVisual', 'RadarOn', 'Radar on'), ('AudioVisual', 'RadarOff', 'Radar off'),
		 ('AudioVisual', 'CreditTicks', 'Credit counter ticks')])),
	('MESSAGES', ('messages', 'Messages and network lobby',
		'[AudioVisual] of the rules, read by rules.cpp. IncomingMessage plays for an in-game chat message (msglist.cpp); OptionsChanged when a '
		'player changes the game options (init.cpp); the rest belong to the classic network dialogs (netdlg2.cpp).',
		[('AudioVisual', 'IncomingMessage', 'Incoming message'), ('AudioVisual', 'OptionsChanged', 'Options changed'),
		 ('AudioVisual', 'PlayerJoined', 'Player joined'), ('AudioVisual', 'PlayerLeft', 'Player left'),
		 ('AudioVisual', 'GameForming', 'Game forming'), ('AudioVisual', 'GameClosed', 'Game closed'),
		 ('AudioVisual', 'SystemError', 'System error')])),
	('WORLD', ('world', 'World sounds from the rules',
		'[AudioVisual] of the rules, read by rules.cpp. Digging, cloaking, building damage and collapse, parachutes, a structure placed '
		'(BuildingSlam, house.cpp), an MCV unpacking (BuildingDrop, unit.cpp), gates that set no sound of their own and the Obelisk charging (building.cpp).',
		[('AudioVisual', 'DigSound', 'Dig'), ('AudioVisual', 'CloakSound', 'Cloak and decloak'),
		 ('AudioVisual', 'CrumbleSound', 'Building crumble'), ('AudioVisual', 'BlowupSound', 'Building at half strength'),
		 ('AudioVisual', 'ChuteSound', 'Parachute'), ('AudioVisual', 'BuildingSlam', 'Structure placed'),
		 ('AudioVisual', 'BuildingDrop', 'MCV unpacks'), ('AudioVisual', 'GateUp', 'Gate opens (default)'),
		 ('AudioVisual', 'GateDown', 'Gate closes (default)'), ('AudioVisual', 'TeslaCharge', 'Obelisk charge')])),
	('WEATHER', ('weather', 'Weather and ion storm (rules)',
		'[AudioVisual] of the rules, read by rules.cpp; ion.cpp plays LightningSound for a flash and picks the sounds named Thunder1 or '
		'Thunder2 first, so those two names win when they exist in the sound list. The rain, wind and storm beds are under Ambient.',
		[('AudioVisual', 'LightningSound', 'Lightning'), ('AudioVisual', 'IceCrackSounds', 'Ice cracking')])),
	('CRATE', ('crate', 'Crates',
		'[CrateRules] of the rules, read by rules.cpp. The crate announcer lines (veteran, cloak, darkness, trap) are under Announcer.',
		[('CrateRules', 'HealCrateSound', 'Heal crate')])),
	('GARRISON', ('garrison', 'Garrison (Definitive)',
		'YRPARITY.INI [AudioVisual] and [CombatDamage], read by building.cpp (Garrison*Sound) and the combat rules. SPATIAL.INI [WorldSwap] '
		'swaps these cues (GATEUP1@GarrisonEnter and so on), so the sound heard may differ from the name set here.',
		[('AudioVisual', 'GarrisonEnterSound', 'Structure taken'), ('AudioVisual', 'GarrisonJoinSound', 'Further occupant'),
		 ('AudioVisual', 'GarrisonLeaveSound', 'Occupants leave'), ('CombatDamage', 'BuildingAbandonedSound', 'Building abandoned')])),
])

SUPER_KEYS = [('RechargeVoice', 'Ready line (RechargeVoice)', 'vox'), ('ChargingVoice', 'Charging line (ChargingVoice)', 'vox'),
	('ImpatientVoice', 'Impatient line (ImpatientVoice)', 'vox'), ('SuspendVoice', 'On-hold line (SuspendVoice)', 'vox'),
	('LaunchSound', 'Launch sound (LaunchSound)', 'sound'), ('ArriveSound', 'Arrival sound (ArriveSound)', 'sound'),
	('EffectSound', 'Effect sound (EffectSound)', 'sound')]
ANIM_KEYS = [('Report', 'Report'), ('StartSound', 'Start sound'), ('BounceSound', 'Bounce sound'),
	('ExpireSound', 'Expire sound'), ('StopSound', 'Stop sound')]


def split_names(value):
	return [t.strip() for t in (value or '').split(',') if t.strip() and t.strip().lower() not in ('<none>', 'none')]


# ---------------------------------------------------------------------------- the engine's EVA tables

def read_vox(sun):
	"""(lines, extended names, missing lines) from OpenTS-src/code/vox.hh and vox.cpp; ([], set(), []) when absent.
	A line is {'id': 'VOX_X', 'table': '00-I600', 'text': comment, 'index': enum position, 'extended': bool, 'definitive': bool}."""
	code = os.path.join(A.DEV, 'OpenTS-src', 'code')
	lines = []
	try:
		with open(os.path.join(code, 'vox.hh'), encoding='utf-8', errors='replace') as f:
			hh = f.read()
	except OSError:
		return [], set(), []
	body = hh.split('enum VoxType', 1)[-1].split('VOX_COUNT', 1)[0]
	for m in re.finditer(r'^/\*\s*([0-9A-Za-z\-]+)\s*\*/\s*(VOX_[A-Z0-9_]+)\s*,[ \t]*(?://+[ \t]*(.*))?$', body, re.M):
		lines.append({'id': m.group(2), 'table': m.group(1), 'text': (m.group(3) or '').strip(), 'index': len(lines)})
	ext_first = re.search(r'VOX_EXTENDED_FIRST\s*=\s*(VOX_\w+)', hh)
	def_first = re.search(r'VOX_DEFINITIVE_ONLY_FIRST\s*=\s*(VOX_\w+)', hh)
	ids = [l['id'] for l in lines]
	e0 = ids.index(ext_first.group(1)) if ext_first and ext_first.group(1) in ids else len(ids)
	d0 = ids.index(def_first.group(1)) if def_first and def_first.group(1) in ids else len(ids)
	for l in lines:
		l['extended'] = l['index'] >= e0
		l['definitive'] = l['index'] >= d0
	names = set()
	missing = []
	try:
		with open(os.path.join(code, 'vox.cpp'), encoding='utf-8', errors='replace') as f:
			cpp = f.read()
		arr = cpp.split('ExtendedNames[] = {', 1)[1].split('};', 1)[0]
		names = set(re.findall(r'"(VOX_\w+)"', arr))
		blk = cpp.split('MissingLines[] = {', 1)[1].split('};', 1)[0]
		missing = re.findall(r'\{\s*(VOX_\w+)\s*,\s*(true|false)\s*,\s*"(VOX_\w+)"\s*\}', blk)
	except (OSError, IndexError):
		pass
	return lines, names, missing


def eva_kind(name):
	n = name.upper()
	if re.search(r'LOST|DESTROYED|OFFLINE|UNDER_ATTACK|_ATTACK|DEFEAT|ABANDONED|RAIDED|DECODING', n):
		return 'eva_lost'
	if re.search(r'READY|CHARGING|LAUNCHED|INCOMING|FIRESTORM|ION_CANNON|DROPPODS', n):
		return 'eva_super'
	if re.search(r'CAPTURED|INFILTRATED|GARRISON|BEACON|RECOVERED', n):
		return 'eva_capture'
	if re.search(r'BUILD|QUEUE|UPGRADE|CONSTRUCT|PRODUCTION|SOLD|SELL|RALLY|REPAIR|TRAINING|DEPLOY|DROP|MCV', n):
		return 'eva_build'
	if re.search(r'MODE|KOTH|SURV_|MEGA|HORDE|TACITUS|WDT|SUDDEN|TIME|OBSERVER|VICTOR|CRATE|MATCH|CHEAT|SPY|TRANSMISSION|ACHIEVEMENT', n):
		return 'eva_mode'
	return 'eva_other'


def speech_texts(sun):
	"""VOX name -> spoken text of the EVA line, from Speech/lines.csv."""
	out = {}
	try:
		with open(A.game_path(sun, os.path.join('Speech', 'lines.csv')), encoding='utf-8', newline='') as f:
			for row in csv.DictReader(f):
				if row.get('voice') == 'EVA' and row.get('id') and row.get('text'):
					out.setdefault(row['id'], row['text'])
	except OSError:
		pass
	return out


# ---------------------------------------------------------------------------- build

def title(name):
	return re.sub(r'\s+', ' ', name.replace('_', ' ').strip()).capitalize()


def extend(game):
	"""Adds feature items, the extra key slots on types, and the Definitive ('new') marks to game.items."""
	sun = game.sun
	layers = game.rules_layers
	yr = layers.get('YRPARITY.INI')
	base_layers = [v for k, v in layers.items() if k != 'YRPARITY.INI']

	def last_layer(section, key):
		found = None
		for name, layer in layers.items():
			if key.upper() in layer.section(section):
				found = name
		return found

	def key_slot(section, key, label, accepts, new_hint=False):
		raw = game.rules.get(section, key, '')
		lst = key in LIST_KEYS or key.upper() in {k.upper() for k in LIST_KEYS}
		names = split_names(raw)
		layer = last_layer(section, key)
		if accepts == 'vox':
			cur = ['vox:' + n for n in names]
		else:
			cur = [game.stock_ref(n) for n in names]
		return OrderedDict(current=cur, source='%s [%s] %s=%s' % (layer or 'rules', section, key, raw if layer else '(not set)'),
			label=label, section=section, key=key, list=lst, accepts=accepts, new=(layer == 'YRPARITY.INI') or new_hint)

	# ---- Definitive marks and extra keys on the existing items
	import assign_data as A
	type_lists = [n for n, _ in A.TYPE_LISTS]
	def listed(layer, up):
		return any(up == v.upper() for ln in type_lists for v in layer.section(ln).values())
	for key, it in game.items.items():
		if it['kind'] == 'weapon':
			up = it['id'].upper()
			it['new'] = bool(yr and yr.has(up) and not any(l.has(up) for l in base_layers))
			continue
		up = it['id'].upper()
		it['new'] = bool(yr and listed(yr, up) and not any(listed(l, up) for l in base_layers))
		for slot, s in it['slots'].items():
			if str(s.get('source', '')).startswith('YRPARITY.INI '):
				s['new'] = True
		wanted = KIND_KEYS.get(it['kind'], [])
		for k, label in TYPE_KEYS.items():
			is_set = game.rules.section(up).get(k.upper()) is not None
			if is_set or k in wanted:
				it['slots']['k:' + k] = key_slot(up, k, label + ' (' + k + ')', 'sound')
				if not is_set:
					it['slots']['k:' + k]['optional'] = True
		if game.rules.section(up).get('VOICECOMMENT') is not None or it['kind'] == 'infantry':
			it['slots']['k:VoiceComment'] = key_slot(up, 'VoiceComment', 'Comment lines (VoiceComment)', 'sound')
			if game.rules.section(up).get('VOICECOMMENT') is None:
				it['slots']['k:VoiceComment']['optional'] = True
		it['new'] = it['new'] or any(s.get('new') for s in it['slots'].values())

	def add(key, kind, ident, name, slots, meta=None, new=False, words=''):
		item = OrderedDict(key='feature:' + key, kind=kind, id=ident, name=name, side='Features', owners=[], slots=slots,
			weapons=[], feature=True, new=bool(new or any(s.get('new') for s in slots.values())), meta=meta or [], words=words)
		game.items[item['key']] = item
		return item

	# ---- announcer lines (the loose Definitive lines: Speech\EVA and Speech\CABAL)
	lines, ext_names, missing = read_vox(sun)
	texts = speech_texts(sun)
	game.vox_rows = []
	game.vox_audio = {}
	miss_cabal = {m[0]: m[2] for m in missing if m[1] == 'true'}
	for l in lines:
		fname = l['id'] + '.wav'
		folder = ('announcer set ' if l['table'][:3] in ('00-', '01-') else 'mission speech ') + l['table'][:2]
		row = {'p': l['table'], 'f': folder, 'w': l['text'] or l['id'], 's': None}
		loose = [v for v in ('EVA', 'CABAL') if os.path.isfile(A.game_path(sun, os.path.join('Speech', v, fname)))]
		# The Definitive lines play from Speech\; the original lines from the speech archives the engine mounts per
		# side (EVA for GDI, CABAL for Nod). A line recorded for one voice only is silent for the other side.
		voices = loose or game.archives.speech_voices(l['table'])
		if voices:
			row['a'] = 1
			# The GDI side's archives hold some CABAL lines too, so the label names the side that hears the line.
			sides = ['GDI' if v == 'EVA' else 'Nod' for v in voices]
			row['f'] = '%s (%s)' % (folder, 'GDI and Nod' if len(sides) > 1 else sides[0] + ' side only')
			if loose:
				game.vox_audio[l['table']] = voices[0] + '/' + fname
			else:
				game.vox_audio[l['table']] = (voices[0], l['table'])
				row['s'] = game.archives.speech_seconds(voices[0], l['table'])
		game.vox_rows.append(row)
	for l in lines:
		if 'retired' in l['text'].lower():
			continue
		loose = l['extended'] and (not ext_names or l['id'] in ext_names)
		cab_only = l['id'] in miss_cabal
		if not loose and not cab_only:
			continue
		fname = l['id'] + '.wav'
		slots = OrderedDict()
		for slot, voice, label in (('announce', 'EVA', 'Announcer line, EVA voice'), ('announce_cabal', 'CABAL', 'Announcer line, CABAL voice')):
			if slot == 'announce' and cab_only and not loose:
				continue
			path = A.game_path(sun, os.path.join('Speech', voice, fname))
			slots[slot] = OrderedDict(current=['speech:%s/%s' % (voice, fname)] if os.path.isfile(path) else [],
				source='Speech\\%s\\%s%s' % (voice, fname, '' if os.path.isfile(path) else ' (no file: silent in this voice, caption only)'),
				label=label, accepts='wav', new=True)
		kind = eva_kind(l['id'])
		text = texts.get(l['id']) or l['text']
		meta = ['Engine line %s (vox.hh, table name %s)%s' % (l['id'], l['table'], '; speaks only on the Definitive ruleset' if l['definitive'] else '')]
		add(l['id'], kind, l['id'], title(l['id'][4:]) if l['id'].startswith('VOX_') else l['id'], slots, meta, new=True, words=text)

	# ---- superweapons
	for i in range(1, 100):
		sec = game.rules.section('SuperWeaponTypes').get(str(i))
		if sec is None:
			break
		kv = game.rules.section(sec)
		slots = OrderedDict()
		for k, label, accepts in SUPER_KEYS:
			slots['k:' + k] = key_slot(sec, k, label, accepts)
		spell = game.rules.names.get(sec.upper(), sec)
		add('SUPER_' + sec.upper(), 'super', spell, kv.get('NAME') or spell, slots,
			['[SuperWeaponTypes] entry %s; keys read by suprtype.cpp. The four Voice keys name announcer lines (the original recordings '
			 'play from the installed speech archives, the Definitive lines from Speech\\).' % sec])

	# ---- global rules features
	for ident, (kind, name, meta, keys) in GLOBAL.items():
		slots = OrderedDict()
		for section, k, label in keys:
			slots['k:' + k] = key_slot(section, k, '%s (%s)' % (label, k), 'sound', new_hint=(ident == 'GARRISON'))
		add(ident, kind, ident, name, slots, [meta], new=(ident == 'GARRISON'))

	# ---- animation sounds (art.ini, merged with YRPARITY.INI by the engine)
	art = None
	art_path = A.game_path(sun, 'art.ini')
	if os.path.isfile(art_path):
		art = A.Ini.load(art_path)
	if art:
		for sec in art.sections:
			kv = art.sections[sec]
			have = [(k, label) for k, label in ANIM_KEYS if k.upper() in kv]
			if not have:
				continue
			spell = art.names.get(sec, sec)
			slots = OrderedDict()
			for k, label in have:
				names = split_names(kv[k.upper()])
				slots['k:' + k] = OrderedDict(current=[game.stock_ref(n) for n in names], source='art.ini [%s] %s=%s' % (spell, k, kv[k.upper()]),
					label='%s (%s)' % (label, k), section=spell, key=k, list=False, accepts='sound', new=False)
			add('ANIM_' + re.sub(r'[^A-Za-z0-9_\-]', '_', sec), 'anim', spell, spell, slots,
				['art.ini section %s; read by animtype.cpp and vanimtype.cpp. Changes are written to YRPARITY.INI, which the engine merges over art.ini.' % spell])

	# ---- ambient profiles of SPATIAL.INI
	used = set()
	for sec in ('Units', 'Walkers', 'Infantry'):
		for v in game.spatial.section(sec).values():
			for f in v.split(','):
				f = f.strip().lower()
				if f and not re.match(r'^[\d.]*$', f):
					used.add(f)
	ground = re.compile(r'^(step|crawl|troop|tread|roll)_', re.I)
	for sec, kv in game.spatial.sections.items():
		if 'SAMPLE' not in kv:
			continue
		spell = game.spatial.names.get(sec, sec)
		low = spell.lower()
		if low in used or low.startswith(('eng_', 'shot_')):
			continue
		if low.startswith(('rain_', 'wind_', 'blizzard_', 'ion_', 'thunder_')):
			kind = 'amb_weather'
		elif low.startswith(('base_', 'collapse', 'harvester_', 'work_', 'surface_')):
			kind = 'amb_base'
		elif low.startswith(('env_', 'veinhole_')):
			kind = 'amb_env'
		elif ground.match(low):
			kind = 'amb_ground'
		else:
			kind = 'amb_other'
		names = split_names(kv['SAMPLE'])
		slot = OrderedDict(current=[game.sample_ref(n) for n in names], source='SPATIAL.INI [%s] Sample=%s' % (spell, kv['SAMPLE']),
			label='Ambient sample (SPATIAL.INI Sample=)', section=spell, key='Sample', accepts='sound', new=True, profile=spell)
		meta = ['SPATIAL.INI [%s]; the ambient layer (ambience.cpp, spatialaudio.cpp). One sample of the list is picked at random each time.' % spell]
		add('AMB_' + re.sub(r'[^A-Za-z0-9_\-]', '_', sec), kind, spell, spell.replace('_', ' '), OrderedDict(ambient=slot), meta, new=True)
