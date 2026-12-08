"""Prints the INI changes that assignments.json asks for, and makes them only with --write.

Run:  py -I apply_assignments.py [--in assignments.json] [--game-dir DIR] [--only KEY ...] [--write]

Without --write nothing is changed: the script lists, per item and slot, each INI line it would set or remove and
each sample it would copy. With --write it copies every INI file it touches to _history/ini/ beside this script
first, then edits the lines in place and copies the samples. Routes:

  Select, Move, Attack, Fear, Death  stock names -> YRPARITY.INI [TYPE] VoiceSelect= ... (the Definitive overlay)
                                     WAV files (Select, Move, Attack only) -> a voice set User_<TYPE> in CHATTER.INI,
                                     files copied to Chatter/User_<TYPE>/
  Voice sets                         -> a profile User_<TYPE> placed first in CHATTER.INI [Profiles]
  Engine / movement loop             -> a profile User_Eng_<TYPE> in SPATIAL.INI and the type's [Units],
                                        [Walkers] or [Infantry] line
  Structure select                   -> BUILDSEL.INI [Types]
  Fire                               -> SPATIAL.INI [WorldSwap] REPORT@Weapon= for each report of the weapon
  Rapid-fire loop                    -> SPATIAL.INI [WorldLoop] REPORT@Weapon=
  Rules sound keys (k:<Key> slots)   -> YRPARITY.INI [section] Key= (stock sound names, or announcer line names for the
                                        superweapon Voice keys)
  Ambient sample                     -> SPATIAL.INI [Profile] Sample=  (WAV files copied into Ambient/)
  Announcer line (EVA, CABAL)        -> Speech/EVA/<VOX_NAME>.wav or Speech/CABAL/<VOX_NAME>.wav (the old file is kept in
                                        _history/ini/speech/ before it is replaced)

SPATIAL.INI, CHATTER.INI and BUILDSEL.INI are written by generator scripts (gen_spatial_ini.py, build_chatter.py,
build_buildsel.py); a rerun of one of them drops these edits unless its table gets the same change.
"""

import argparse
import datetime
import os
import re
import shutil
import sys
from collections import OrderedDict

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
	sys.path.insert(0, HERE)
import assign_data as A  # noqa: E402

WORLD_DB = -15.0  # gen_spatial_ini.py
GENERATED = {'SPATIAL.INI': 'modernization/tools/audio/gen_spatial_ini.py (WORLD_SWAP, WORLD_LOOP, NAMED, INFANTRY, WALKERS)',
	'CHATTER.INI': 'modernization/tools/audio/build_chatter.py (from chatter/mapping.csv; it also deletes Chatter WAVs its mapping does not name)',
	'BUILDSEL.INI': 'modernization/tools/audio/build_buildsel.py'}


# ---------------------------------------------------------------------------- INI text editing

class IniText:
	"""Line-level editor that keeps every line it does not touch byte for byte."""

	def __init__(self, path):
		self.path = path
		with open(path, 'rb') as f:
			raw = f.read()
		self.text = raw.decode('latin-1')
		self.eol = '\r\n' if '\r\n' in self.text else '\n'
		self.lines = self.text.splitlines()
		self.final_eol = self.text.endswith(('\n', '\r'))

	def _section_range(self, section):
		start = None
		for i, line in enumerate(self.lines):
			m = re.match(r'^\s*\[([^\]]+)\]', line)
			if m:
				if start is not None:
					return start, i
				if m.group(1).strip().upper() == section.upper():
					start = i
		return (start, len(self.lines)) if start is not None else (None, None)

	def get(self, section, key):
		s, e = self._section_range(section)
		if s is None:
			return None
		val = None
		for line in self.lines[s + 1:e]:
			m = re.match(r'^\s*([^;=\[]+?)\s*=(.*)$', line)
			if m and m.group(1).upper() == key.upper():
				val = m.group(2).split(';', 1)[0].strip()
		return val

	def set(self, section, key, value):
		s, e = self._section_range(section)
		if s is None:
			if self.lines and self.lines[-1].strip():
				self.lines.append('')
			self.lines += ['[%s]' % section, '%s=%s' % (key, value)]
			return
		hit = None
		for i in range(s + 1, e):
			m = re.match(r'^\s*([^;=\[]+?)\s*=', self.lines[i])
			if m and m.group(1).upper() == key.upper():
				hit = i
		if hit is not None:
			self.lines[hit] = '%s=%s' % (key, value)
			return
		last = s
		for i in range(s + 1, e):
			if self.lines[i].strip():
				last = i
		self.lines.insert(last + 1, '%s=%s' % (key, value))

	def delete(self, section, key):
		s, e = self._section_range(section)
		if s is None:
			return
		for i in range(e - 1, s, -1):
			m = re.match(r'^\s*([^;=\[]+?)\s*=', self.lines[i])
			if m and m.group(1).upper() == key.upper():
				del self.lines[i]

	def keys(self, section):
		s, e = self._section_range(section)
		out = OrderedDict()
		if s is None:
			return out
		for line in self.lines[s + 1:e]:
			m = re.match(r'^\s*([^;=\[]+?)\s*=(.*)$', line)
			if m:
				out[m.group(1)] = m.group(2).split(';', 1)[0].strip()
		return out

	def replace_list_section(self, section, values):
		"""Rewrites a numbered list section (1=..., 2=...) with these values, keeping its comment lines."""
		s, e = self._section_range(section)
		body = ['%d=%s' % (i + 1, v) for i, v in enumerate(values)]
		if s is None:
			self.lines += ['', '[%s]' % section] + body
			return
		idx = [i for i in range(s + 1, e) if re.match(r'^\s*\d+\s*=', self.lines[i])]
		for i, line in zip(idx, body):
			self.lines[i] = line
		extra = body[len(idx):]
		if len(idx) > len(body):
			for i in reversed(idx[len(body):]):
				del self.lines[i]
		if extra:
			at = (idx[-1] + 1) if idx else s + 1
			self.lines[at:at] = extra

	def has_section(self, section):
		return self._section_range(section)[0] is not None

	def add_section(self, section, pairs, before=None):
		block = ['[%s]' % section] + ['%s=%s' % kv for kv in pairs] + ['']
		if before:
			s, _ = self._section_range(before)
			if s is not None:
				self.lines[s:s] = block
				return
		if self.lines and self.lines[-1].strip():
			self.lines.append('')
		self.lines += block

	def save(self):
		text = self.eol.join(self.lines) + (self.eol if self.final_eol else '')
		with open(self.path + '.tmp', 'wb') as f:
			f.write(text.encode('latin-1'))
		os.replace(self.path + '.tmp', self.path)


