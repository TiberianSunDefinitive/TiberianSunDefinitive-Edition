"""Local review and edit tool for the cutscene captions.

Serves index.html on 127.0.0.1, makes browser-playable proxies of the lossless movies, and reads
and writes the WebVTT files in Captions/en in the exact format the engine loader expects.
Standard library only. Run with `py -I caption_review.py`; see README.md beside this file.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import MEDIA as _SUN_MEDIA, GAME as _SUN_GAME
except ImportError:
    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")
    _SUN_GAME = _sun_os.environ.get("SUN_GAME_DIR", "C:/Westwood/SUN")

import argparse
import array
import datetime
import json
import os
import re
import secrets
import shutil
import socket
import subprocess
import sys
import threading
import webbrowser
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote, urlsplit

HERE = os.path.dirname(os.path.abspath(__file__))
SUN = os.path.normpath(os.path.join(HERE, '..', '..', '..', '..'))


# ---- links between the sound assignment tool and the caption review tool: each running tool leaves its address in
# modernization/tools/_running/<name>.url (removed when it stops), so the other tool's page can link to it
RUN_DIR = os.path.join(SUN, 'modernization', 'tools', '_running')


def announce(name, url):
	try:
		os.makedirs(RUN_DIR, exist_ok=True)
		with open(os.path.join(RUN_DIR, name + '.url'), 'w', encoding='ascii') as f:
			f.write(url + '\n')
	except OSError:
		pass


def withdraw(name):
	try:
		os.remove(os.path.join(RUN_DIR, name + '.url'))
	except OSError:
		pass


def other_tool_url(name, default):
	"""Address of the other tool when it is running (its file names a port something answers on), else its usual address."""
	try:
		with open(os.path.join(RUN_DIR, name + '.url'), encoding='ascii') as f:
			url = f.read().strip()
		port = int(url.rsplit(':', 1)[1].strip('/'))
		with socket.create_connection(('127.0.0.1', port), timeout=0.3):
			return url, True
	except (OSError, ValueError, IndexError):
		return default, False
SOUND_DEFAULT = 'http://127.0.0.1:8775/'
FFMPEG_DIR = r'C:\Program Files\Topaz Labs LLC\Topaz Video'
FFMPEG = os.path.join(FFMPEG_DIR, 'ffmpeg.exe')
FFPROBE = os.path.join(FFMPEG_DIR, 'ffprobe.exe')
FOLDERS = ['MOVIES01', 'MOVIES02', 'MOVIES03', 'WDT']
INTRO_NAMES = {'MOVIES01': 'INTR0', 'MOVIES02': 'INTR1'}
NAME_RE = re.compile(r'^[A-Za-z0-9_]{1,32}$')
NO_WINDOW = 0x08000000 if os.name == 'nt' else 0
# Speaker names used in the caption files (Captions/README.md). The page also offers every name found in
# en/*.vtt and in speaker_proposals.json.
KNOWN_SPEAKERS = ['Anchor', 'Announcer', 'Boudreau', 'CABAL', 'Chandra', 'Cortez', 'Crowd', 'EVA', 'GDI spokesman',
	'Hassan', 'Inner Circle', 'Jake', 'Kane', 'Machek', 'Marzak', 'McNeil', 'Oxanna', 'Scout', 'Slavik', 'Soldier',
	'Solomon', 'Tratos', 'Umagon', 'Vega']
CHECKS_KEY = '_cues'          # review_status.json: {NAME: {"hh:mm:ss.mmm|n": {checked, speaker, text, updated}}}


# ---------------------------------------------------------------------------- WebVTT

TIME_RE = re.compile(r'^(?:(\d+):)?(\d{1,2}):(\d{1,2})(?:[.,](\d+))?$')
SPEAKER_RE = re.compile(r'^<v(?:[ \t]+([^>]*))?>')


def parse_time(text):
	m = TIME_RE.match(text.strip())
	if not m:
		raise ValueError('bad time ' + repr(text))
	h, mi, s, frac = m.groups()
	if int(mi) > 59 or int(s) > 59:
		raise ValueError('bad time ' + repr(text))
	ms = int((frac or '0').ljust(3, '0')[:3])
	return ((int(h or 0) * 60 + int(mi)) * 60 + int(s)) * 1000 + ms


def format_time(ms):
	ms = max(0, int(round(ms)))
	s, ms = divmod(ms, 1000)
	m, s = divmod(s, 60)
	h, m = divmod(m, 60)
	return '%02d:%02d:%02d.%03d' % (h, m, s, ms)


def parse_vtt(text):
	"""Returns a document dict: header lines, cues, and whatever is needed to write it back
	byte for byte. Each cue: start, end (ms), speaker, text (lines joined by \\n), plus opaque
	fields (id, settings, pre, startRaw, endRaw) that the writer reuses when they still apply."""
	doc = {'bom': False, 'header': 'WEBVTT', 'cues': [], 'tail': [], 'finalNewline': True}
	if text.startswith('\ufeff'):
		doc['bom'] = True
		text = text[1:]
	text = text.replace('\r\n', '\n').replace('\r', '\n')
	doc['finalNewline'] = text.endswith('\n')
	blocks = [b for b in re.split(r'\n[ \t]*\n', text.strip('\n')) if b.strip()]
	pending = []
	first = True
	for block in blocks:
		lines = block.split('\n')
		if first and lines[0].startswith('WEBVTT'):
			doc['header'] = block
			first = False
			continue
		first = False
		timing = next((i for i, l in enumerate(lines) if '-->' in l), None)
		if timing is None or timing > 1:
			pending.append(block)
			continue
		row = lines[timing]
		left, right = row.split('-->', 1)
		right = right.strip()
		parts = right.split(None, 1)
		cue = {
			'start': parse_time(left), 'end': parse_time(parts[0]),
			'startRaw': left.strip(), 'endRaw': parts[0],
			'settings': parts[1] if len(parts) > 1 else '',
			'id': lines[0] if timing == 1 else None,
			'arrow': row,
			'pre': pending,
		}
		pending = []
		body = lines[timing + 1:]
		speaker = ''
		if body:
			m = SPEAKER_RE.match(body[0])
			if m:
				speaker = (m.group(1) or '').strip()
				body[0] = body[0][m.end():]
		cue['speaker'] = speaker
		cue['speakerRaw'] = m.group(0) if body and m else None
		cue['text'] = '\n'.join(body)
		doc['cues'].append(cue)
	doc['tail'] = pending
	return doc


def check_cues(cues):
	"""Errors that would make the engine read the file differently from what the page shows."""
	errors = []
	for i, c in enumerate(cues):
		where = 'cue %d' % (i + 1)
		if not isinstance(c.get('start'), (int, float)) or not isinstance(c.get('end'), (int, float)):
			errors.append(where + ': missing times')
			continue
		if c['end'] <= c['start']:
			errors.append(where + ': end is not after start (the game drops such a cue)')
		text = c.get('text') or ''
		if not text.strip():
			errors.append(where + ': no text (the game drops such a cue)')
		if '-->' in text:
			errors.append(where + ': text contains -->')
		if any(not line.strip() for line in text.split('\n')):
			errors.append(where + ': blank line inside the text')
		if '\r' in text:
			errors.append(where + ': carriage return in the text')
		if re.search(r'<(?!/?[A-Za-z][^<>]*>)', text):
			errors.append(where + ': a bare < in the text is read by the game as a tag; write &lt;')
		speaker = c.get('speaker') or ''
		if not isinstance(c.get('text', ''), str) or not isinstance(speaker, str):
			errors.append(where + ': text and speaker must be strings')
			continue
		for key in ('id', 'settings'):
			v = c.get(key)
			if v is not None and (not isinstance(v, str) or '\n' in v or '\r' in v or (key == 'id' and '-->' in v)):
				errors.append(where + ': bad ' + key)
		if not all(isinstance(b, str) for b in (c.get('pre') or [])):
			errors.append(where + ': bad preceding blocks')
		if any(ch in speaker for ch in '<>\n'):
			errors.append(where + ': speaker contains < > or a line break')
	return errors


def write_vtt(doc):
	out = [doc.get('header') or 'WEBVTT']
	for c in doc['cues']:
		for block in c.get('pre') or []:
			out.append(block)
		start, end = int(round(c['start'])), int(round(c['end']))
		raw_start, raw_end = c.get('startRaw'), c.get('endRaw')
		if raw_start is None or parse_time_safe(raw_start) != start:
			raw_start = format_time(start)
		if raw_end is None or parse_time_safe(raw_end) != end:
			raw_end = format_time(end)
		arrow = raw_start + ' --> ' + raw_end
		if c.get('settings'):
			arrow += ' ' + c['settings']
		original = c.get('arrow')
		if original and '-->' in original:
			left, right = original.split('-->', 1)
			rparts = right.strip().split(None, 1)
			if (left.strip() == raw_start and rparts and rparts[0] == raw_end
					and (rparts[1] if len(rparts) > 1 else '') == (c.get('settings') or '')):
				arrow = original
		lines = []
		if c.get('id'):
			lines.append(c['id'])
		lines.append(arrow)
		speaker = (c.get('speaker') or '').strip()
		body = (c.get('text') or '').split('\n')
		if speaker:
			tag = '<v ' + speaker + '>'
			raw = c.get('speakerRaw')
			if raw and SPEAKER_RE.match(raw) and (SPEAKER_RE.match(raw).group(1) or '').strip() == speaker:
				tag = raw
			body[0] = tag + body[0]
		lines.extend(body)
		out.append('\n'.join(lines))
	out.extend(doc.get('tail') or [])
	text = '\n\n'.join(out)
	if doc.get('finalNewline', True):
		text += '\n'
	if doc.get('bom'):
		text = '\ufeff' + text
	return text


def parse_time_safe(text):
	try:
		return parse_time(text)
	except ValueError:
		return None


# ---------------------------------------------------------------------------- REVIEW.md

def parse_review(path):
	entries = {}
	if not os.path.isfile(path):
		return entries
	name = None
	with open(path, encoding='utf-8') as f:
		for line in f:
			line = line.rstrip('\n')
			if line.startswith('## '):
				name = line[3:].strip()
				continue
			if not name or not line.startswith('|') or line.startswith('| Time') or line.startswith('| ---'):
				continue
			cells = [c.strip().replace('\\|', '|') for c in re.split(r'(?<!\\)\|', line.strip())[1:-1]]
			if len(cells) < 4:
				continue
			time_text = cells[0]
			ms = parse_time_safe(time_text)
			if ms is None:
				continue
			lst = entries.setdefault(name.upper(), [])
			ordinal = sum(1 for e in lst if e['time'] == time_text)
			lst.append({
				'key': '%s|%s|%d' % (name.upper(), time_text, ordinal),
				'time': time_text, 'ms': ms, 'speaker': cells[1], 'text': cells[2],
				'doubt': ' | '.join(cells[3:]),
			})
	return entries


# ---------------------------------------------------------------------------- full review

def cue_keys(cues):
	"""Key of each cue for the check marks: its start as hh:mm:ss.mmm and its rank among cues with that start."""
	seen = {}
	keys = []
	for c in cues:
		t = format_time(c['start'])
		n = seen.get(t, 0)
		seen[t] = n + 1
		keys.append('%s|%d' % (t, n))
	return keys


def check_matches(entry, cue):
	"""A check mark counts only while the cue still has the speaker and text it was checked with."""
	return bool(isinstance(entry, dict) and entry.get('checked')
		and (entry.get('speaker') or '') == (cue.get('speaker') or '') and (entry.get('text') or '') == (cue.get('text') or ''))


def proposal_start_ms(value):
	"""Candidate start times in ms for a proposal's start: 'hh:mm:ss.mmm' text, or a number in seconds or in ms."""
	if isinstance(value, str):
		ms = parse_time_safe(value)
		if ms is not None:
			return [ms]
		try:
			return [int(round(float(value) * 1000))]
		except ValueError:
			return []
	if isinstance(value, bool) or not isinstance(value, (int, float)):
		return []
	return [int(round(value * 1000)), int(round(value))]


