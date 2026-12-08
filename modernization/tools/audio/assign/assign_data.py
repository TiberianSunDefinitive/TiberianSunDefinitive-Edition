"""Reads what the game plays today for every unit, structure and weapon of the Definitive rules, and the sound
libraries on disk. Shared by assign_sounds.py (the browser tool) and apply_assignments.py. Read only: nothing here
writes a game file.

Rules: rules.ini, then firestrm.ini, then YRPARITY.INI (the Definitive stack, as chatter_assign_check.py merges it).
Sound list: SOUND.INI from TIBSUN.MIX/LOCAL.MIX and SOUND01.INI from expand01.mix, or a loose copy in the game folder.
Stock sounds: <NAME>.AUD in TIBSUN.MIX/SOUNDS.MIX and expand01.mix/SOUNDS01.MIX, decoded with extract_ts_voices.py.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import MEDIA as _SUN_MEDIA, GAME as _SUN_GAME, DEV as _SUN_DEV, WORK as _SUN_WORK, DIST as _SUN_DIST
except ImportError:
    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")
    _SUN_GAME = _sun_os.environ.get("SUN_GAME_DIR", "C:/Westwood/SUN")
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN-dev")
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN-work")
    _SUN_DIST = _sun_os.environ.get("SUN_DIST_DIR", "C:/Westwood/SUN-dist")

import array
import csv
import io
import json
import os
import re
import struct
import sys
import threading
import wave
from collections import OrderedDict

HERE = os.path.dirname(os.path.abspath(__file__))
# The folders come from modernization/paths.json (tools/sunpaths.py): the game folder holds the archives and the loose
# files, game-src holds the editable source of the packed data, the modernization folder and Reference are elsewhere.
SUN = os.path.normpath(_SUN_GAME)
MOD = os.path.normpath(_sun_d)
DEV = os.path.normpath(_SUN_DEV)
REFERENCE = os.path.normpath(os.path.join(_SUN_WORK, 'Reference'))
DATA_SRC = os.path.normpath(os.path.join(_SUN_DEV, 'game-src'))
DIST = os.path.normpath(_SUN_DIST)
# game-src folder per archive, in the engine's mount order (SUNFIRST ahead of PATCH, then the EXPAND archives).
DATA_ARCHIVES = ('SUNFIRST', 'EXPAND99', 'EXPAND98', 'EXPAND97', 'PCACHE')
AUDIO_TOOLS = os.path.normpath(os.path.join(HERE, '..'))
MIXREAD_DIR = os.path.join(MOD, 'snapshots', 'pre-buildanim2', 'tools')
EXTRACTED_INI = os.path.join(MOD, 'tools', 'mix', 'ini')
TRIMS = os.path.join(MOD, 'audio_library', 'renegade', 'trims.tsv')
ACOUSTIC_DIR = os.path.join(MOD, 'audio_library', 'renegade', 'acoustic_profiles')
ACOUSTIC_CSV = os.path.join(ACOUSTIC_DIR, 'clip_acoustic_profiles.csv')
ACOUSTIC_CLUSTERS = os.path.join(ACOUSTIC_DIR, 'voice_clusters.json')


def set_data_src(path):
	"""Reads (and writes) the packed data's source from another folder laid out like game-src; used for testing."""
	global DATA_SRC
	DATA_SRC = os.path.abspath(path)


def packed_path(rel):
	"""The game-src copy of a packed game file or folder (relative path as the engine names it), or None."""
	for arch in DATA_ARCHIVES:
		p = os.path.join(DATA_SRC, arch, rel)
		if os.path.exists(p):
			return p
	return None


def game_path(sun, rel):
	"""A game file or folder the way the engine finds it: a loose copy in the game folder wins, else the editable
	source of the archive member under game-src. A name found in neither place resolves to the game folder."""
	loose = os.path.join(sun, rel)
	if os.path.exists(loose):
		return loose
	found = packed_path(rel)
	if found:
		return found
	# A new file goes beside its siblings: under the nearest folder that exists, loose or packed.
	parts = re.split(r'[\\/]+', rel)
	for cut in range(len(parts) - 1, 0, -1):
		parent = os.path.join(*parts[:cut])
		if os.path.isdir(os.path.join(sun, parent)):
			return loose
		packed = packed_path(parent)
		if packed:
			return os.path.join(packed, *parts[cut:])
	return loose


def is_packed(path):
	"""True for a path under game-src (a file the game reads only from a rebuilt archive)."""
	try:
		return os.path.commonpath([os.path.abspath(path), DATA_SRC]) == DATA_SRC
	except ValueError:
		return False


def data_rel(path, sun):
	"""The path as the engine names it: relative to the archive folder under game-src, or to the game folder."""
	if is_packed(path):
		rel = os.path.relpath(os.path.abspath(path), DATA_SRC)
		return rel.split(os.sep, 1)[1] if os.sep in rel else rel
	return os.path.relpath(os.path.abspath(path), sun)


def stale_loose(sun, names):
	"""Names that are both loose in the game folder and in game-src: the loose copy hides the packed one."""
	return [n for n in names if os.path.exists(os.path.join(sun, n)) and packed_path(n)]
for _p in (AUDIO_TOOLS, MIXREAD_DIR):
	if _p not in sys.path:
		sys.path.insert(0, _p)

RULES_FILES = ['rules.ini', 'firestrm.ini', 'YRPARITY.INI', 'HTOL.INI']
TYPE_LISTS = [('InfantryTypes', 'infantry'), ('VehicleTypes', 'vehicle'), ('AircraftTypes', 'aircraft'), ('BuildingTypes', 'building')]
WEAPON_KEYS = ['Primary', 'Secondary', 'Elite', 'EliteSecondary', 'OccupyWeapon', 'EliteOccupyWeapon', 'DeathWeapon']

# slot id -> (label, rules key or None)
VOICE_SLOTS = OrderedDict([
	('select', ('Select', 'VoiceSelect')),
	('move', ('Move', 'VoiceMove')),
	('attack', ('Attack', 'VoiceAttack')),
	('fear', ('Fear (hurt)', 'VoiceFeedback')),
	('death', ('Death', 'VoiceDie')),
])
SLOT_LABELS = OrderedDict([
	('select', 'Select'), ('move', 'Move'), ('attack', 'Attack'), ('fear', 'Fear (hurt)'), ('death', 'Death'),
	('voicesets', 'Voice sets (CHATTER.INI)'), ('engine', 'Engine / movement loop'), ('bselect', 'Structure select'),
	('fire', 'Fire (report heard)'), ('loop', 'Rapid-fire loop'),
	('ambient', 'Ambient sample (SPATIAL.INI Sample=)'),
	('announce', 'Announcer line, EVA voice'), ('announce_cabal', 'Announcer line, CABAL voice'),
])
KEY_SLOT_RE = re.compile(r'^k:[A-Za-z0-9_]{1,40}$')   # one rules key that takes sound names; the item says which
CHATTER_EVENT = {'select': 'Select', 'move': 'Move', 'attack': 'Attack'}
CHATTER_EVENT_NAMES = frozenset({
	'SELECT', 'SELECTALERT', 'SELECTCOMBAT', 'PRODUCED', 'MOVE', 'GROUPMOVE', 'ATTACK', 'GROUPATTACK',
	'ESCORT', 'GARRISON', 'CAPTURE', 'ENEMYSPOTTED', 'FIGHTING', 'UNDERFIRE', 'NEEDBACKUP', 'FRIENDLYFIRE',
	'ALLYDOWN', 'KILL', 'KILLVEHICLE', 'KILLSTRUCTURE', 'KILLSTREAK', 'KILLSTEALTH', 'KILLBURN', 'KILLCHEM',
	'CRUSH', 'PROMOTED', 'IDLE', 'IDLEALERT', 'ALERTOVER', 'COMBATOVER', 'IDLEDAMAGED', 'PANIC',
	'BOMBINGRUN', 'DEPLOY',
})
CORE_VOICE_EVENTS = (
	'Select', 'SelectAlert', 'SelectCombat', 'Produced',
	'Move', 'GroupMove', 'Escort', 'Garrison', 'Capture',
	'Attack', 'GroupAttack', 'BombingRun', 'Deploy',
)
AUDIO_EXT = {'.wav': 'audio/wav', '.mp3': 'audio/mpeg', '.ogg': 'audio/ogg', '.flac': 'audio/flac'}