# ---------------------------------------------------------------------------- planning

class Plan:
	def __init__(self, sun, game):
		self.sun = sun
		self.game = game
		self.ops = []        # (file, op, section, key, value, why)
		self.copies = []     # (source path or ('stock', NAME), destination path)
		self.replaces = []   # (source path, destination path that exists and is replaced)
		self.notes = []      # (item key, text)
		self.files = OrderedDict()
		self.trims = A.load_trims()

	def ini(self, name):
		if name not in self.files:
			self.files[name] = IniText(A.game_path(self.sun, name))
		return self.files[name]

	def op(self, file, kind, section, key, value, why):
		ini = self.ini(file)
		old = ini.get(section, key)
		if kind == 'set' and old == value:
			return
		if kind == 'delete' and old is None:
			return
		shown = old
		if old is None and file == 'YRPARITY.INI':
			merged = self.game.rules.section(section).get(key.upper())
			shown = '(no line; merged rules have %s=%s)' % (key, merged) if merged is not None else None
		self.ops.append((file, kind, section, key, value, shown, why))
		if kind == 'set':
			ini.set(section, key, value)
		elif kind == 'delete':
			ini.delete(section, key)

	def note(self, key, text):
		self.notes.append((key, text))

	def source_path(self, ref):
		root, rel = A.ref_split(ref)
		if root == 'stock' or root == 'voiceset':
			return None
		return self.game.library.file_path(root, rel)

	def copy_into(self, ref, folder, prefix=''):
		"""Name (without extension) the sample has in folder after the copy; None when it cannot be copied."""
		root, rel = A.ref_split(ref)
		dest_dir = A.game_path(self.sun, folder)
		if root == 'stock':
			name = prefix + 'stock_' + rel.lower()
			pair = (('stock', rel), os.path.join(dest_dir, name + '.wav'))
			if pair not in self.copies and not os.path.isfile(pair[1]):
				self.copies.append(pair)
			return name
		src = self.source_path(ref)
		if not src or not src.lower().endswith('.wav'):
			return None
		base = os.path.splitext(os.path.basename(src))[0]
		dest = os.path.join(dest_dir, base + '.wav')
		if os.path.abspath(os.path.dirname(src)) == os.path.abspath(dest_dir):
			return base
		if os.path.isfile(dest) and os.path.getsize(dest) != os.path.getsize(src):
			base = prefix + root + '_' + base
			dest = os.path.join(dest_dir, base + '.wav')
		if (src, dest) not in self.copies and not os.path.isfile(dest):
			self.copies.append((src, dest))
		return base

	def spatial_name(self, ref, key):
		"""Sample name for SPATIAL.INI: an Ambient file, a stock sound by name, or a copy into Ambient."""
		root, rel = A.ref_split(ref)
		if root == 'stock':
			return rel
		if root == 'ambient' and '/' not in rel:
			return os.path.splitext(rel)[0]
		name = self.copy_into(ref, 'Ambient')
		if name is None:
			self.note(key, 'skipped %s: only WAV files can be copied into Ambient' % ref)
		return name

	def level(self, names, fallback):
		means = [self.trims[n.lower()] for n in names if n.lower() in self.trims]
		if not means:
			return fallback, False
		avg = sum(means) / len(means)
		return max(0.25, min(1.25, 10 ** ((WORLD_DB - avg) / 20.0))), True