def norm_speaker(value):
	if value is None:
		return ''
	value = str(value).strip()
	return '' if value.lower() in ('', '-', 'none', 'no speaker', '(no speaker)', 'null') else value


def match_proposals(proposals, name, cues):
	"""Ties each proposal for this movie to a cue: by start time (within 80 ms) first, then by cue_index (0-based,
	then 1-based) when that cue has the proposal's current or proposed speaker. Returns copies with cue (index or
	None) and state: open (the cue still has the current speaker), done (it has the proposed one), differs, unmatched."""
	out = []
	for k, p in enumerate(proposals):
		if not isinstance(p, dict) or str(p.get('movie') or '').upper() != name:
			continue
		current, proposed = norm_speaker(p.get('current')), norm_speaker(p.get('proposed'))
		near = set()
		for ms in proposal_start_ms(p.get('start')):
			near.update(i for i, c in enumerate(cues) if abs(c['start'] - ms) <= 80)
		near = sorted(near, key=lambda i: (cues[i].get('speaker', '') not in (current, proposed), i))
		found = near[0] if near else None
		if found is None:
			idx = p.get('cue_index')
			if isinstance(idx, int) and not isinstance(idx, bool):
				for i in (idx, idx - 1):
					if 0 <= i < len(cues) and cues[i].get('speaker', '') in (current, proposed):
						found = i
						break
		if found is None:
			state = 'unmatched'
		elif current == proposed:
			state = 'done'
		elif cues[found].get('speaker', '') == current:
			state = 'open'
		elif cues[found].get('speaker', '') == proposed:
			state = 'done'
		else:
			state = 'differs'
		conf = p.get('confidence')
		out.append({
			'id': k, 'movie': name, 'start': p.get('start'), 'cue_index': p.get('cue_index'),
			'current': current, 'proposed': proposed, 'reason': str(p.get('reason') or ''),
			'confidence': conf if isinstance(conf, (int, float, str)) and not isinstance(conf, bool) else None,
			'cue': found, 'state': state,
		})
	return out