# ---------------------------------------------------------------------------- INI

class Ini:
	"""Sections in file order; section and key lookup is case-insensitive (the engine's INI is). A repeated section
	merges and a repeated key keeps the last value. Keeps the original spelling of names for display."""

	def __init__(self):
		self.sections = OrderedDict()   # UPPER -> OrderedDict(UPPER key -> value)
		self.names = {}                 # UPPER section -> spelling
		self.keynames = {}              # (UPPER section, UPPER key) -> spelling
		self.comments = {}              # UPPER section -> str

	@classmethod
	def from_text(cls, text):
		ini = cls()
		cur = None
		for raw in text.splitlines():
			line = raw.strip()
			if cur is not None and line.startswith(';') and not ini.sections[cur] and cur not in ini.comments:
				comment_text = line.lstrip(';').strip()
				if comment_text and not (set(comment_text) <= {'=', '-'}):
					ini.comments[cur] = comment_text
			if not line or line.startswith(';'):
				continue
			m = re.match(r'^\[([^\]]+)\]', line)
			if m:
				name = m.group(1).strip()
				cur = name.upper()
				ini.sections.setdefault(cur, OrderedDict())
				ini.names.setdefault(cur, name)
				continue
			if cur is None or '=' not in line:
				continue
			k, v = line.split('=', 1)
			v = v.split(';', 1)[0].strip()
			k = k.strip()
			ini.sections[cur][k.upper()] = v
			ini.keynames[(cur, k.upper())] = k
		return ini

	@classmethod
	def load(cls, path):
		with open(path, 'rb') as f:
			return cls.from_text(f.read().decode('latin-1'))

	def get(self, section, key, default=''):
		return self.sections.get(section.upper(), {}).get(key.upper(), default)

	def section(self, section):
		return self.sections.get(section.upper(), OrderedDict())

	def has(self, section):
		return section.upper() in self.sections


def merge(*layers):
	out = Ini()
	for layer in layers:
		for s, kv in layer.sections.items():
			out.sections.setdefault(s, OrderedDict()).update(kv)
			out.names.setdefault(s, layer.names[s])
		out.keynames.update(layer.keynames)
		for s, c in layer.comments.items():
			out.comments.setdefault(s, c)
	return out


def split_list(value):
	return [t.strip() for t in (value or '').split(',') if t.strip() and t.strip().lower() not in ('<none>', 'none')]


# ---------------------------------------------------------------------------- archives