def changed(game, key, slot, files):
	item = game.items.get(key)
	if not item or slot not in item['slots']:
		return item is not None and slot in A.SLOT_LABELS and bool(files)
	return list(files) != list(item['slots'][slot]['current'])


def plan_doc(doc, sun, game, only=None):
	p = Plan(sun, game)
	user_profiles = []   # (TYPE, VoiceSets value, copied keys)
	for key in sorted(doc.get('items', {})):
		if only and key not in only:
			continue
		it = doc['items'][key]
		item = game.items.get(key)
		slots = it.get('slots') or {}
		if not item:
			if slots:
				p.note(key, 'not in the current rules; skipped')
			continue
		kind = item['kind']
		tid = item['id']
		voice_lines = OrderedDict()
		sets_choice = None
		for slot, files in slots.items():
			if not changed(game, key, slot, files):
				continue
			where = '%s %s' % (key, slot)
			if slot in A.VOICE_SLOTS:
				rkey = A.VOICE_SLOTS[slot][1]
				stock = [A.ref_split(r)[1] for r in files if r.startswith('stock:')]
				other = [r for r in files if not r.startswith('stock:')]
				cur_stock = [A.ref_split(r)[1] for r in item['slots'].get(slot, {}).get('current', [])]
				if stock != cur_stock:
					if stock:
						p.op('YRPARITY.INI', 'set', tid, rkey, ','.join(stock), where)
					elif not other:
						p.op('YRPARITY.INI', 'set', tid, rkey, '<none>', where + ' (silence)')
				if other:
					if slot in A.CHATTER_EVENT:
						voice_lines[A.CHATTER_EVENT[slot]] = other
						if not stock and cur_stock:
							p.note(key, '%s: the original %s lines stay in the rules; the voice set User_%s gets OriginalShare=0 so they are not heard' % (slot, rkey, tid))
					else:
						p.note(key, '%s: %d WAV file(s) skipped: %s takes only stock sound names, and nothing else plays this event' % (slot, len(other), rkey))
			elif slot == 'voicesets':
				sets_choice = [A.ref_split(r)[1] for r in files if r.startswith('voiceset:')]
				if len(sets_choice) != len(files):
					p.note(key, 'voice sets: only voice set entries count here; other files skipped')
			elif slot == 'engine':
				plan_engine(p, item, files, where)
			elif slot == 'bselect':
				plan_bselect(p, item, files, where)
			elif slot == 'fire':
				plan_fire(p, item, files, where)
			elif slot == 'loop':
				plan_loop(p, item, files, where)
			elif slot.startswith('k:'):
				plan_key(p, item, slot, files, where)
			elif slot == 'ambient':
				plan_ambient(p, item, files, where)
			elif slot in ('announce', 'announce_cabal'):
				plan_announce(p, item, slot, files, where)
		if voice_lines or sets_choice is not None:
			plan_voices(p, item, voice_lines, sets_choice, slots)
	excl = A.excluded_clip_set(doc)
	if excl:
		plan_excluded_clips(p, doc.get('excluded_clips') or {}, excl, only=only)
	if any(o[0] == 'YRPARITY.INI' for o in p.ops):
		p.note('*', 'YRPARITY.INI voice lists are rules data: every player in a multiplayer game needs the same file')
	for f in p.files:
		if f in GENERATED and any(o[0] == f for o in p.ops):
			p.note('*', '%s is generated by %s; a rerun drops these edits unless the same change goes into that table' % (f, GENERATED[f]))
	return p


def plan_excluded_clips(p, raw_excl, excl, only=None):
	"""Removes excluded clips from CHATTER.INI voice-set sections and conversations using them."""
	chatter_path = A.game_path(p.sun, 'CHATTER.INI')
	if not os.path.isfile(chatter_path):
		p.note('*', 'excluded_clips: CHATTER.INI not found; skipped')
		return
	chat = p.ini('CHATTER.INI')
	listed = list(chat.keys('VoiceSets').values())
	by_upper = {v.upper(): v for v in listed}
	raw_names = {k.strip().upper(): k.strip() for k in raw_excl if isinstance(k, str) and k.strip()}
	for vs_up in sorted(excl):
		stems = excl[vs_up]
		vs_name = by_upper.get(vs_up)
		if vs_name is None:
			disp = raw_names.get(vs_up, vs_up)
			if chat.has_section(disp):
				vs_name = disp
			else:
				p.note('voiceset:' + disp, 'voice set is not in CHATTER.INI [VoiceSets]; excluded clips skipped')
				continue
		if only and vs_name not in only and ('voiceset:' + vs_name) not in only:
			continue
		for k, v in list(chat.keys(vs_name).items()):
			base = k.split('.', 1)[0].upper()
			if base not in A.CHATTER_EVENT_NAMES:
				continue
			if base == 'IDLE' and v.strip().lower() in ('yes', 'no', 'true', 'false'):
				continue
			tokens = [t.strip() for t in v.split(',') if t.strip()]
			kept = []
			removed = []
			for tok in tokens:
				sample = tok.split(':', 1)[0].strip()
				if A.clip_stem(sample) in stems:
					removed.append(sample)
				else:
					kept.append(tok)
			if not removed:
				continue
			why = 'exclude %s from %s' % (', '.join(removed), vs_name)
			if kept:
				p.op('CHATTER.INI', 'set', vs_name, k, ','.join(kept), why)
			else:
				p.op('CHATTER.INI', 'delete', vs_name, k, None, why + ' (no clips left)')
	if not only and chat.has_section('Conversations'):
		convs = list(chat.keys('Conversations').values())
		kept_convs = []
		dropped_convs = []
		for conv in convs:
			sec = chat.keys(conv)
			hit = False
			for k, v in sec.items():
				if re.match(r'^Turn\d+$', k, re.I):
					parts = [x.strip() for x in v.split(',')]
					if len(parts) >= 2 and A.is_clip_excluded(excl, parts[0], parts[1]):
						hit = True
						break
			if hit:
				dropped_convs.append(conv)
			else:
				kept_convs.append(conv)
		if dropped_convs:
			p.ops.append(('CHATTER.INI', 'list', 'Conversations', None,
				'remove %s (uses excluded clip%s)' % (', '.join(dropped_convs), '' if len(dropped_convs) == 1 else 's'),
				None, 'excluded_clips'))
			chat.replace_list_section('Conversations', kept_convs)