# ---------------------------------------------------------------------------- state

class State:
	def __init__(self, args):
		self.captions_root = os.path.abspath(args.captions_root)
		self.en_dir = os.path.join(self.captions_root, 'en')
		# The review's own files (history, REVIEW.md, ticks) live beside the tool, not in the game folder; a --captions-root of another
		# layout keeps them in that folder, as before.
		default_root = os.path.normcase(os.path.abspath(os.path.join(_SUN_GAME, 'Captions')))
		self.tool_root = os.path.abspath(args.tool_root) if args.tool_root else (
			os.path.abspath(os.path.join(HERE, '..', '_from_game')) if os.path.normcase(self.captions_root) == default_root else self.captions_root)
		os.makedirs(self.tool_root, exist_ok=True)
		self.history_dir = os.path.join(self.tool_root, '_history')
		self.review_path = os.path.join(self.tool_root, 'REVIEW.md')
		self.status_path = os.path.join(self.tool_root, 'review_status.json')
		self.proposals_path = os.path.join(self.tool_root, 'speaker_proposals.json')
		self.movie_root = os.path.abspath(args.movie_root)
		self.proxy_dir = os.path.abspath(args.proxy_dir)
		self.lock = threading.Lock()
		self.encode_locks = {}
		self.backed_up = set()
		self.encoder_used = None
		self.token = secrets.token_hex(16)
		self.movies = self.find_movies()
		self.durations = {}

	def find_movies(self):
		movies = {}
		for folder in FOLDERS:
			path = os.path.join(self.movie_root, folder)
			if not os.path.isdir(path):
				continue
			for file in sorted(os.listdir(path)):
				base, ext = os.path.splitext(file)
				if ext.lower() != '.mkv':
					continue
				name = base.upper()
				if name == 'INTRO' and folder in INTRO_NAMES:
					name = INTRO_NAMES[folder]
				if name in movies:
					movies[name]['alsoIn'].append(folder)
					continue
				movies[name] = {'name': name, 'folder': folder, 'alsoIn': [], 'source': os.path.join(path, file)}
		if os.path.isdir(self.en_dir):
			for file in os.listdir(self.en_dir):
				base, ext = os.path.splitext(file)
				if ext.lower() == '.vtt' and NAME_RE.match(base) and base.upper() not in movies:
					movies[base.upper()] = {'name': base.upper(), 'folder': '', 'alsoIn': [], 'source': None}
		return movies

	def movie(self, name):
		name = (name or '').upper()
		if not NAME_RE.match(name) or name not in self.movies:
			return None
		return self.movies[name]

	def vtt_path(self, name):
		if os.path.isdir(self.en_dir):
			for file in os.listdir(self.en_dir):
				if file.lower() == name.lower() + '.vtt':
					return os.path.join(self.en_dir, file)
		return os.path.join(self.en_dir, name + '.vtt')

	# durations come from ffprobe and are cached by source size and time
	def load_durations(self):
		cache_path = os.path.join(self.proxy_dir, 'durations.json')
		try:
			with open(cache_path, encoding='utf-8') as f:
				cache = json.load(f)
		except (OSError, ValueError):
			cache = {}
		todo = []
		for m in self.movies.values():
			if not m['source']:
				continue
			st = os.stat(m['source'])
			stamp = '%d:%d' % (st.st_size, int(st.st_mtime))
			hit = cache.get(m['source'])
			if hit and hit.get('stamp') == stamp:
				self.durations[m['name']] = hit['seconds']
			else:
				todo.append((m, stamp))

		def probe(item):
			m, stamp = item
			try:
				out = subprocess.run([FFPROBE, '-v', 'error', '-show_entries', 'format=duration', '-of', 'default=nw=1:nk=1', m['source']],
					capture_output=True, text=True, timeout=60, creationflags=NO_WINDOW).stdout.strip()
				return m, stamp, float(out)
			except (OSError, ValueError, subprocess.SubprocessError):
				return m, stamp, None

		if todo:
			with ThreadPoolExecutor(8) as pool:
				for m, stamp, seconds in pool.map(probe, todo):
					if seconds is not None:
						self.durations[m['name']] = seconds
						cache[m['source']] = {'stamp': stamp, 'seconds': seconds}
			os.makedirs(self.proxy_dir, exist_ok=True)
			with open(cache_path, 'w', encoding='utf-8') as f:
				json.dump(cache, f, indent=1)

	def load_status(self):
		try:
			with open(self.status_path, encoding='utf-8') as f:
				data = json.load(f)
			return data if isinstance(data, dict) else {}
		except (OSError, ValueError):
			return {}

	def save_status(self, data):
		tmp = self.status_path + '.tmp'
		with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
			json.dump(data, f, indent=1, ensure_ascii=False, sort_keys=True)
			f.write('\n')
		os.replace(tmp, self.status_path)

	def load_proposals(self):
		"""The list in speaker_proposals.json, or [] and a message when it is missing or unreadable."""
		if not os.path.isfile(self.proposals_path):
			return [], ''
		try:
			with open(self.proposals_path, encoding='utf-8-sig') as f:
				data = json.load(f)
		except (OSError, ValueError) as exc:
			return [], 'speaker_proposals.json could not be read: %s' % exc
		if isinstance(data, dict) and isinstance(data.get('proposals'), list):
			data = data['proposals']
		if not isinstance(data, list):
			return [], 'speaker_proposals.json does not hold a list'
		return data, ''

	def read_cues(self, name):
		path = self.vtt_path(name)
		if not os.path.isfile(path):
			return None
		with open(path, encoding='utf-8', newline='') as f:
			return parse_vtt(f.read())

	def load_checks(self, status=None):
		status = self.load_status() if status is None else status
		marks = status.get(CHECKS_KEY)
		return marks if isinstance(marks, dict) else {}

	def speakers(self):
		names = set(KNOWN_SPEAKERS)
		if os.path.isdir(self.en_dir):
			for file in os.listdir(self.en_dir):
				if file.lower().endswith('.vtt'):
					try:
						with open(os.path.join(self.en_dir, file), encoding='utf-8') as f:
							names.update(c['speaker'] for c in parse_vtt(f.read())['cues'] if c['speaker'])
					except (OSError, ValueError):
						pass
		proposals, _ = self.load_proposals()
		for p in proposals:
			if isinstance(p, dict):
				for n in (norm_speaker(p.get('proposed')), norm_speaker(p.get('current'))):
					if n and len(n) <= 40 and not any(ch in n for ch in '<>\n'):
						names.add(n)
		return sorted(names, key=str.lower)

	def save_checks(self, name, cues):
		"""Replaces the check marks of one movie with those of `cues` (start, speaker, text, checked)."""
		now = datetime.datetime.now().isoformat(timespec='seconds')
		with self.lock:
			data = self.load_status()
			all_checks = self.load_checks(data)
			old = all_checks.get(name) if isinstance(all_checks.get(name), dict) else {}
			marks = {}
			for key, c in zip(cue_keys(cues), cues):
				if not c.get('checked'):
					continue
				entry = {'checked': True, 'speaker': c.get('speaker') or '', 'text': c.get('text') or ''}
				prev = old.get(key)
				same = isinstance(prev, dict) and all(prev.get(k) == v for k, v in entry.items())
				entry['updated'] = prev.get('updated', now) if same else now
				marks[key] = entry
			if marks:
				all_checks[name] = marks
			else:
				all_checks.pop(name, None)
			if all_checks:
				data[CHECKS_KEY] = all_checks
			else:
				data.pop(CHECKS_KEY, None)
			self.save_status(data)
		return marks

	def movie_list(self):
		review = parse_review(self.review_path)
		status = self.load_status()
		all_checks = self.load_checks(status)
		proposals, _ = self.load_proposals()
		rows = []
		for name in sorted(self.movies):
			m = self.movies[name]
			path = self.vtt_path(name)
			cues = 0
			checked = 0
			open_props = 0
			has = os.path.isfile(path)
			if has:
				try:
					with open(path, encoding='utf-8') as f:
						cue_list = parse_vtt(f.read())['cues']
					cues = len(cue_list)
					marks = all_checks.get(name) if isinstance(all_checks.get(name), dict) else {}
					checked = sum(1 for key, c in zip(cue_keys(cue_list), cue_list) if check_matches(marks.get(key), c))
					open_props = sum(1 for p in match_proposals(proposals, name, cue_list) if p['state'] in ('open', 'differs'))
				except (OSError, ValueError):
					cues = -1
			entries = review.get(name, [])
			open_count = sum(1 for e in entries if not status.get(e['key'], {}).get('resolved'))
			rows.append({
				'name': name, 'folder': m['folder'], 'alsoIn': m['alsoIn'], 'playable': bool(m['source']),
				'duration': self.durations.get(name), 'hasCaptions': has, 'cues': cues,
				'reviewEntries': len(entries), 'openReview': open_count, 'checked': checked, 'openProposals': open_props,
				'proxyReady': os.path.isfile(self.proxy_path(name)),
			})
		return rows

	# ------------------------------------------------------------------------ proxies

	def proxy_path(self, name):
		return os.path.join(self.proxy_dir, name + '.mp4')

	def peaks_path(self, name):
		return os.path.join(self.proxy_dir, name + '.peaks.json')

	def ensure_proxy(self, name):
		m = self.movies[name]
		if not m['source']:
			raise RuntimeError('no movie file for ' + name)
		with self.lock:
			lock = self.encode_locks.setdefault(name, threading.Lock())
		with lock:
			os.makedirs(self.proxy_dir, exist_ok=True)
			out = self.proxy_path(name)
			if not os.path.isfile(out) or os.path.getmtime(out) < os.path.getmtime(m['source']):
				tmp = out + '.part.mp4'
				last_error = ''
				for encoder in (['h264_nvenc', '-preset', 'p5', '-rc', 'vbr', '-cq', '21', '-b:v', '0'],
						['h264_mf', '-b:v', '2500k']):
					cmd = [FFMPEG, '-hide_banner', '-loglevel', 'error', '-y', '-i', m['source'],
						'-map', '0:v:0', '-map', '0:a:0?', '-c:v'] + encoder + [
						'-pix_fmt', 'yuv420p', '-c:a', 'aac', '-ac', '1', '-b:a', '96k', '-movflags', '+faststart', tmp]
					result = subprocess.run(cmd, capture_output=True, text=True, creationflags=NO_WINDOW, timeout=1800)
					if result.returncode == 0 and os.path.isfile(tmp) and os.path.getsize(tmp) > 0:
						os.replace(tmp, out)
						self.encoder_used = encoder[0]
						break
					last_error = result.stderr.strip()[-600:]
				else:
					if os.path.isfile(tmp):
						os.remove(tmp)
					raise RuntimeError('ffmpeg failed: ' + last_error)
			peaks = self.peaks_path(name)
			if not os.path.isfile(peaks):
				self.make_peaks(m['source'], peaks)

	def make_peaks(self, source, out, rate=100, sample_rate=8000):
		cmd = [FFMPEG, '-hide_banner', '-loglevel', 'error', '-i', source, '-vn', '-ac', '1', '-ar', str(sample_rate),
			'-f', 's16le', '-acodec', 'pcm_s16le', '-']
		raw = subprocess.run(cmd, capture_output=True, creationflags=NO_WINDOW, timeout=600).stdout
		samples = array.array('h')
		samples.frombytes(raw[:len(raw) // 2 * 2])
		if sys.byteorder != 'little':
			samples.byteswap()
		step = sample_rate // rate
		values = []
		for i in range(0, len(samples), step):
			chunk = samples[i:i + step]
			values.append(max(max(chunk), -min(chunk)))
		top = max(values) if values else 1
		top = top or 1
		data = {'rate': rate, 'peaks': [round(v * 255 / top) for v in values]}
		tmp = out + '.tmp'
		with open(tmp, 'w', encoding='utf-8') as f:
			json.dump(data, f, separators=(',', ':'))
		os.replace(tmp, out)

	# ------------------------------------------------------------------------ saving

	def save_captions(self, name, doc):
		errors = check_cues(doc.get('cues') or [])
		header = doc.get('header') or 'WEBVTT'
		if not isinstance(header, str) or not header.startswith('WEBVTT'):
			errors.append('header must start with WEBVTT')
		tail = doc.get('tail') or []
		if not isinstance(tail, list) or not all(isinstance(b, str) for b in tail):
			errors.append('bad trailing blocks')
		if errors:
			return errors
		doc['cues'] = sorted(doc['cues'], key=lambda c: (c['start'], c['end']))
		text = write_vtt(doc)
		path = self.vtt_path(name)
		if os.path.commonpath([os.path.abspath(path), self.en_dir]) != self.en_dir:
			return ['refused: path outside the caption folder']
		os.makedirs(self.en_dir, exist_ok=True)
		with self.lock:
			if os.path.isfile(path) and name not in self.backed_up:
				os.makedirs(self.history_dir, exist_ok=True)
				stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
				shutil.copy2(path, os.path.join(self.history_dir, '%s.%s.vtt' % (name, stamp)))
			self.backed_up.add(name)
			tmp = path + '.tmp'
			with open(tmp, 'wb') as f:
				f.write(text.encode('utf-8'))
			os.replace(tmp, path)
		return []


# ---------------------------------------------------------------------------- HTTP

class Server(ThreadingHTTPServer):
	allow_reuse_address = False


class Handler(BaseHTTPRequestHandler):
	server_version = 'CaptionReview/1'
	state = None

	def log_message(self, fmt, *args):
		if self.state.verbose:
			sys.stderr.write('%s %s\n' % (self.address_string(), fmt % args))

	def host_ok(self):
		host = (self.headers.get('Host') or '').rsplit(':', 1)[0].strip('[]').lower()
		if host not in ('127.0.0.1', 'localhost'):
			return False
		origin = self.headers.get('Origin')
		if origin and urlsplit(origin).netloc.lower() != (self.headers.get('Host') or '').lower():
			return False
		return True

	def send_json(self, data, code=200):
		body = json.dumps(data, ensure_ascii=False).encode('utf-8')
		self.send_response(code)
		self.send_header('Content-Type', 'application/json; charset=utf-8')
		self.send_header('Content-Length', str(len(body)))
		self.send_header('Cache-Control', 'no-store')
		self.end_headers()
		self.wfile.write(body)

	def fail(self, code, message):
		self.send_json({'error': message}, code)

	def read_json(self):
		length = int(self.headers.get('Content-Length') or 0)
		if length <= 0 or length > 5_000_000:
			raise ValueError('bad length')
		if 'application/json' not in (self.headers.get('Content-Type') or ''):
			raise ValueError('expected application/json')
		return json.loads(self.rfile.read(length).decode('utf-8'))

	def route(self):
		parts = [unquote(p) for p in urlsplit(self.path).path.split('/') if p]
		return parts

	def do_GET(self):
		self.handle_get(head=False)

	def do_HEAD(self):
		self.handle_get(head=True)

	def handle_get(self, head):
		if not self.host_ok():
			return self.fail(403, 'host not allowed')
		parts = self.route()
		st = self.state
		try:
			if not parts or parts == ['index.html']:
				return self.send_page(head)
			if parts == ['api', 'movies']:
				return self.send_json({'movies': st.movie_list(), 'captionsRoot': st.captions_root})
			if parts == ['api', 'status']:
				return self.send_json(st.load_status())
			if parts == ['api', 'links']:
				url, running = other_tool_url('sound-assign', SOUND_DEFAULT)
				return self.send_json({'url': url, 'running': running, 'label': 'Sound assignment'})
			if parts == ['api', 'speakers']:
				return self.send_json({'speakers': st.speakers()})
			if parts == ['api', 'proposals']:
				proposals, problem = st.load_proposals()
				return self.send_json({'proposals': proposals, 'problem': problem, 'path': st.proposals_path})
			if len(parts) >= 3 and parts[0] == 'api':
				m = st.movie(parts[2])
				if m is None:
					return self.fail(404, 'unknown movie')
				name = m['name']
				kind = parts[1]
				if kind == 'captions' and len(parts) == 3:
					doc = st.read_cues(name)
					exists = doc is not None
					if doc is None:
						doc = {'header': 'WEBVTT', 'cues': [], 'tail': [], 'finalNewline': True, 'bom': False}
					all_checks = st.load_checks()
					marks = all_checks.get(name) if isinstance(all_checks.get(name), dict) else {}
					proposals, problem = st.load_proposals()
					return self.send_json({'name': name, 'exists': exists, 'doc': doc, 'checks': marks,
						'proposals': match_proposals(proposals, name, doc['cues']), 'proposalProblem': problem})
				if kind == 'review' and len(parts) == 3:
					entries = parse_review(st.review_path).get(name, [])
					status = st.load_status()
					for e in entries:
						s = status.get(e['key'], {})
						e['resolved'] = bool(s.get('resolved'))
						e['note'] = s.get('note', '')
					return self.send_json({'name': name, 'entries': entries})
				if kind == 'movie' and len(parts) == 4:
					if not m['source']:
						return self.fail(404, 'no movie file')
					if parts[3] == 'prepare':
						st.ensure_proxy(name)
						return self.send_json({'ok': True, 'encoder': st.encoder_used})
					if parts[3] == 'video.mp4':
						st.ensure_proxy(name)
						return self.send_file(st.proxy_path(name), 'video/mp4', head, ranged=True)
					if parts[3] == 'peaks':
						st.ensure_proxy(name)
						return self.send_file(st.peaks_path(name), 'application/json', head)
			return self.fail(404, 'not found')
		except (ConnectionError, BrokenPipeError):
			pass
		except Exception as exc:
			try:
				self.fail(500, str(exc))
			except OSError:
				pass

	def send_page(self, head):
		with open(os.path.join(HERE, 'index.html'), encoding='utf-8') as f:
			page = f.read().replace('__REVIEW_TOKEN__', self.state.token).encode('utf-8')
		self.send_response(200)
		self.send_header('Content-Type', 'text/html; charset=utf-8')
		self.send_header('Content-Length', str(len(page)))
		self.send_header('Cache-Control', 'no-store')
		self.end_headers()
		if not head:
			self.wfile.write(page)

	def send_file(self, path, ctype, head, ranged=False):
		size = os.path.getsize(path)
		start, end = 0, size - 1
		code = 200
		header = self.headers.get('Range') if ranged else None
		if header:
			m = re.match(r'^bytes=(\d*)-(\d*)$', header.strip())
			if not m or (not m.group(1) and not m.group(2)):
				self.send_response(416)
				self.send_header('Content-Range', 'bytes */%d' % size)
				self.end_headers()
				return
			if m.group(1):
				start = int(m.group(1))
				if m.group(2):
					end = min(int(m.group(2)), size - 1)
			else:
				start = max(0, size - int(m.group(2)))
			if start >= size or start > end:
				self.send_response(416)
				self.send_header('Content-Range', 'bytes */%d' % size)
				self.end_headers()
				return
			code = 206
		self.send_response(code)
		self.send_header('Content-Type', ctype)
		self.send_header('Content-Length', str(end - start + 1))
		if ranged:
			self.send_header('Accept-Ranges', 'bytes')
		if code == 206:
			self.send_header('Content-Range', 'bytes %d-%d/%d' % (start, end, size))
		self.send_header('Cache-Control', 'no-cache')
		self.end_headers()
		if head:
			return
		with open(path, 'rb') as f:
			f.seek(start)
			left = end - start + 1
			while left > 0:
				chunk = f.read(min(262144, left))
				if not chunk:
					break
				self.wfile.write(chunk)
				left -= len(chunk)

	def do_PUT(self):
		if not self.host_ok():
			return self.fail(403, 'host not allowed')
		if not secrets.compare_digest((self.headers.get('X-Review-Token') or '').encode(), self.state.token.encode()):
			return self.fail(403, 'bad token')
		parts = self.route()
		st = self.state
		try:
			body = self.read_json()
		except (ValueError, UnicodeDecodeError) as exc:
			return self.fail(400, str(exc))
		try:
			if len(parts) == 3 and parts[0] == 'api' and parts[1] == 'captions':
				m = st.movie(parts[2])
				if m is None:
					return self.fail(404, 'unknown movie')
				doc = body.get('doc') if isinstance(body, dict) else None
				if not isinstance(doc, dict) or not isinstance(doc.get('cues'), list):
					return self.fail(400, 'expected {"doc": {"cues": [...]}}')
				errors = st.save_captions(m['name'], doc)
				if errors:
					return self.send_json({'ok': False, 'errors': errors}, 422)
				with open(st.vtt_path(m['name']), encoding='utf-8', newline='') as f:
					saved = parse_vtt(f.read())
				return self.send_json({'ok': True, 'doc': saved})
			if len(parts) == 3 and parts[0] == 'api' and parts[1] == 'checks':
				m = st.movie(parts[2])
				if m is None:
					return self.fail(404, 'unknown movie')
				cues = body.get('cues') if isinstance(body, dict) else None
				if not isinstance(cues, list) or len(cues) > 8000:
					return self.fail(400, 'expected {"cues": [{"start", "speaker", "text", "checked"}]}')
				clean = []
				for c in cues:
					if (not isinstance(c, dict) or isinstance(c.get('start'), bool) or not isinstance(c.get('start'), (int, float))
							or not isinstance(c.get('speaker') or '', str) or not isinstance(c.get('text') or '', str)):
						return self.fail(400, 'bad cue in checks')
					clean.append({'start': c['start'], 'speaker': c.get('speaker') or '', 'text': c.get('text') or '',
						'checked': bool(c.get('checked'))})
				clean.sort(key=lambda c: c['start'])
				marks = st.save_checks(m['name'], clean)
				return self.send_json({'ok': True, 'checked': len(marks)})
			if len(parts) == 2 and parts[0] == 'api' and parts[1] == 'status':
				key = body.get('key') if isinstance(body, dict) else None
				if not isinstance(key, str) or '|' not in key or len(key) > 200:
					return self.fail(400, 'bad key')
				name = key.split('|', 1)[0]
				if st.movie(name) is None:
					return self.fail(404, 'unknown movie')
				with st.lock:
					data = st.load_status()
					entry = data.get(key, {})
					if 'resolved' in body:
						entry['resolved'] = bool(body['resolved'])
					if 'note' in body:
						entry['note'] = str(body['note'])[:4000]
					entry['updated'] = datetime.datetime.now().isoformat(timespec='seconds')
					if not entry.get('resolved') and not entry.get('note'):
						data.pop(key, None)
					else:
						data[key] = entry
					st.save_status(data)
				return self.send_json({'ok': True, 'entry': data.get(key, {})})
			return self.fail(404, 'not found')
		except Exception as exc:
			return self.fail(500, str(exc))


def free_port(start):
	for port in range(start, start + 50):
		with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
			try:
				s.bind(('127.0.0.1', port))
				return port
			except OSError:
				continue
	raise SystemExit('no free port from %d' % start)


def main():
	ap = argparse.ArgumentParser(description='Review and edit the cutscene captions in a browser.')
	ap.add_argument('--port', type=int, default=8765, help='first port to try (default 8765)')
	ap.add_argument('--captions-root', default=os.path.join(_SUN_GAME, 'Captions'),
		help="folder holding en/ (default the game's Captions folder)")
	ap.add_argument('--tool-root', default='',
		help="folder for REVIEW.md, review_status.json and _history/ (default modernization/tools/captions/_from_game, or the captions root when that is not the game's)")
	ap.add_argument('--movie-root', default=os.path.join(_SUN_MEDIA, 'cutscenes', 'lossless'))
	ap.add_argument('--proxy-dir', default=os.path.join(_SUN_MEDIA, 'cutscenes', '_review_proxy'))
	ap.add_argument('--prepare', action='store_true', help='make every proxy and waveform, then exit')
	ap.add_argument('--no-browser', action='store_true', help='do not open the browser')
	ap.add_argument('--verbose', action='store_true', help='log every request')
	args = ap.parse_args()

	if not os.path.isfile(FFMPEG):
		raise SystemExit('ffmpeg not found at ' + FFMPEG)
	state = State(args)
	state.verbose = args.verbose
	print('Captions: ' + state.en_dir)
	print('Movies:   %d found under %s' % (len(state.movies), state.movie_root))
	print('Reading movie lengths...')
	state.load_durations()

	if args.prepare:
		names = [n for n in sorted(state.movies) if state.movies[n]['source']]
		for i, name in enumerate(names, 1):
			print('[%d/%d] %s' % (i, len(names), name), flush=True)
			state.ensure_proxy(name)
		print('Done. Proxies in ' + state.proxy_dir)
		return

	Handler.state = state
	port = free_port(args.port)
	server = Server(('127.0.0.1', port), Handler)
	server.daemon_threads = True
	url = 'http://127.0.0.1:%d/' % port
	print('Caption review running at ' + url)
	default_run = os.path.normcase(os.path.abspath(args.captions_root)) == os.path.normcase(os.path.join(SUN, 'Captions'))
	if default_run:
		announce('caption-review', url)
	print('Close this window or press Ctrl+C to stop.')
	if not args.no_browser:
		threading.Timer(0.5, lambda: webbrowser.open(url)).start()
	try:
		server.serve_forever()
	except KeyboardInterrupt:
		pass
	finally:
		if default_run:
			withdraw('caption-review')
		server.server_close()


if __name__ == '__main__':
	main()