class Archives:
	"""Lazy read-only view of the stock sounds and the sound list in the game's MIX files."""

	def __init__(self, sun):
		self.sun = sun
		self.lock = threading.Lock()
		self.loaded = False
		self.auds = {}        # crc -> bytes
		self.speech = {'EVA': {}, 'CABAL': {}}  # voice -> crc -> bytes, the announcer archives the engine mounts per side
		self.inis = {}        # 'SOUND.INI' -> text
		self.error = None

	def _load(self):
		with self.lock:
			if self.loaded:
				return
			self.loaded = True
			try:
				import extract_ts_voices as X
				from mixread import tsid
				self.tsid = tsid
				top = X.read_mix(open(os.path.join(self.sun, 'TIBSUN.MIX'), 'rb').read())
				exp = X.read_mix(open(os.path.join(self.sun, 'expand01.mix'), 'rb').read())
				for container, name in ((top, 'SOUNDS.MIX'), (exp, 'SOUNDS01.MIX')):
					if tsid(name) in container:
						self.auds.update(X.read_mix(container[tsid(name)]))
				# Prep_Speech_For_Side: EVA speaks from SPEECH01.MIX and E01VOX01.MIX, CABAL from SPEECH02.MIX and
				# E01VOX02.MIX, the Firestorm archive first.
				for voice, names in (('EVA', ((exp, 'E01VOX01.MIX'), (top, 'SPEECH01.MIX'))), ('CABAL', ((exp, 'E01VOX02.MIX'), (top, 'SPEECH02.MIX')))):
					for container, name in names:
						if tsid(name) in container:
							for crc, data in X.read_mix(container[tsid(name)]).items():
								self.speech[voice].setdefault(crc, data)
				self.aud_decode = X.aud_decode
				for container, sub, ini in ((top, 'LOCAL.MIX', 'SOUND.INI'), (exp, None, 'SOUND01.INI'), (exp, 'ELOCAL01.MIX', 'SOUND01.INI')):
					if ini in self.inis:
						continue
					c = container
					if sub:
						if tsid(sub) not in container:
							continue
						c = X.read_mix(container[tsid(sub)])
					if tsid(ini) in c:
						self.inis[ini] = c[tsid(ini)].decode('latin-1')
			except Exception as exc:  # missing pycryptodome or archive
				self.error = '%s: %s' % (type(exc).__name__, exc)

	def sound_list_text(self, name):
		"""Loose file in the game folder, then the archive, then the copy extracted under tools/mix/ini."""
		loose = os.path.join(self.sun, name)
		if os.path.isfile(loose):
			with open(loose, 'rb') as f:
				return f.read().decode('latin-1'), loose
		self._load()
		if name in self.inis:
			return self.inis[name], name + ' (archive)'
		for f in os.listdir(EXTRACTED_INI) if os.path.isdir(EXTRACTED_INI) else []:
			if f.upper().endswith('__' + name):
				with open(os.path.join(EXTRACTED_INI, f), 'rb') as fh:
					return fh.read().decode('latin-1'), os.path.join(EXTRACTED_INI, f)
		return '', None

	def aud(self, name):
		self._load()
		if not self.auds:
			return None
		return self.auds.get(self.tsid(name.upper() + '.AUD'))

	def aud_info(self, name):
		d = self.aud(name)
		if d is None or len(d) < 12:
			return None
		rate, size, outsize, flags, typ = struct.unpack_from('<HIIBB', d, 0)
		ch = 2 if flags & 1 else 1
		bits = 16 if flags & 2 else 8
		return {'rate': rate, 'seconds': round(outsize / float(max(1, rate * ch * bits // 8)), 3), 'type': typ}

	def speech_aud(self, voice, table):
		"""The original recording of an announcer line (table name such as 01-N192) in one voice, or None."""
		self._load()
		lines = self.speech.get(voice)
		if not lines:
			return None
		return lines.get(self.tsid(table.upper() + '.AUD'))

	def speech_voices(self, table):
		"""The voices that have an original recording of the line, EVA first."""
		return [v for v in ('EVA', 'CABAL') if self.speech_aud(v, table) is not None]

	def speech_seconds(self, voice, table):
		return self._seconds(self.speech_aud(voice, table))

	def speech_wav(self, voice, table):
		return self._wav(self.speech_aud(voice, table))

	@staticmethod
	def _seconds(d):
		if d is None or len(d) < 12:
			return None
		rate, size, outsize, flags, typ = struct.unpack_from('<HIIBB', d, 0)
		ch = 2 if flags & 1 else 1
		bits = 16 if flags & 2 else 8
		return round(outsize / float(max(1, rate * ch * bits // 8)), 3)

	def aud_wav(self, name):
		return self._wav(self.aud(name))

	def _wav(self, d):
		if d is None:
			return None
		rate, pcm = self.aud_decode(d)
		if pcm is None:
			return None
		buf = io.BytesIO()
		with wave.open(buf, 'wb') as w:
			w.setnchannels(1)
			w.setsampwidth(2)
			w.setframerate(rate)
			w.writeframes(pcm)
		return buf.getvalue()


# ---------------------------------------------------------------------------- WAV files

def wav_info(path):
	"""(format tag, channels, rate, seconds) from the header, without reading the samples; None if not a WAV."""
	try:
		with open(path, 'rb') as f:
			head = f.read(12)
			if len(head) < 12 or head[:4] != b'RIFF' or head[8:12] != b'WAVE':
				return None
			fmt = None
			fact = None
			while True:
				ch = f.read(8)
				if len(ch) < 8:
					break
				cid, size = ch[:4], struct.unpack('<I', ch[4:])[0]
				if cid == b'fmt ':
					body = f.read(size)
					tag, chans, rate, brate, balign, bits = struct.unpack_from('<HHIIHH', body, 0)
					spb = struct.unpack_from('<H', body, 18)[0] if tag == 0x11 and len(body) >= 20 else 0
					fmt = (tag, chans, rate, brate, balign, bits, spb)
				elif cid == b'fact':
					fact = struct.unpack('<I', f.read(4))[0]
					f.seek(size - 4, 1)
				elif cid == b'data':
					if not fmt:
						return None
					tag, chans, rate, brate, balign, bits, spb = fmt
					if fact and tag != 1:
						secs = fact / float(rate)
					elif tag == 0x11 and balign and spb:
						secs = (size // balign) * spb / float(rate)
					else:
						secs = size / float(brate) if brate else 0
					return (tag, chans, rate, round(secs, 3))
				else:
					f.seek(size + (size & 1), 1)
				if fmt and cid == b'fmt ' and size & 1:
					f.seek(1, 1)
	except (OSError, struct.error):
		return None
	return None


IMA_INDEX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]
IMA_STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
	118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
	1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
	7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]


def _ima_nibble(state, nib):
	smp, ix = state
	st = IMA_STEP[ix]
	diff = st >> 3
	if nib & 4: diff += st
	if nib & 2: diff += st >> 1
	if nib & 1: diff += st >> 2
	smp = smp - diff if nib & 8 else smp + diff
	if smp > 32767: smp = 32767
	elif smp < -32768: smp = -32768
	ix += IMA_INDEX[nib]
	if ix < 0: ix = 0
	elif ix > 88: ix = 88
	return smp, ix


def decode_ima_wav(path):
	"""Microsoft IMA ADPCM WAV (format 0x11, which browsers cannot play) to 16-bit PCM WAV bytes."""
	with open(path, 'rb') as f:
		data = f.read()
	p = 12
	fmt = None
	payload = None
	while p + 8 <= len(data):
		cid, size = data[p:p + 4], struct.unpack_from('<I', data, p + 4)[0]
		body = data[p + 8:p + 8 + size]
		if cid == b'fmt ':
			fmt = struct.unpack_from('<HHIIHH', body, 0)
		elif cid == b'data':
			payload = body
			break
		p += 8 + size + (size & 1)
	if not fmt or payload is None or fmt[0] != 0x11:
		raise ValueError('not an IMA ADPCM WAV')
	_, chans, rate, _, balign, _ = fmt
	out = array.array('h')
	for b0 in range(0, len(payload) - 4 * chans + 1, balign):
		block = payload[b0:b0 + balign]
		states = []
		for c in range(chans):
			smp, ix = struct.unpack_from('<hB', block, 4 * c)
			states.append([smp, min(88, ix)])
		first = [s[0] for s in states]
		out.extend(first)
		body = block[4 * chans:]
		chunks = len(body) // (4 * chans)
		for k in range(chunks):
			per = []
			for c in range(chans):
				part = body[(k * chans + c) * 4:(k * chans + c) * 4 + 4]
				vals = []
				st = states[c]
				for byte in part:
					for nib in (byte & 15, byte >> 4):
						st[0], st[1] = _ima_nibble(st, nib)
						vals.append(st[0])
				per.append(vals)
			for i in range(8):
				for c in range(chans):
					out.append(per[c][i])
	if sys.byteorder != 'little':
		out.byteswap()
	buf = io.BytesIO()
	with wave.open(buf, 'wb') as w:
		w.setnchannels(chans)
		w.setsampwidth(2)
		w.setframerate(rate)
		w.writeframes(out.tobytes())
	return buf.getvalue()


# ---------------------------------------------------------------------------- libraries

def library_roots(sun=SUN):
	"""Root id -> (label, folder, subfolders to skip). Folders the audio documents name."""
	ref = os.path.join(REFERENCE, 'Voices')
	lib = os.path.join(MOD, 'audio_library', 'renegade')
	speech = game_path(sun, 'Speech')
	return OrderedDict([
		('stock', ('Stock (game archives)', None, ())),
		('chatter', ('Chatter voice sets', game_path(sun, 'Chatter'), ())),
		('ambient', ('Ambient (world samples)', game_path(sun, 'Ambient'), ())),
		('newsounds', ('New Sounds (Renegade)', os.path.join(_SUN_MEDIA, 'source', 'New Sounds (Renegade)'), ())),
		('buildingsounds', ('BuildingSounds', game_path(sun, 'BuildingSounds'), ())),
		('library', ('audio_library/renegade', lib, ('chatter', '_preview', 'acoustic_profiles'))),
		('staged1219', ('Renegade 1219 proposals (staged, tier B)', os.path.join(MOD, 'audio', '_staged', 'renegade_1219'), ())),
		('renegade_acoustic', ('Renegade acoustic voices (AVS)', os.path.join(ref, 'Renegade'), ())),
		('renegade_sfx', ('Reference Renegade sfx', os.path.join(ref, 'Renegade', 'sfx'), ())),
		('renegade_voice', ('Reference Renegade voice', os.path.join(ref, 'Renegade', 'voice'), ())),
		('cnc3', ('Reference Tiberium Wars voice', os.path.join(ref, 'CNC3', 'voice'), ())),
		('cnc3_mech', ('Tiberium Wars mech sounds (footsteps, servos)', os.path.join(MOD, 'audio_library', 'cnc3_mech'), ())),
		('speech', ('Speech (EVA and CABAL lines)', speech, tuple(d for d in (os.listdir(speech) if os.path.isdir(speech) else [])
			if d not in ('EVA', 'CABAL')))),
		('vox', ('Announcer line names (EVA and CABAL, original and Definitive)', None, ())),
	])


def stock_folder(name):
	m = re.match(r'^(\d\d)-([IN])\d', name, re.I)
	if m:
		return 'voice %s-%s' % (m.group(1), m.group(2).upper())
	if re.match(r'^(DED|SQUISH|SCREAM)', name, re.I):
		return 'deaths'
	return 'effects'


class Library:
	"""File listings per root with lengths, cached in _cache/library.json by size and time."""

	def __init__(self, sun, archives, cache_dir):
		self.sun = sun
		self.archives = archives
		self.roots = library_roots(sun)
		self.cache_path = os.path.join(cache_dir, 'library.json')
		self.lock = threading.Lock()
		self.listings = {}
		self.root_locks = {}
		self.scan_lock = threading.Lock()
		self.sound_names = None
		self.vox_rows = []     # set by assign_features.extend(): announcer line names a rules Voice key can take
		self.vox_audio = {}    # table name -> path under Speech/ of a line that has a loose file
		try:
			with open(self.cache_path, encoding='utf-8') as f:
				self.cache = json.load(f)
		except (OSError, ValueError):
			self.cache = {}

	def sound_list(self):
		"""Ordered unique sound names of SOUND.INI and SOUND01.INI ([SoundList])."""
		if self.sound_names is None:
			names = OrderedDict()
			self.stock_words = {}
			for ini in ('SOUND.INI', 'SOUND01.INI'):
				text, _ = self.archives.sound_list_text(ini)
				for v in Ini.from_text(text).section('SoundList').values():
					if v:
						names.setdefault(v.upper(), v)
				for m in re.finditer(r'^\s*\d+\s*=\s*([^\s;]+)[ \t]*;[ \t]*(.+?)\s*$', text, re.M):
					self.stock_words.setdefault(m.group(1).upper(), m.group(2).strip('<> '))
			self.sound_names = names
		return self.sound_names

	def acoustic_data(self):
		"""Lazy Renegade acoustic voice cluster rows (`renegade_acoustic`) plus rel/stem transcript lookups."""
		if getattr(self, '_acoustic_data', None) is None:
			cluster_labels = {}
			cluster_order = {}
			try:
				with open(ACOUSTIC_CLUSTERS, encoding='utf-8') as f:
					raw_clusters = json.load(f).get('clusters') or []
				for idx, c in enumerate(raw_clusters):
					cid = c.get('avs_id') or ''
					if not cid:
						continue
					cluster_order[cid] = idx
					wcb = c.get('westwood_code_breakdown') or {}
					top_codes = '/'.join(k for k, _ in sorted(wcb.items(), key=lambda kv: -kv[1])[:3]) or 'unknown'
					f0 = c.get('f0_guard_med_hz')
					f0_str = '%d Hz' % round(float(f0)) if f0 else '? Hz'
					reg = (c.get('register_tone') or '').split(',')[0].strip() or 'mixed'
					ch_bd = c.get('channel_breakdown') or {}
					primary_ch = max(ch_bd.items(), key=lambda kv: kv[1])[0] if ch_bd else 'mixed'
					cluster_labels[cid] = '%s \u2014 %s (%s, %s, %s)' % (cid, top_codes, f0_str, reg, primary_ch)
			except (OSError, ValueError):
				pass

			unassigned_label = 'UNASSIGNED \u2014 Speech outliers & nonverbal barks'
			utt_rank = {'speech': 0, 'short_bark': 1, 'nonverbal_effort': 2}
			items = []
			by_rel = {}
			by_stem = {}
			try:
				with open(ACOUSTIC_CSV, encoding='utf-8', newline='') as f:
					for row in csv.DictReader(f):
						rel = (row.get('rel_path') or '').replace('\\', '/').strip()
						if not rel:
							continue
						cid = (row.get('avs_cluster') or 'UNASSIGNED').strip()
						folder = cluster_labels.get(cid, unassigned_label if cid == 'UNASSIGNED' else cid)
						text = (row.get('text') or '').replace('\x92', "'").strip()
						utt = (row.get('utterance_type') or '').strip()
						try:
							dur = round(float(row['duration_s']), 3)
						except (KeyError, ValueError, TypeError):
							dur = None
						entry = {'p': rel, 'f': folder, 's': dur, 'x': 1}
						if text:
							entry['w'] = text
							by_rel.setdefault(rel.lower(), text)
							stem = os.path.splitext(os.path.basename(rel))[0].lower()
							by_stem.setdefault(stem, text)
							if stem.endswith('_snd'):
								by_stem.setdefault(stem[:-4], text)
						items.append((cluster_order.get(cid, 9999), utt_rank.get(utt, 3), rel.lower(), entry))
			except OSError:
				pass
			items.sort(key=lambda x: x[:3])
			self._acoustic_data = {
				'rows': [x[3] for x in items],
				'by_rel': by_rel,
				'by_stem': by_stem,
			}
		return self._acoustic_data

	def cnc3_words(self):
		"""CNC3 Reference/Voices/CNC3/transcripts.csv -> {'by_rel': ..., 'by_stem': ...}."""
		if getattr(self, '_cnc3_words', None) is None:
			by_rel = {}
			by_stem = {}
			path = os.path.join(REFERENCE, 'Voices', 'CNC3', 'transcripts.csv')
			try:
				with open(path, encoding='utf-8', newline='') as f:
					for row in csv.DictReader(f):
						w = (row.get('words') or '').strip()
						if not w:
							continue
						rel = (row.get('rel_path') or '').replace('\\', '/').strip()
						if rel:
							by_rel.setdefault(rel.lower(), w)
							by_stem.setdefault(os.path.splitext(os.path.basename(rel))[0].lower(), w)
						asset = (row.get('asset_name') or '').strip().lower()
						if asset:
							by_stem.setdefault(asset, w)
			except OSError:
				pass
			self._cnc3_words = {'by_rel': by_rel, 'by_stem': by_stem}
		return self._cnc3_words

	def chatter_words(self):
		"""Chatter/<set>/<file>.wav -> words, combining mapping.csv, retired_rows.csv, acoustic profiles and CNC3 transcripts."""
		if getattr(self, '_chatter_words', None) is None:
			words = {}
			stems = {}
			ch_dir = os.path.join(MOD, 'audio_library', 'renegade', 'chatter')
			for fn in ('mapping.csv', 'retired_rows.csv'):
				path = os.path.join(ch_dir, fn)
				try:
					with open(path, encoding='utf-8', newline='') as f:
						for row in csv.DictReader(f):
							out = (row.get('output_file') or '').replace('\\', '/')
							w = (row.get('words') or '').replace('\x92', "'").strip()
							if out.lower().startswith('chatter/') and w:
								rel = out[8:].lower()
								words.setdefault(rel, w)
								stems.setdefault(os.path.splitext(os.path.basename(rel))[0], w)
				except OSError:
					pass
			for k, v in stems.items():
				words.setdefault(k, v)
			for k, v in self.acoustic_data()['by_stem'].items():
				words.setdefault(k, v)
			for k, v in self.cnc3_words()['by_stem'].items():
				words.setdefault(k, v)
			self._chatter_words = words
		return self._chatter_words

	def listing(self, root, excluded_clips=None, include_excluded=True):
		with self.lock:
			if root in self.listings:
				rows = self.listings[root]
			else:
				rows = None
				root_lock = self.root_locks.setdefault(root, threading.Lock())
		if rows is None:
			with root_lock:
				with self.lock:
					rows = self.listings.get(root)
				if rows is None:
					rows = self._listing(root)
		if root != 'chatter' or excluded_clips is None:
			return rows
		excl = excluded_clip_set(excluded_clips)
		if not excl:
			return rows
		out = []
		for r in rows:
			is_ex = bool(r.get('f') and is_clip_excluded(excl, r['f'], r['p']))
			if is_ex and not include_excluded:
				continue
			if is_ex:
				row = dict(r)
				row['excluded'] = True
				out.append(row)
			else:
				out.append(r)
		return out

	def _listing(self, root):
		if root == 'stock':
			rows = []
			for upper, name in self.sound_list().items():
				info = self.archives.aud_info(upper)
				if info is None:
					continue
				row = {'p': upper, 'f': stock_folder(upper), 's': info['seconds']}
				if self.stock_words.get(upper):
					row['w'] = self.stock_words[upper]
				rows.append(row)
		elif root == 'vox':
			rows = list(self.vox_rows)
		elif root == 'renegade_acoustic':
			rows = [dict(r) for r in self.acoustic_data()['rows']]
		else:
			with self.scan_lock:
				rows = self._scan(root)
			if root == 'chatter':
				words = self.chatter_words()
				for row in rows:
					stem = os.path.splitext(os.path.basename(row['p']))[0].lower()
					w = words.get(row['p'].lower()) or words.get(stem)
					if w:
						row['w'] = w
			elif root in ('renegade_voice', 'renegade_sfx'):
				ac = self.acoustic_data()
				sub = 'voice/' if root == 'renegade_voice' else 'sfx/'
				by_rel, by_stem = ac['by_rel'], ac['by_stem']
				for row in rows:
					stem = os.path.splitext(os.path.basename(row['p']))[0].lower()
					w = by_rel.get(sub + row['p'].lower()) or by_stem.get(stem)
					if w:
						row['w'] = w
			elif root == 'cnc3':
				cw = self.cnc3_words()
				by_rel, by_stem = cw['by_rel'], cw['by_stem']
				for row in rows:
					stem = os.path.splitext(os.path.basename(row['p']))[0].lower()
					w = by_rel.get('voice/' + row['p'].lower()) or by_rel.get(row['p'].lower()) or by_stem.get(stem)
					if w:
						row['w'] = w
		with self.lock:
			self.listings[root] = rows
		return rows

	def _scan(self, root):
		label, folder, skip = self.roots[root]
		rows = []
		if not folder or not os.path.isdir(folder):
			return rows
		cache = self.cache.setdefault(root, {})
		seen = set()
		changed = False
		for dp, dn, fn in os.walk(folder):
			rel_dir = os.path.relpath(dp, folder).replace('\\', '/')
			if rel_dir == '.':
				rel_dir = ''
				dn[:] = [d for d in dn if d not in skip]
			dn[:] = sorted(d for d in dn if not d.startswith('_work'))
			for name in sorted(fn):
				ext = os.path.splitext(name)[1].lower()
				if ext not in AUDIO_EXT:
					continue
				rel = (rel_dir + '/' + name) if rel_dir else name
				full = os.path.join(dp, name)
				try:
					st = os.stat(full)
				except OSError:
					continue
				stamp = '%d:%d' % (st.st_size, int(st.st_mtime))
				hit = cache.get(rel)
				if not hit or hit[0] != stamp:
					info = wav_info(full) if ext == '.wav' else None
					hit = [stamp, info[0] if info else None, info[3] if info else None]
					cache[rel] = hit
					changed = True
				seen.add(rel)
				rows.append({'p': rel, 'f': rel_dir, 's': hit[2], 'x': 1 if hit[1] == 0x11 else 0})
		for gone in [k for k in cache if k not in seen]:
			del cache[gone]
			changed = True
		if changed:
			self.save_cache()
		return rows

	def save_cache(self):
		with self.lock:
			os.makedirs(os.path.dirname(self.cache_path), exist_ok=True)
			tmp = self.cache_path + '.tmp'
			with open(tmp, 'w', encoding='utf-8') as f:
				json.dump(self.cache, f, separators=(',', ':'))
			os.replace(tmp, self.cache_path)

	def file_path(self, root, rel):
		"""Absolute path of a library file, or None if it is outside the root or not an audio file."""
		if root not in self.roots or root == 'stock':
			return None
		folder = self.roots[root][1]
		if not folder or '\0' in rel:
			return None
		path = os.path.abspath(os.path.join(folder, rel.replace('/', os.sep)))
		base = os.path.abspath(folder)
		if os.path.commonpath([path, base]) != base or os.path.splitext(path)[1].lower() not in AUDIO_EXT:
			return None
		return path if os.path.isfile(path) else None

	def audio(self, root, rel):
		"""(bytes, content type) ready for the browser, or None."""
		if root == 'stock':
			wav = self.archives.aud_wav(rel)
			return (wav, 'audio/wav') if wav else None
		if root == 'vox':
			sp = self.vox_audio.get(rel)
			if isinstance(sp, tuple):
				wav = self.archives.speech_wav(sp[0], sp[1])
				return (wav, 'audio/wav') if wav else None
			return self.audio('speech', sp) if sp else None
		path = self.file_path(root, rel)
		if not path:
			return None
		ext = os.path.splitext(path)[1].lower()
		if ext == '.wav':
			info = wav_info(path)
			if info and info[0] == 0x11:
				return decode_ima_wav(path), 'audio/wav'
		with open(path, 'rb') as f:
			return f.read(), AUDIO_EXT[ext]


def ref_split(ref):
	root, _, rel = ref.partition(':')
	return root, rel


# ---------------------------------------------------------------------------- what plays today

def load_trims():
	mean = {}
	try:
		with open(TRIMS, encoding='ascii', errors='replace') as f:
			next(f)
			for line in f:
				cells = line.rstrip('\n').split('\t')
				if len(cells) >= 3:
					try:
						mean[cells[0].lower()] = float(cells[2])
					except ValueError:
						pass
	except OSError:
		pass
	return mean


class GameData:
	"""Everything the tool shows from the live files. Rebuilt by load()."""

	def __init__(self, sun=SUN, archives=None):
		self.sun = sun
		self.archives = archives or Archives(sun)
		self.sources = []
		self.vox_rows = []
		self.vox_audio = {}
		self.excluded_clips = {}
		self.raw_voicesets = OrderedDict()
		self.voicesets = OrderedDict()

	def path(self, name):
		return game_path(self.sun, name)

	def load(self, library, excluded_clips=None):
		self.library = library
		self.excluded_clips = excluded_clip_set(excluded_clips)
		layers = []
		for f in RULES_FILES:
			p = self.path(f)
			if os.path.isfile(p):
				layers.append(Ini.load(p))
				self.sources.append(p)
		self.rules = merge(*layers)
		self.rules_layers = dict(zip([f for f in RULES_FILES if os.path.isfile(self.path(f))], layers))
		self.spatial = Ini.load(self.path('SPATIAL.INI')) if os.path.isfile(self.path('SPATIAL.INI')) else Ini()
		self.chatter = Ini.load(self.path('CHATTER.INI')) if os.path.isfile(self.path('CHATTER.INI')) else Ini()
		self.buildsel = Ini.load(self.path('BUILDSEL.INI')) if os.path.isfile(self.path('BUILDSEL.INI')) else Ini()
		self.sound_names = library.sound_list()
		self.ambient = {}
		amb = self.path('Ambient')
		if os.path.isdir(amb):
			for f in os.listdir(amb):
				b, e = os.path.splitext(f)
				if e.lower() == '.wav':
					self.ambient[b.lower()] = f
		self.sample_folder = self.chatter.get('General', 'SampleFolder', 'Chatter') or 'Chatter'
		self._voicesets()
		self._profiles()
		self.items = OrderedDict()
		self._technos()
		self._weapons()
		import assign_features
		assign_features.extend(self)
		self.library.vox_rows = self.vox_rows
		self.library.vox_audio = self.vox_audio
		self.library.listings.pop('vox', None)
		return self

	# -- refs
	def stock_ref(self, name):
		return 'stock:' + name.upper()

	def sample_ref(self, name):
		"""A SPATIAL.INI sample: the Ambient folder first, then the archives (the engine's order)."""
		n = name.strip()
		if n.lower() in self.ambient:
			return 'ambient:' + self.ambient[n.lower()]
		if n.upper() in self.sound_names or self.archives.aud(n) is not None:
			return 'stock:' + n.upper()
		return 'ambient:' + n + '.wav'

	# -- chatter
	def _voicesets(self):
		self.raw_voicesets = OrderedDict()
		for name in self.chatter.section('VoiceSets').values():
			kv = self.chatter.section(name)
			events = OrderedDict()
			for k, v in kv.items():
				key = self.chatter.keynames.get((name.upper(), k), k)
				base = key.split('.')[0]
				if base.upper() not in CHATTER_EVENT_NAMES:
					continue
				if base.upper() == 'IDLE' and v.strip().lower() in ('yes', 'no', 'true', 'false'):
					continue
				refs = []
				for tok in split_list(v):
					sample = tok.split(':')[0].strip()
					refs.append('chatter:%s/%s.wav' % (name, sample))
				if refs:
					events.setdefault(base, []).extend(refs)
			self.raw_voicesets[name] = {
				'side': kv.get('SIDE', ''),
				'speaker': kv.get('SPEAKER', ''),
				'desc': self.chatter.comments.get(name.upper(), ''),
				'events': events,
			}
		self._filter_voicesets()

	def _filter_voicesets(self):
		self.voicesets = OrderedDict()
		for name, data in self.raw_voicesets.items():
			events = OrderedDict()
			for ev, refs in data['events'].items():
				kept = [r for r in refs if not is_clip_excluded(self.excluded_clips, name, r)]
				if kept:
					events[ev] = kept
			self.voicesets[name] = {
				'side': data['side'],
				'speaker': data['speaker'],
				'desc': data.get('desc', ''),
				'events': events,
			}

	def _chatter_extra(self, type_id, slot):
		extra = []
		for side, prof in self.chatter_profiles(type_id):
			for sname, w in self.profiles[prof]['sets']:
				for r in self.voicesets.get(sname, {}).get('events', {}).get(CHATTER_EVENT[slot], []):
					if r not in extra:
						extra.append(r)
		return extra

	def apply_excluded_clips(self, excluded_clips):
		"""Updates filtered voice sets and unit chatter extra lists in place from an excluded_clips map or doc."""
		self.excluded_clips = excluded_clip_set(excluded_clips)
		self._filter_voicesets()
		for it in getattr(self, 'items', {}).values():
			if it.get('feature') or it.get('kind') in ('building', 'weapon'):
				continue
			for slot in CHATTER_EVENT:
				s = it['slots'].get(slot)
				if s is None:
					continue
				extra = self._chatter_extra(it['id'], slot)
				if extra:
					s['extra'] = extra
					s['extraLabel'] = 'CHATTER.INI %s lines of its voice sets' % CHATTER_EVENT[slot]
				else:
					s.pop('extra', None)
					s.pop('extraLabel', None)

	def _profiles(self):
		self.profiles = OrderedDict()
		self.profile_for = OrderedDict()   # (TYPE, SIDE or '') -> profile, first profile naming it
		for name in self.chatter.section('Profiles').values():
			kv = self.chatter.section(name)
			units = []
			for u in split_list(kv.get('UNITS', '')):
				t, _, s = u.partition('@')
				units.append((t.upper(), s.upper()))
				self.profile_for.setdefault((t.upper(), s.upper()), name)
			sets = []
			for one in split_list(kv.get('VOICESETS', '')):
				n, _, w = one.partition(':')
				try:
					w = int(w) if w else 1
				except ValueError:
					w = 1
				sets.append((n.strip(), w))
			self.profiles[name] = {'units': units, 'sets': sets}

	def chatter_profiles(self, type_id):
		"""(side, profile) pairs that serve the type, first match in [Profiles] order as the engine picks: an entry
		without @side serves every side, so profiles after it are never reached."""
		out = []
		seen = set()
		for name, prof in self.profiles.items():
			for t, side in prof['units']:
				if t != type_id.upper() or side in seen or '' in seen:
					continue
				seen.add(side)
				out.append((side, name))
		return out

	# -- spatial
	def spatial_profile_samples(self, profile):
		if not profile:
			return []
		return [self.sample_ref(s) for s in split_list(self.spatial.get(profile, 'Sample'))]

	def engine_entry(self, type_id):
		for sec in ('Units', 'Walkers', 'Infantry'):
			v = self.spatial.section(sec).get(type_id.upper())
			if v is not None:
				return sec, [c.strip() for c in v.split(',')]
		return None, None

	def swap_entry(self, report, weapon):
		sec = self.spatial.section('WorldSwap')
		for key in ('%s@%s' % (report, weapon), report):
			v = sec.get(key.upper())
			if v is not None:
				return key, [c.strip() for c in v.split(',')]
		return None, None

	def loop_entry(self, report, weapon):
		sec = self.spatial.section('WorldLoop')
		for key in ('%s@%s' % (report, weapon), report):
			v = sec.get(key.upper())
			if v is not None:
				return key, [c.strip() for c in v.split(',')]
		return None, None

	# -- types
	def side_group(self, owners):
		o = {x.strip().upper() for x in owners}
		if 'GDI' in o and 'NOD' in o:
			return 'GDI and Nod'
		if 'GDI' in o:
			return 'GDI'
		if 'NOD' in o:
			return 'Nod'
		if 'SPECIAL' in o or 'MUTANT' in o:
			return 'Forgotten'
		if 'NEUTRAL' in o or 'CIVILIAN' in o:
			return 'Civilian'
		return 'Other'

	def building_class(self, kv):
		yes = lambda k: kv.get(k.upper(), '').strip().lower()[:1] in ('y', 't', '1')
		if yes('ConstructionYard'): return 'yard'
		if yes('Refinery'): return 'refinery'
		if yes('Wall'): return 'wall'
		if yes('Gate'): return 'gate'
		if kv.get('SUPERWEAPON') or kv.get('SUPERWEAPON2'): return 'superweapon'
		factory = kv.get('FACTORY', '').lower()
		if yes('Helipad') or factory == 'aircrafttype': return 'helipad'
		if yes('WeaponsFactory') or factory == 'unittype': return 'factory'
		if factory == 'infantrytype': return 'barracks'
		try:
			if int(kv.get('POWER', '0') or 0) > 0: return 'power'
		except ValueError:
			pass
		if yes('Radar'): return 'radar'
		if any(yes(k) for k in ('IsPlug', 'ThreatNode', 'SensorArray', 'CloakGenerator', 'Armory', 'Hospital')): return 'tech'
		if kv.get('PRIMARY'): return 'defence'
		return 'other'

	def _technos(self):
		self.weapon_users = OrderedDict()
		for list_name, kind in TYPE_LISTS:
			names = []
			for layer in self.rules_layers.values():
				for v in layer.section(list_name).values():
					if v and v.upper() not in [n.upper() for n in names]:
						names.append(v)
			for tid in names:
				up = tid.upper()
				key = 'type:' + up
				if key in self.items:
					continue
				kv = self.rules.section(up)
				owners = split_list(kv.get('OWNER', ''))
				item = OrderedDict(key=key, kind=kind, id=up, name=kv.get('NAME', '') or up,
					side=self.side_group(owners), owners=owners, slots=OrderedDict(), weapons=[])
				for slot, (label, rkey) in VOICE_SLOTS.items():
					cur = [self.stock_ref(n) for n in split_list(kv.get(rkey.upper(), ''))]
					if kind == 'building' and not cur:
						continue
					s = {'current': cur, 'source': '%s %s=' % (self._layer_of(up, rkey), rkey)}
					if slot in CHATTER_EVENT:
						extra = self._chatter_extra(up, slot)
						if extra:
							s['extra'] = extra
							s['extraLabel'] = 'CHATTER.INI %s lines of its voice sets' % CHATTER_EVENT[slot]
					item['slots'][slot] = s
				if kind != 'building':
					profs = self.chatter_profiles(up)
					cur = []
					where = []
					for side, prof in profs:
						where.append('%s%s' % (prof, ' (@%s)' % side if side else ''))
						for sname, w in self.profiles[prof]['sets']:
							for _ in range(max(1, w)):
								r = 'voiceset:' + sname
								cur.append(r)
					item['slots']['voicesets'] = {'current': cur,
						'source': 'CHATTER.INI profile ' + (', '.join(where) if where else 'none (original voice only)')}
					sec, fields = self.engine_entry(up)
					if sec:
						cur = self.spatial_profile_samples(fields[0]) if fields[0] else []
						extra = []
						for prof in fields[1:3]:
							if prof and not re.match(r'^[\d.]*$', prof):
								extra += [r for r in self.spatial_profile_samples(prof) if r not in extra]
						if sec == 'Infantry' and len(fields) > 4:
							for prof in fields[3:5]:
								if prof:
									extra += [r for r in self.spatial_profile_samples(prof) if r not in extra]
						s = {'current': cur, 'source': 'SPATIAL.INI [%s] %s=%s' % (sec, up, ','.join(fields)), 'profile': fields[0]}
						if extra:
							s['extra'] = extra
							s['extraLabel'] = 'start, stop, accent and idle profiles'
						item['slots']['engine'] = s
					else:
						item['slots']['engine'] = {'current': [], 'source': 'SPATIAL.INI: no entry (footsteps follow the ground, or silent)'}
				else:
					cls = self.building_class(kv)
					t = self.buildsel.section('Types').get(up)
					src = 'BUILDSEL.INI [Types] ' + up
					if t is None:
						t = self.buildsel.section('Classes').get(cls, '')
						src = 'BUILDSEL.INI [Classes] %s (no [Types] entry)' % cls
					cur = []
					if t and t.lower() != 'none':
						n = t.split(':')[0].strip()
						cur = ['buildingsounds:%s.wav' % n]
					item['slots']['bselect'] = {'current': cur, 'source': src, 'buildClass': cls}
				for wk in WEAPON_KEYS:
					w = kv.get(wk.upper(), '').strip()
					if w and w.lower() != 'none' and self.rules.has(w):
						item['weapons'].append({'key': 'weapon:' + w.upper(), 'role': wk})
						users = self.weapon_users.setdefault(w.upper(), [])
						if up not in users:
							users.append(up)
				self.items[key] = item

	def _layer_of(self, section, key):
		found = 'rules'
		for name, layer in self.rules_layers.items():
			if key.upper() in layer.section(section):
				found = name
		return found

	def _weapons(self):
		names = list(self.weapon_users)
		for s, kv in self.rules.sections.items():
			if 'REPORT' in kv and s not in names and s not in [i['id'] for i in self.items.values()]:
				names.append(s)
		for w in names:
			kv = self.rules.section(w)
			users = self.weapon_users.get(w, [])
			sides = set()
			for u in users:
				sides.add(self.items['type:' + u]['side'])
			if not sides:
				side = 'Unused'
			elif len(sides) == 1:
				side = sides.pop()
			elif {'GDI', 'Nod'} <= sides or 'GDI and Nod' in sides:
				side = 'GDI and Nod'
			else:
				side = sorted(sides)[0]
			reports = split_list(kv.get('REPORT', ''))
			spell = self.rules.names.get(w, w)
			fire = []
			notes = []
			for r in reports:
				key, fields = self.swap_entry(r, spell)
				if key:
					for smp in fields[1:]:
						ref = self.sample_ref(smp)
						if ref not in fire:
							fire.append(ref)
					notes.append('%s=%s' % (key, ','.join(fields)))
				else:
					ref = self.stock_ref(r)
					if ref not in fire:
						fire.append(ref)
			loop = []
			loop_extra = []
			loop_notes = []
			for r in reports:
				key, fields = self.loop_entry(r, spell)
				if key and len(fields) > 1:
					ref = self.sample_ref(fields[1])
					if ref not in loop:
						loop.append(ref)
					if len(fields) > 3 and fields[3]:
						loop_extra.append(self.sample_ref(fields[3]))
					loop_notes.append('%s=%s' % (key, ','.join(fields)))
			item = OrderedDict(key='weapon:' + w, kind='weapon', id=w, name=spell, side=side, users=users,
				reports=reports, rof=kv.get('ROF', ''), slots=OrderedDict())
			item['slots']['fire'] = {'current': fire, 'source': 'rules Report=%s%s' % (','.join(reports) or '(none)',
				('; SPATIAL.INI [WorldSwap] ' + '; '.join(notes)) if notes else ' (stock reports, no [WorldSwap] entry)')}
			s = {'current': loop, 'source': ('SPATIAL.INI [WorldLoop] ' + '; '.join(loop_notes)) if loop_notes else 'SPATIAL.INI [WorldLoop]: none (a report per shot)'}
			if loop_extra:
				s['extra'] = loop_extra
				s['extraLabel'] = 'shot sample played over the loop'
			item['slots']['loop'] = s
			self.items['weapon:' + w] = item

	def voiceset_summary(self, excluded_clips=None):
		excl = excluded_clip_set(excluded_clips) if excluded_clips is not None else self.excluded_clips
		source = self.raw_voicesets if (excluded_clips is not None and hasattr(self, 'raw_voicesets')) else self.voicesets
		out = OrderedDict()
		for n, v in source.items():
			filtered = OrderedDict()
			for e, refs in v['events'].items():
				kept = [r for r in refs if not is_clip_excluded(excl, n, r)] if excluded_clips is not None else list(refs)
				if kept:
					filtered[e] = kept
			events = OrderedDict()
			by_upper = {e.upper(): e for e in filtered}
			for core in CORE_VOICE_EVENTS:
				orig = by_upper.get(core.upper())
				if orig is not None:
					events[orig] = filtered[orig]
			for e, refs in filtered.items():
				if e not in events:
					events[e] = refs
			raw_v = self.raw_voicesets.get(n, v) if hasattr(self, 'raw_voicesets') else v
			total_clips = len({r.lower() for refs in raw_v['events'].values() for r in refs})
			active_clips = len({r.lower() for refs in events.values() for r in refs})
			out[n] = {
				'side': v['side'],
				'label': voiceset_side_label(n, v['side']),
				'speaker': v['speaker'],
				'desc': v.get('desc', ''),
				'total_clips': total_clips,
				'active_clips': active_clips,
				'events': events,
			}
		return out


def voiceset_side_label(name, side):
	"""Side shown on a voice set: the Side= of its CHATTER.INI section (build_chatter.py), with the Forgotten and Mutant sets shown as Mutant."""
	s = (side or '').strip().upper()
	if s == 'GDI':
		return 'GDI'
	if s == 'NOD':
		return 'Nod'
	if s == 'MUTANT':
		return 'Mutant'
	if s == 'CIV':
		u = name.upper()
		return 'Mutant' if u.startswith('FORGOTTEN') or 'MUTANT' in u else 'Civilian'
	return 'shared'


# ---------------------------------------------------------------------------- assignments file

FORMAT = 'sun-sound-assignments/1'
REF_RE = re.compile(r'^(stock|chatter|ambient|newsounds|buildingsounds|library|staged1219|renegade_acoustic|renegade_sfx|renegade_voice|cnc3|cnc3_mech|speech|vox|voiceset):[^\0\r\n]{1,400}$')


def empty_doc():
	return {'format': FORMAT, 'saved': None, 'items': {}}


def clip_stem(name):
	"""Lowercased basename without extension, for matching CHATTER.INI sample names against clip filenames."""
	base = os.path.basename(str(name or '').strip().replace('\\', '/'))
	return os.path.splitext(base)[0].lower()


def canonical_clip_name(name):
	"""Normalized clip filename (adds .wav when no audio extension is present)."""
	base = str(name or '').strip()
	if not base:
		return ''
	_, ext = os.path.splitext(base)
	return base if ext.lower() in AUDIO_EXT else base + '.wav'


def check_voice_set_name(vs):
	if not isinstance(vs, str):
		return 'voice set name must be text'
	s = vs.strip()
	if not s or len(s) > 128 or any(ch in s for ch in '\0\r\n/\\[]'):
		return 'bad voice set name %r' % (vs,)
	return None


def check_clip_name(clip):
	if not isinstance(clip, str):
		return 'clip name must be text'
	s = clip.strip()
	if not s or len(s) > 260 or s in ('.', '..') or any(ch in s for ch in '\0\r\n/\\:'):
		return 'bad clip name %r' % (clip,)
	return None


def clean_excluded_clips(raw):
	"""Sorted, deduplicated {voiceset: [clip_filename, ...]} map from a raw dict (dropping empty lists)."""
	if not isinstance(raw, dict):
		return {}
	out = {}
	by_upper = {}
	for vs, clips in raw.items():
		if check_voice_set_name(vs) or not isinstance(clips, list):
			continue
		vs_name = vs.strip()
		vs_key = by_upper.setdefault(vs_name.upper(), vs_name)
		bucket = out.setdefault(vs_key, OrderedDict())
		for c in clips:
			if check_clip_name(c):
				continue
			cn = canonical_clip_name(c)
			st = clip_stem(cn)
			if cn and st and st not in bucket:
				bucket[st] = cn
	return {vs: sorted(out[vs].values(), key=str.lower) for vs in sorted(out, key=str.lower) if out[vs]}


def excluded_clip_set(doc_or_map):
	"""Case-insensitive lookup {VOICESET_UPPER: set(clip_stem_lower)} from a doc or excluded_clips dict."""
	if not isinstance(doc_or_map, dict):
		return {}
	raw = doc_or_map.get('excluded_clips') if ('items' in doc_or_map or 'excluded_clips' in doc_or_map) else doc_or_map
	if not isinstance(raw, dict):
		return {}
	out = {}
	for vs, clips in raw.items():
		if not isinstance(vs, str) or not isinstance(clips, list):
			continue
		stems = {clip_stem(c) for c in clips if isinstance(c, str) and c.strip()}
		if stems:
			out.setdefault(vs.strip().upper(), set()).update(stems)
	return out


def is_clip_excluded(excluded, voiceset, clip):
	"""True when clip (filename, library ref, or stem) is excluded from voiceset."""
	if not excluded or not voiceset or not clip:
		return False
	stems = excluded.get(voiceset.strip().upper())
	if not stems:
		return False
	c = str(clip)
	if ':' in c:
		_, c = ref_split(c)
	return clip_stem(c) in stems


def check_doc(doc):
	"""Errors in an assignments document; [] when it may be saved."""
	errors = []
	if not isinstance(doc, dict) or not isinstance(doc.get('items'), dict):
		return ['expected {"items": {...}}']
	if len(doc['items']) > 5000:
		errors.append('too many items')
	for key, it in doc['items'].items():
		if not isinstance(key, str) or not re.match(r'^(type|weapon|feature):[A-Za-z0-9_\-]{1,64}$', key):
			errors.append('bad item key %r' % (key,))
			continue
		if not isinstance(it, dict):
			errors.append(key + ': not an object')
			continue
		if not isinstance(it.get('note', ''), str) or len(it.get('note', '')) > 4000:
			errors.append(key + ': note must be text under 4000 characters')
		if not isinstance(it.get('done', False), bool):
			errors.append(key + ': done must be true or false')
		slots = it.get('slots', {})
		if not isinstance(slots, dict):
			errors.append(key + ': slots must be an object')
			continue
		for slot, files in slots.items():
			if slot not in SLOT_LABELS and not KEY_SLOT_RE.match(slot):
				errors.append('%s: unknown slot %r' % (key, slot))
			elif not isinstance(files, list) or len(files) > 200 or not all(isinstance(r, str) and REF_RE.match(r) for r in files):
				errors.append('%s %s: files must be a list of library references' % (key, slot))
	if 'excluded_clips' in doc and doc['excluded_clips'] is not None:
		excl = doc['excluded_clips']
		if not isinstance(excl, dict):
			errors.append('excluded_clips must be an object')
		elif len(excl) > 1000:
			errors.append('too many excluded_clips voice sets')
		else:
			for vs, clips in excl.items():
				err = check_voice_set_name(vs)
				if err:
					errors.append(err)
					continue
				if not isinstance(clips, list) or len(clips) > 2000:
					errors.append('%s: excluded_clips entries must be a list' % vs)
					continue
				for c in clips:
					cerr = check_clip_name(c)
					if cerr:
						errors.append('%s: %s' % (vs, cerr))
						break
	return errors