def plan_side_sets(p, item, sets, profs):
	"""Checks a voice sets pick against the faction rule (a GDI or Nod voice only on that side's units). True when
	the pick was dealt with here: written to the type's per-side profiles, or held with a note and nothing written."""
	g = p.game
	key = item['key']
	tid = item['id'].upper()
	missing = [s for s, _ in sets if s not in g.voicesets]
	if missing:
		p.note(key, 'HELD, voice sets: %s is not in CHATTER.INI [VoiceSets]; nothing written for this pick' % ', '.join(missing))
		return True
	side = lambda s: (g.voicesets[s]['side'] or '').strip().upper()
	unit = item['side']
	by_side = OrderedDict(profs)
	if unit in ('GDI', 'Nod') and set(by_side) != {'GDI', 'NOD'}:
		wrong = [s for s, _ in sets if side(s) in ('GDI', 'NOD') and side(s) != unit.upper()]
		if wrong:
			p.note(key, 'HELD, voice sets cross sides: %s on a %s unit; nothing written for this pick' % (', '.join(wrong), unit))
		return bool(wrong)
	if (unit != 'GDI and Nod' and set(by_side) != {'GDI', 'NOD'}) or not [s for s, _ in sets if side(s) in ('GDI', 'NOD')]:
		return False
	why = None
	if set(by_side) != {'GDI', 'NOD'}:
		why = 'the type has no profile per side (%s@GDI, %s@Nod)' % (tid, tid)
	elif [s for s, _ in sets if side(s) not in ('GDI', 'NOD')]:
		why = 'a set of neither side is in the list'
	else:
		for sd in ('GDI', 'NOD'):
			if g.profiles[by_side[sd]]['units'] != [(tid, sd)]:
				why = 'profile %s also serves other types' % by_side[sd]
			elif not [s for s, _ in sets if side(s) == sd]:
				why = 'no %s set is picked, which would leave that side without a voice set' % sd
	if why:
		p.note(key, 'HELD, voice sets mix GDI and Nod on a unit both sides build and cannot be split per side: %s; nothing written for this pick' % why)
		return True
	for sd in ('GDI', 'NOD'):
		value = ','.join('%s:%d' % (s, w) for s, w in sets if side(s) == sd)
		p.op('CHATTER.INI', 'set', by_side[sd], 'VoiceSets', value, '%s voice sets, %s side' % (key, sd))
	return True


def plan_voices(p, item, voice_lines, sets_choice, slots):
	g = p.game
	tid = item['id']
	key = item['key']
	profs = g.chatter_profiles(tid)
	base_prof = profs[0][1] if profs else None
	if sets_choice is not None:
		counts = OrderedDict()
		for s in sets_choice:
			counts[s] = counts.get(s, 0) + 1
		if plan_side_sets(p, item, list(counts.items()), profs):
			if voice_lines:
				p.note(key, 'the voice line files of this item were not written either')
			return
	if len({pr for _, pr in profs}) > 1:
		p.note(key, 'per-side profiles (%s) are replaced by one profile User_%s for both sides' % (', '.join('%s@%s' % (pr, s) for s, pr in profs), tid))
	if sets_choice is not None:
		counts = OrderedDict()
		for s in sets_choice:
			counts[s] = counts.get(s, 0) + 1
		sets = list(counts.items())
	else:
		sets = list(g.profiles[base_prof]['sets']) if base_prof else []
	for s, _ in sets:
		if s not in g.voicesets:
			p.note(key, 'voice set %s is not in CHATTER.INI [VoiceSets]' % s)
	extra = OrderedDict()
	if voice_lines:
		vs = 'User_' + tid
		folder = os.path.join(g.sample_folder, vs)
		events = OrderedDict()
		for ev in ('Select', 'Move', 'Attack'):
			refs = voice_lines.get(ev)
			if refs is None:
				slot = {'Select': 'select', 'Move': 'move', 'Attack': 'attack'}[ev]
				refs = item['slots'].get(slot, {}).get('current', [])
				if refs:
					p.note(key, '%s lines of User_%s are its current stock lines, decoded to WAV, so the set passes the engine\'s select, move and attack check' % (ev, tid))
			names = []
			for r in refs:
				n = p.copy_into(r, folder)
				if n is None:
					p.note(key, 'skipped %s: not a WAV file' % r)
				elif n not in names:
					names.append(n)
			if names:
				events[ev] = ','.join(names)
		sec = ([('Side', item['side'])] if item['side'] in ('GDI', 'Nod') else []) + [('Level', '1.0')] + list(events.items())
		chat = p.ini('CHATTER.INI')
		if not chat.has_section(vs):
			p.ops.append(('CHATTER.INI', 'section', vs, None, '; '.join('%s=%s' % kv for kv in sec), None, key + ' voice lines'))
			chat.add_section(vs, sec)
		else:
			for k, v in sec:
				p.op('CHATTER.INI', 'set', vs, k, v, key + ' voice lines')
		lst = list(chat.keys('VoiceSets').values())
		if vs not in lst:
			p.ops.append(('CHATTER.INI', 'list', 'VoiceSets', None, 'append ' + vs, None, key))
			chat.replace_list_section('VoiceSets', lst + [vs])
		total = sum(w for _, w in sets) or 1
		sets = [(s, w) for s, w in sets if s != vs] + [(vs, total)]
		extra['OriginalShare'] = '0' if any(not [r for r in slots.get(sl, []) if r.startswith('stock:')]
			for sl, ev in A.CHATTER_EVENT.items() if ev in voice_lines) else None
	chat = p.ini('CHATTER.INI')
	prof = 'User_' + tid
	pairs = [('Units', tid), ('VoiceSets', ','.join('%s:%d' % (s, w) for s, w in sets))]
	if base_prof:
		for k, v in g.chatter.section(base_prof).items():
			name = g.chatter.keynames.get((base_prof.upper(), k), k)
			if name not in ('Units', 'VoiceSets'):
				pairs.append((name, v))
	if extra.get('OriginalShare') is not None:
		pairs = [kv for kv in pairs if kv[0] != 'OriginalShare'] + [('OriginalShare', extra['OriginalShare'])]
	if chat.has_section(prof):
		for k, v in pairs:
			p.op('CHATTER.INI', 'set', prof, k, v, key + ' voice sets')
	else:
		p.ops.append(('CHATTER.INI', 'section', prof, None, '; '.join('%s=%s' % kv for kv in pairs), None, key + ' voice sets'))
		chat.add_section(prof, pairs)
	lst = list(chat.keys('Profiles').values())
	idx = lst.index(prof) if prof in lst else -1
	shadowed = idx < 0 or any(
		tid.upper() in {u.partition('@')[0].strip().upper() for u in A.split_list(chat.get(earlier, 'Units'))}
		for earlier in lst[:idx]
	)
	if shadowed:
		p.ops.append(('CHATTER.INI', 'list', 'Profiles', None, 'put %s first' % prof, None, key + ' (the first profile naming a type serves it)'))
		chat.replace_list_section('Profiles', [prof] + [x for x in lst if x != prof])


def plan_engine(p, item, files, where):
	g = p.game
	tid = item['id']
	sec, fields = g.engine_entry(tid)
	names = [n for n in (p.spatial_name(r, item['key']) for r in files) if n]
	if not names:
		if sec:
			p.op('SPATIAL.INI', 'delete', sec, tid, None, where + ' (no engine or step sound)')
		return
	prof = 'User_Eng_' + tid
	if sec is None:
		sec = 'Infantry' if item['kind'] == 'infantry' else 'Units'
		fields = [prof, '1.00', '1.00'] if sec == 'Infantry' else [prof, '', '', '1.00', 'H' if item['kind'] == 'aircraft' else 'T', '']
		base = 'Step_Cyborg' if sec == 'Infantry' else 'Eng_truck_idle'
	else:
		base = fields[0] or ('Step_Cyborg' if sec != 'Units' else 'Eng_truck_idle')
		fields = [prof] + fields[1:]
	sp = p.ini('SPATIAL.INI')
	pairs = [('Sample', ','.join(names))]
	for k, v in g.spatial.section(base).items():
		name = g.spatial.keynames.get((base.upper(), k), k)
		if name != 'Sample':
			pairs.append((name, v))
	if sp.has_section(prof):
		for k, v in pairs:
			p.op('SPATIAL.INI', 'set', prof, k, v, where)
	else:
		p.ops.append(('SPATIAL.INI', 'section', prof, None, '; '.join('%s=%s' % kv for kv in pairs) + ' (copied from %s)' % base, None, where))
		sp.add_section(prof, pairs)
		lst = list(sp.keys('Profiles').values())
		if prof not in lst:
			p.ops.append(('SPATIAL.INI', 'list', 'Profiles', None, 'append ' + prof, None, where))
			sp.replace_list_section('Profiles', lst + [prof])
			if len(lst) + 1 > 256:
				p.note(item['key'], 'SPATIAL.INI would hold more than 256 profiles, the engine limit')
	p.op('SPATIAL.INI', 'set', sec, tid, ','.join(fields), where)
	p.note(item['key'], 'engine: Volume and the other keys are copied from %s, not levelled for the new samples' % base)


def plan_bselect(p, item, files, where):
	tid = item['id']
	if not files:
		p.op('BUILDSEL.INI', 'set', 'Types', tid, 'none', where)
		return
	if len(files) > 1:
		p.note(item['key'], 'structure select plays one sample; the first one is used')
	ref = files[0]
	root, rel = A.ref_split(ref)
	if root == 'buildingsounds' and '/' not in rel:
		name = os.path.splitext(rel)[0]
	else:
		name = p.copy_into(ref, p.game.buildsel.get('General', 'SampleFolder', 'BuildingSounds') or 'BuildingSounds', 'bs_')
		if name is None:
			p.note(item['key'], 'skipped %s: not a WAV file' % ref)
			return
		cur = p.ini('BUILDSEL.INI').get('Types', tid)
		if cur and cur.split(':', 1)[0].strip().lower() == name.lower() and ':' in cur:
			return
		p.note(item['key'], 'structure select: %s is not levelled like the bs_ samples (RMS -26 dBFS, build_buildsel.py); add :level if it is too loud' % name)
	cur = p.ini('BUILDSEL.INI').get('Types', tid)
	if cur and cur.split(':', 1)[0].strip().lower() == name.lower() and ':' in cur:
		return
	p.op('BUILDSEL.INI', 'set', 'Types', tid, name, where)


def plan_fire(p, item, files, where):
	g = p.game
	reports = item['reports']
	if not reports:
		p.note(item['key'], 'fire: the weapon has no Report=, so no sound can be swapped')
		return
	names = [n for n in (p.spatial_name(r, item['key']) for r in files) if n]
	for r in reports:
		key = '%s@%s' % (r, item['name'])
		plain = g.spatial.section('WorldSwap').get(r.upper())
		if not names:
			p.op('SPATIAL.INI', 'set', 'WorldSwap', key, '0.01,' + r, where + ' (no sound: a stock report at 0.01)')
			p.note(item['key'], 'fire: an empty list keeps the shot audible at 0.01 of its level; [WorldSwap] has no silent entry')
			continue
		if names == [r] and plain is None:
			p.op('SPATIAL.INI', 'delete', 'WorldSwap', key, None, where + ' (back to the stock report)')
			continue
		old = g.spatial.section('WorldSwap').get(key.upper()) or plain
		fallback = float(old.split(',')[0]) if old and re.match(r'^[\d.]+', old) else 0.6
		lvl, measured = p.level(names, fallback)
		if not measured:
			p.note(item['key'], 'fire: level %.2f kept, not measured (no trims.tsv row for %s)' % (lvl, ', '.join(names)))
		p.op('SPATIAL.INI', 'set', 'WorldSwap', key, '%.2f,%s' % (lvl, ','.join(names)), where)


def plan_loop(p, item, files, where):
	g = p.game
	for r in item['reports']:
		key = '%s@%s' % (r, item['name'])
		cur_key, fields = g.loop_entry(r, item['name'])
		if not files:
			if cur_key and cur_key.upper() == key.upper():
				p.op('SPATIAL.INI', 'delete', 'WorldLoop', key, None, where + ' (a report per shot)')
			elif cur_key:
				p.note(item['key'], 'loop: the plain %s entry serves every weapon with that report; remove it in gen_spatial_ini.py' % cur_key)
			continue
		name = p.spatial_name(files[0], item['key'])
		if not name:
			continue
		if len(files) > 1:
			p.note(item['key'], 'loop: one loop sample per entry; the first is used')
		frames = fields[2] if fields and len(fields) > 2 and fields[2] else '10'
		lvl, measured = p.level([name], float(fields[0]) / 0.7 if fields and re.match(r'^[\d.]+$', fields[0]) else 0.6)
		value = '%.2f,%s,%s' % (lvl * 0.7, name, frames)
		if fields and len(fields) > 4:
			value += ',' + ','.join(fields[3:5])
		if not measured:
			p.note(item['key'], 'loop: level not measured for %s' % name)
		p.op('SPATIAL.INI', 'set', 'WorldLoop', key, value, where)
		try:
			if fields is None and int(item.get('rof') or 0) > int(frames):
				p.note(item['key'], 'loop: ROF %s is above %s frames, so the loop never starts' % (item['rof'], frames))
		except ValueError:
			pass


def plan_key(p, item, slot, files, where):
	"""One rules key that takes names: stock sound names, or announcer line names for a Voice key."""
	info = item['slots'].get(slot)
	if not info:
		p.note(item['key'], '%s: this item has no such key in the current rules; skipped' % slot)
		return
	want = 'vox' if info.get('accepts') == 'vox' else 'stock'
	names = [A.ref_split(r)[1] for r in files if r.startswith(want + ':')]
	other = [r for r in files if not r.startswith(want + ':')]
	if other:
		p.note(item['key'], '%s: %d entr%s skipped (%s): %s takes only %s' % (info['key'], len(other), 'y' if len(other) == 1 else 'ies',
			', '.join(other[:3]), info['key'],
			'announcer line names' if want == 'vox' else 'stock sound names; a WAV needs a [WorldSwap] entry for the stock sound it replaces'))
	if info.get('list'):
		value = ','.join(names)
	else:
		value = names[0] if names else ''
		if len(names) > 1:
			p.note(item['key'], '%s takes one name; the first (%s) is used' % (info['key'], names[0]))
	if not value:
		if other:
			return
		value = '<none>'
		where += ' (silence)'
	p.op('YRPARITY.INI', 'set', info['section'], info['key'], value, where)


def plan_ambient(p, item, files, where):
	info = item['slots']['ambient']
	names = [n for n in (p.spatial_name(r, item['key']) for r in files) if n]
	if not names:
		p.note(item['key'], 'ambient: an empty Sample= would leave the profile without a sample; not written (turn the layer off in Audio options)')
		return
	p.op('SPATIAL.INI', 'set', info['profile'], 'Sample', ','.join(names), where)
	p.note(item['key'], 'ambient: Volume and the other keys of [%s] are not re-levelled for new samples' % info['profile'])


def plan_announce(p, item, slot, files, where):
	voice = 'EVA' if slot == 'announce' else 'CABAL'
	if not files:
		p.note(item['key'], '%s: no file chosen; to silence the line, delete Speech/%s/%s.wav by hand' % (slot, voice, item['id']))
		return
	if len(files) > 1:
		p.note(item['key'], '%s: one file per line; the first is used' % slot)
	src = p.source_path(files[0])
	if not src or not src.lower().endswith('.wav'):
		p.note(item['key'], '%s: %s is not a WAV file the tool can copy; skipped' % (slot, files[0]))
		return
	dst = A.game_path(p.sun, os.path.join('Speech', voice, item['id'] + '.wav'))
	if os.path.abspath(src) == os.path.abspath(dst):
		return
	(p.replaces if os.path.isfile(dst) else p.copies).append((src, dst))
	p.note(item['key'], '%s: Speech/%s/%s.wav must be mono 16-bit PCM and under 2.85 s (the engine buffer); the tool does not convert or check it' % (slot, voice, item['id']))


def export_text(doc, sun, game, stamp=None):
	"""The proposed change as an INI fragment: the lines to set, grouped by file and section, with the copies and notes as comments."""
	p = plan_doc(doc, sun, game)
	stamp = stamp or datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S')
	out = ['; Sound assignment export, %s' % stamp,
		'; Proposed INI changes from the saved assignments file. Nothing here has been applied: paste the lines in by hand, or run',
		'; apply_assignments.py --write, which makes the same changes and backs the files up first.',
		'; A ";   was:" line under a setting shows the value it replaces.', '']
	if not p.ops and not p.copies and not p.replaces:
		out.append('; No change: every saved slot matches what the game plays now.')
	for f in OrderedDict((o[0], 1) for o in p.ops):
		out.append('')
		out.append('; ' + '=' * 70)
		out.append('; %s' % f)
		if f in GENERATED:
			out.append('; (generated by %s; the same change belongs in its table)' % GENERATED[f])
		cur = None
		for (file, kind, section, key, value, old, why) in [o for o in p.ops if o[0] == f]:
			if kind in ('set', 'delete'):
				if cur != section:
					out.append('')
					out.append('[%s]' % section)
					cur = section
			if kind == 'set':
				out.append('%s=%s' % (key, value))
				out.append(';   was: %s   (%s)' % (old if old is not None else '(no line)', why))
			elif kind == 'delete':
				out.append('; remove: %s=%s   (%s)' % (key, old, why))
			elif kind == 'section':
				out.append('')
				out.append('; new section [%s]: %s   (%s)' % (section, value, why))
				cur = None
			elif kind == 'list':
				out.append('; [%s] %s   (%s)' % (section, value, why))
	if p.copies or p.replaces:
		out.append('')
		out.append('; ' + '=' * 70)
		out.append('; files to copy')
		for src, dst in p.copies:
			out.append('; %s -> %s' % ('stock %s (decoded from the archives)' % src[1] if isinstance(src, tuple) else src, dst))
		for src, dst in p.replaces:
			out.append('; %s -> %s   (replaces the file there)' % (src, dst))
	if p.notes:
		out.append('')
		out.append('; ' + '=' * 70)
		out.append('; notes')
		for k, t in p.notes:
			out.append('; %s: %s' % (k, t))
	return '\n'.join(out) + '\n'


def plan_text(doc, sun, game, only=None):
	p = plan_doc(doc, sun, game, only)
	out = []
	if not p.ops and not p.copies and not p.replaces:
		out.append('No INI change: every saved slot matches what the game plays now.')
	for f in OrderedDict((o[0], 1) for o in p.ops):
		out.append('== %s (%s)' % (f, p.ini(f).path))
		for (file, kind, section, key, value, old, why) in [o for o in p.ops if o[0] == f]:
			if kind == 'set':
				out.append('  [%s] %s=%s' % (section, key, value))
				out.append('      was: %s    (%s)' % (old if old is not None else '(no line)', why))
			elif kind == 'delete':
				out.append('  [%s] remove %s=%s    (%s)' % (section, key, old, why))
			elif kind == 'section':
				out.append('  new section [%s]: %s    (%s)' % (section, value, why))
			elif kind == 'list':
				out.append('  [%s] %s    (%s)' % (section, value, why))
	if p.replaces:
		out.append('== files replaced (with --write the old file is kept in _history/ini/speech/)')
		for src, dst in p.replaces:
			out.append('  %s -> %s' % (src, dst))
	if p.copies:
		out.append('== copies')
		for src, dst in p.copies:
			s = 'stock %s (decoded from the archives)' % src[1] if isinstance(src, tuple) else src
			out.append('  %s -> %s' % (s, dst))
	if p.notes:
		out.append('== notes')
		for k, t in p.notes:
			out.append('  %s: %s' % (k, t))
	return '\n'.join(out)


def _copy_wav_or_file(src, dst):
	if src.lower().endswith('.wav'):
		info = A.wav_info(src)
		if info and info[0] == 0x11:
			pcm = A.decode_ima_wav(src)
			if pcm:
				with open(dst, 'wb') as f:
					f.write(pcm)
				return
	shutil.copy2(src, dst)


def write_plan(p, history_dir):
	stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
	os.makedirs(history_dir, exist_ok=True)
	for name, ini in p.files.items():
		if not any(o[0] == name for o in p.ops):
			continue
		shutil.copy2(ini.path, os.path.join(history_dir, '%s.%s' % (name, stamp)))
	for src, dst in p.copies:
		os.makedirs(os.path.dirname(dst), exist_ok=True)
		if isinstance(src, tuple):
			wav = p.game.archives.aud_wav(src[1])
			if wav is None:
				print('could not decode stock %s; not copied' % src[1])
				continue
			with open(dst, 'wb') as f:
				f.write(wav)
		elif not os.path.isfile(dst):
			_copy_wav_or_file(src, dst)
	for src, dst in p.replaces:
		keep = os.path.join(history_dir, 'speech', stamp, A.data_rel(dst, p.sun))
		os.makedirs(os.path.dirname(keep), exist_ok=True)
		shutil.copy2(dst, keep)
		_copy_wav_or_file(src, dst)
		print('replaced ' + dst)
	for name, ini in p.files.items():
		if any(o[0] == name for o in p.ops):
			ini.save()
			print('wrote ' + ini.path)
	packed = [d for d in [ini.path for name, ini in p.files.items() if any(o[0] == name for o in p.ops)]
		+ [dst for src, dst in p.copies + p.replaces] if A.is_packed(d) and os.path.exists(d)]
	if packed:
		print()
		print('%d of these files are the source of packed archives (%s). The game reads them after the archives are rebuilt with'
			' modernization/tools/mix/pack_game_data.ps1 and installed in the game folder.' % (len(packed), A.DATA_SRC))


def main():
	ap = argparse.ArgumentParser(description='Show (or with --write make) the INI changes assignments.json asks for.')
	ap.add_argument('--in', dest='src', default=os.path.join(HERE, 'assignments.json'))
	ap.add_argument('--game-dir', default=A.SUN)
	ap.add_argument('--data-src', default=A.DATA_SRC, help='editable source of the packed game data (default <dev>/game-src)')
	ap.add_argument('--only', nargs='*', help='item keys to apply, e.g. type:E1 weapon:MINIGUN')
	ap.add_argument('--write', action='store_true', help='make the changes (backups go to _history/ini/)')
	a = ap.parse_args()
	import json
	with open(a.src, encoding='utf-8') as f:
		doc = json.load(f)
	errors = A.check_doc(doc)
	if errors:
		raise SystemExit('assignments file has errors:\n' + '\n'.join(errors))
	sun = os.path.abspath(a.game_dir)
	A.set_data_src(a.data_src)
	archives = A.Archives(sun)
	game = A.GameData(sun, archives).load(A.Library(sun, archives, os.path.join(HERE, '_cache')), doc.get('excluded_clips'))
	only = set(a.only) if a.only else None
	print(plan_text(doc, sun, game, only))
	if a.write:
		p = plan_doc(doc, sun, game, only)
		write_plan(p, os.path.join(HERE, '_history', 'ini'))
	else:
		print('\nNothing was changed. Run with --write to make these changes.')


if __name__ == '__main__':
	main()
