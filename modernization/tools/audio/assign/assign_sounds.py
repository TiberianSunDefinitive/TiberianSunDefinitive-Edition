"""Local browser tool for choosing which sounds each unit, structure and weapon plays.

Serves index.html on 127.0.0.1. Reads the live rules, SPATIAL.INI, CHATTER.INI, BUILDSEL.INI and the sound libraries,
plays any library sound (stock sounds decoded from the game archives on demand), and writes only assignments.json
beside this file, with copies in _history/, and the dated proposed_sound_changes_*.ini files of the Export button. Only the
Apply button (apply_game.py) writes game data. Standard library plus the pycryptodome the
project's AUD tools use. Run with `py -I assign_sounds.py`; see README.md beside this file.
"""

import argparse
import datetime
import json
import os
import secrets
import shutil
import socket
import sys
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlsplit

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
	sys.path.insert(0, HERE)
import assign_data as A  # noqa: E402
import assign_features as F  # noqa: E402

HISTORY_EVERY = 600  # seconds between history copies within one run
SUN = A.SUN


# ---- links between the sound assignment tool and the caption review tool: each running tool leaves its address in
# modernization/tools/_running/<name>.url (removed when it stops), so the other tool's page can link to it
RUN_DIR = os.path.join(A.MOD, 'tools', '_running')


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
CAPTION_DEFAULT = 'http://127.0.0.1:8765/'


class State:
	def __init__(self, args):
		self.sun = os.path.abspath(args.game_dir)
		self.out_path = os.path.abspath(args.out)
		self.history_dir = os.path.join(os.path.dirname(self.out_path), '_history')
		self.cache_dir = os.path.join(HERE, '_cache')
		self.token = secrets.token_hex(16)
		self.lock = threading.Lock()
		self.last_history = 0
		self.archives = A.Archives(self.sun)
		self.library = A.Library(self.sun, self.archives, self.cache_dir)
		self.audio_cache = {}
		self.audio_cache_bytes = 0
		self.apply_dir = os.path.abspath(args.apply_dir)
		self.reload()

	def reload(self):
		doc = self.load_doc()
		self.game = A.GameData(self.sun, self.archives).load(self.library, doc.get('excluded_clips'))

	def load_doc(self):
		try:
			with open(self.out_path, encoding='utf-8') as f:
				doc = json.load(f)
			if not isinstance(doc, dict) or not isinstance(doc.get('items'), dict):
				raise ValueError('not an assignments file')
			return doc
		except FileNotFoundError:
			return A.empty_doc()

	def rev(self):
		try:
			st = os.stat(self.out_path)
			return '%d:%d' % (st.st_size, st.st_mtime_ns)
		except OSError:
			return 'none'

	def _write_doc(self, clean):
		"""Writes clean to out_path atomically, keeping a history copy at most once per HISTORY_EVERY. Caller holds self.lock."""
		os.makedirs(os.path.dirname(self.out_path), exist_ok=True)
		now = time.time()
		if os.path.isfile(self.out_path) and now - self.last_history >= HISTORY_EVERY:
			os.makedirs(self.history_dir, exist_ok=True)
			stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
			shutil.copy2(self.out_path, os.path.join(self.history_dir, 'assignments.%s.json' % stamp))
			self.last_history = now
		tmp = self.out_path + '.tmp'
		try:
			with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
				json.dump(clean, f, indent=1, ensure_ascii=False)
				f.write('\n')
			os.replace(tmp, self.out_path)
		except BaseException:
			try:
				if os.path.exists(tmp):
					os.remove(tmp)
			except OSError:
				pass
			raise

	def save_doc(self, doc, rev):
		errors = A.check_doc(doc)
		if errors:
			return 422, {'ok': False, 'errors': errors}
		with self.lock:
			if rev != self.rev():
				return 409, {'ok': False, 'errors': ['assignments.json changed on disk since this page loaded it; reload the page']}
			disk_doc = self.load_doc()
			if 'excluded_clips' in doc:
				excl = A.clean_excluded_clips(doc.get('excluded_clips'))
			else:
				excl = A.clean_excluded_clips(disk_doc.get('excluded_clips'))
			clean = {'format': A.FORMAT, 'saved': datetime.datetime.now().isoformat(timespec='seconds'), 'items': {}}
			for key in sorted(doc['items']):
				it = doc['items'][key]
				slots = {s: list(v) for s, v in (it.get('slots') or {}).items()}
				note = it.get('note', '') or ''
				done = bool(it.get('done', False))
				if not slots and not note and not done:
					continue
				known = self.game.items.get(key)
				clean['items'][key] = {'kind': known['kind'] if known else '?', 'name': known['name'] if known else '',
					'note': note, 'done': done, 'slots': slots}
			if excl:
				clean['excluded_clips'] = excl
			self._write_doc(clean)
			self.game.apply_excluded_clips(excl)
			return 200, {'ok': True, 'rev': self.rev(), 'doc': clean}

	def set_voice_set_clip(self, voiceset, clip, excluded):
		"""Thread-safe read-modify-atomic-write toggle for one voice-set clip in excluded_clips."""
		err = A.check_voice_set_name(voiceset) or A.check_clip_name(clip)
		if err:
			return 422, {'ok': False, 'error': err}
		if not isinstance(excluded, bool):
			return 422, {'ok': False, 'error': 'excluded must be true or false'}
		vs_in = voiceset.strip()
		clip_name = A.canonical_clip_name(clip)
		stem = A.clip_stem(clip_name)
		if not stem:
			return 422, {'ok': False, 'error': 'bad clip name %r' % (clip,)}
		with self.lock:
			doc = self.load_doc()
			excl = A.clean_excluded_clips(doc.get('excluded_clips'))
			known_vs = {k.upper(): k for k in getattr(self.game, 'raw_voicesets', self.game.voicesets)}
			existing_vs = {k.upper(): k for k in excl}
			vs_key = known_vs.get(vs_in.upper()) or existing_vs.get(vs_in.upper()) or vs_in
			cur = []
			for k in list(excl):
				if k.upper() == vs_key.upper():
					cur.extend(excl.pop(k))
			kept = [c for c in cur if A.clip_stem(c) != stem]
			if excluded:
				kept.append(clip_name)
			if kept:
				excl[vs_key] = sorted(kept, key=str.lower)
			clean = dict(doc)
			clean['format'] = doc.get('format') or A.FORMAT
			clean['saved'] = datetime.datetime.now().isoformat(timespec='seconds')
			clean['items'] = doc.get('items', {})
			if excl:
				clean['excluded_clips'] = {k: excl[k] for k in sorted(excl, key=str.lower)}
			else:
				clean.pop('excluded_clips', None)
			self._write_doc(clean)
			self.game.apply_excluded_clips(excl)
			return 200, {
				'ok': True,
				'rev': self.rev(),
				'voiceset': vs_key,
				'clip': clip_name,
				'excluded': excluded,
				'excluded_clips': clean.get('excluded_clips', {}),
				'voiceset_summary': self.game.voiceset_summary().get(vs_key),
				'doc': clean,
			}

	def export(self):
		"""Writes the proposed INI fragment of the saved assignments file to a dated file beside it; returns (path, text)."""
		import apply_assignments
		with self.lock:
			doc = self.load_doc()
			self.game.apply_excluded_clips(doc.get('excluded_clips'))
			text = apply_assignments.export_text(doc, self.sun, self.game)
			folder = os.path.dirname(self.out_path)
			os.makedirs(folder, exist_ok=True)
			stamp = datetime.datetime.now().strftime('%Y-%m-%d_%H%M%S')
			path = os.path.join(folder, 'proposed_sound_changes_%s.ini' % stamp)
			n = 1
			while os.path.exists(path):
				n += 1
				path = os.path.join(folder, 'proposed_sound_changes_%s_%d.ini' % (stamp, n))
			with open(path, 'w', encoding='utf-8', newline='\n') as f:
				f.write(text)
		return path, text

	def apply(self):
		"""Makes the saved choices in the game data, rebuilds and installs the archives they touched (apply_game.py),
		then reads the game data again so the page shows the new state."""
		import apply_game
		with self.lock:
			doc = self.load_doc()
			result = apply_game.apply_to_game(doc, self.sun, self.game, os.path.join(self.history_dir, 'ini'),
				os.path.join(self.apply_dir, '_build', 'sound-apply'), os.path.join(self.apply_dir, '_archive', 'sound-apply'))
		if result.get('log'):
			self.reload()
		return result

	# ---- Renegade 1219 proposals: proposals.json (written by the match pass) and proposals_state.json (the owner's accept / reject marks).
	# The tool only records the marks; apply_proposals.py installs the accepted ones (with backups) and changes nothing unless run with --write.
	def proposals(self):
		try:
			with open(os.path.join(HERE, 'proposals.json'), encoding='utf-8') as f:
				data = json.load(f)
		except (OSError, ValueError):
			data = {'proposals': []}
		try:
			with open(os.path.join(HERE, 'proposals_state.json'), encoding='utf-8') as f:
				state = json.load(f)
		except (OSError, ValueError):
			state = {}
		return {'proposals': data.get('proposals', []), 'state': state, 'generated': data.get('generated', '')}

	def set_proposal(self, pid, status, note):
		if status not in ('accepted', 'rejected', 'open'):
			return 422, {'ok': False, 'error': 'status must be accepted, rejected or open'}
		known = {p['id'] for p in self.proposals()['proposals']}
		if pid not in known:
			return 422, {'ok': False, 'error': 'unknown proposal'}
		path = os.path.join(HERE, 'proposals_state.json')
		with self.lock:
			try:
				with open(path, encoding='utf-8') as f:
					state = json.load(f)
			except (OSError, ValueError):
				state = {}
			if status == 'open':
				state.pop(pid, None)
			else:
				state[pid] = {'status': status, 'note': note, 'at': datetime.datetime.now().isoformat(timespec='seconds')}
			tmp = path + '.tmp'
			with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
				json.dump(state, f, indent=1)
				f.write('\n')
			os.replace(tmp, path)
		return 200, {'ok': True, 'state': state}

	def audio(self, root, rel):
		key = root + ':' + rel
		with self.lock:
			hit = self.audio_cache.get(key)
		if hit:
			return hit
		got = self.library.audio(root, rel)
		if got:
			with self.lock:
				self.audio_cache[key] = got
				self.audio_cache_bytes += len(got[0])
				while self.audio_cache_bytes > 64 * 1024 * 1024 and self.audio_cache:
					old = next(iter(self.audio_cache))
					self.audio_cache_bytes -= len(self.audio_cache.pop(old)[0])
		return got


class Server(ThreadingHTTPServer):
	allow_reuse_address = False

	def server_bind(self):
		# On Windows a bind to 127.0.0.1:port succeeds even while another program listens on 0.0.0.0:port (the
		# usual case for a local server), and then takes that program's local connections. So the port is first
		# bound on all addresses, exclusively and without listening, which fails when anything holds it.
		if hasattr(socket, 'SO_EXCLUSIVEADDRUSE'):
			with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
				probe.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
				probe.bind(('0.0.0.0', self.server_address[1]))
			self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
		super().server_bind()


class Handler(BaseHTTPRequestHandler):
	server_version = 'AssignSounds/1'
	state = None
	verbose = False

	def log_message(self, fmt, *args):
		if self.verbose:
			sys.stderr.write('%s %s\n' % (self.address_string(), fmt % args))

	def host_ok(self):
		host = (self.headers.get('Host') or '').rsplit(':', 1)[0].strip('[]').lower()
		if host not in ('127.0.0.1', 'localhost'):
			return False
		origin = self.headers.get('Origin')
		if origin and urlsplit(origin).netloc.lower() != (self.headers.get('Host') or '').lower():
			return False
		return True

	def send_bytes(self, body, ctype, code=200, cache='no-store', head=False):
		self.send_response(code)
		self.send_header('Content-Type', ctype)
		self.send_header('Content-Length', str(len(body)))
		self.send_header('Cache-Control', cache)
		self.end_headers()
		if not head:
			self.wfile.write(body)

	def send_json(self, data, code=200):
		self.send_bytes(json.dumps(data, ensure_ascii=False).encode('utf-8'), 'application/json; charset=utf-8', code)

	def fail(self, code, message):
		self.send_json({'error': message}, code)

	def do_GET(self):
		self.handle_get(head=False)

	def do_HEAD(self):
		self.handle_get(head=True)

	def handle_get(self, head):
		if not self.host_ok():
			return self.fail(403, 'host not allowed')
		url = urlsplit(self.path)
		parts = [unquote(p) for p in url.path.split('/') if p]
		st = self.state
		try:
			if not parts or parts == ['index.html']:
				with open(os.path.join(HERE, 'index.html'), encoding='utf-8') as f:
					page = f.read().replace('__ASSIGN_TOKEN__', st.token).encode('utf-8')
				return self.send_bytes(page, 'text/html; charset=utf-8', head=head)
			if parts == ['api', 'items']:
				with st.lock:
					st.game.apply_excluded_clips(st.load_doc().get('excluded_clips'))
					g = st.game
					payload = {'items': list(g.items.values()), 'slotLabels': A.SLOT_LABELS,
						'kinds': F.FEATURE_KINDS, 'sources': g.sources, 'archiveError': st.archives.error, 'sun': st.sun}
				return self.send_json(payload)
			if parts == ['api', 'links']:
				url, running = other_tool_url('caption-review', CAPTION_DEFAULT)
				return self.send_json({'url': url, 'running': running, 'label': 'Caption review'})
			if parts == ['api', 'voicesets']:
				with st.lock:
					excl = st.load_doc().get('excluded_clips')
					return self.send_json({'voicesets': st.game.voiceset_summary(excl)})
			if parts == ['api', 'roots']:
				def _root_info(k, v):
					if k == 'renegade_acoustic':
						path = 'work/Reference/Voices/Renegade (grouped by acoustic_profiles/clip_acoustic_profiles.csv)'
						exists = bool(v[1] and os.path.isdir(v[1]) and os.path.isfile(A.ACOUSTIC_CSV))
					else:
						path = v[1] or ('OpenTS-src/code/vox.hh (names only)' if k == 'vox' else 'TIBSUN.MIX, expand01.mix')
						exists = k in ('stock', 'vox') or bool(v[1] and os.path.isdir(v[1]))
					return {'id': k, 'label': v[0], 'path': path, 'exists': exists}
				return self.send_json({'roots': [_root_info(k, v) for k, v in st.library.roots.items()]})
			if len(parts) == 3 and parts[:2] == ['api', 'library']:
				if parts[2] not in st.library.roots:
					return self.fail(404, 'unknown library')
				excl = st.load_doc().get('excluded_clips') if parts[2] == 'chatter' else None
				return self.send_json({'root': parts[2], 'files': st.library.listing(parts[2], excluded_clips=excl)})
			if len(parts) >= 4 and parts[:2] == ['api', 'audio']:
				root, rel = parts[2], '/'.join(parts[3:])
				got = st.audio(root, rel)
				if not got:
					return self.fail(404, 'no such sound')
				return self.send_bytes(got[0], got[1], cache='private, max-age=3600', head=head)
			if parts == ['api', 'proposals']:
				return self.send_json(st.proposals())
			if parts == ['api', 'assignments']:
				return self.send_json({'doc': st.load_doc(), 'rev': st.rev(), 'path': st.out_path})
			if parts == ['api', 'preview']:
				import apply_assignments
				with st.lock:
					doc = st.load_doc()
					st.game.apply_excluded_clips(doc.get('excluded_clips'))
					text = apply_assignments.plan_text(doc, st.sun, st.game)
				return self.send_json({'text': text})
			return self.fail(404, 'not found')
		except (ConnectionError, BrokenPipeError):
			pass
		except Exception as exc:
			try:
				self.fail(500, '%s: %s' % (type(exc).__name__, exc))
			except OSError:
				pass

	def do_PUT(self):
		if not self.host_ok():
			return self.fail(403, 'host not allowed')
		if not secrets.compare_digest((self.headers.get('X-Assign-Token') or '').encode(), self.state.token.encode()):
			return self.fail(403, 'bad token')
		parts = [unquote(p) for p in urlsplit(self.path).path.split('/') if p]
		if parts != ['api', 'assignments']:
			return self.fail(404, 'not found')
		try:
			length = int(self.headers.get('Content-Length') or 0)
			if length <= 0 or length > 20_000_000:
				raise ValueError('bad length')
			if 'application/json' not in (self.headers.get('Content-Type') or ''):
				raise ValueError('expected application/json')
			body = json.loads(self.rfile.read(length).decode('utf-8'))
		except (ValueError, UnicodeDecodeError) as exc:
			return self.fail(400, str(exc))
		if not isinstance(body, dict):
			return self.fail(400, 'expected {"doc": ..., "rev": ...}')
		try:
			code, result = self.state.save_doc(body.get('doc'), body.get('rev'))
			return self.send_json(result, code)
		except Exception as exc:
			return self.fail(500, '%s: %s' % (type(exc).__name__, exc))

	def do_POST(self):
		if not self.host_ok():
			return self.fail(403, 'host not allowed')
		if not secrets.compare_digest((self.headers.get('X-Assign-Token') or '').encode(), self.state.token.encode()):
			return self.fail(403, 'bad token')
		parts = [unquote(p) for p in urlsplit(self.path).path.split('/') if p]
		if parts == ['api', 'reload']:
			self.state.reload()
			return self.send_json({'ok': True})
		if parts == ['api', 'proposal']:
			try:
				length = int(self.headers.get('Content-Length') or 0)
				body = json.loads(self.rfile.read(length).decode('utf-8')) if 0 < length < 100000 else None
			except (ValueError, UnicodeDecodeError):
				body = None
			if not isinstance(body, dict):
				return self.fail(400, 'expected {"id": ..., "status": ...}')
			code, result = self.state.set_proposal(str(body.get('id', '')), str(body.get('status', '')), str(body.get('note', ''))[:500])
			return self.send_json(result, code)
		if parts == ['api', 'voice_set_clip']:
			try:
				length = int(self.headers.get('Content-Length') or 0)
				body = json.loads(self.rfile.read(length).decode('utf-8')) if 0 < length < 100000 else None
			except (ValueError, UnicodeDecodeError):
				body = None
			if not isinstance(body, dict):
				return self.fail(400, 'expected {"voiceset": ..., "clip": ..., "excluded": true|false}')
			vs = body.get('voiceset') if 'voiceset' in body else (body.get('voice_set') if 'voice_set' in body else body.get('set'))
			clip = body.get('clip')
			if (vs is None or clip is None) and isinstance(body.get('ref'), str):
				ref = body['ref']
				if ref.startswith('chatter:') and '/' in ref[8:]:
					vs, clip = ref[8:].split('/', 1)
			if 'excluded' in body:
				excluded = body.get('excluded')
			elif body.get('action') in ('exclude', 'remove'):
				excluded = True
			elif body.get('action') in ('restore', 'include'):
				excluded = False
			else:
				excluded = None
			try:
				code, result = self.state.set_voice_set_clip(vs, clip, excluded)
			except Exception as exc:
				return self.fail(500, '%s: %s' % (type(exc).__name__, exc))
			return self.send_json(result, code)
		if parts == ['api', 'export']:
			try:
				path, text = self.state.export()
			except Exception as exc:
				return self.fail(500, '%s: %s' % (type(exc).__name__, exc))
			return self.send_json({'ok': True, 'path': path, 'lines': text.count('\n'), 'text': text})
		if parts == ['api', 'apply']:
			try:
				result = self.state.apply()
			except Exception as exc:
				return self.send_json({'ok': False, 'line': 'Not applied: %s: %s' % (type(exc).__name__, exc), 'log': ''}, 500)
			return self.send_json(result, 200 if result.get('ok') else 409)
		return self.fail(404, 'not found')


def open_server(start):
	"""The server on the first port from `start` that no other program holds (bound directly, so no other program
	can take the port between a test and the real bind)."""
	for port in range(start, start + 50):
		try:
			return Server(('127.0.0.1', port), Handler), port
		except OSError:
			continue
	raise SystemExit('no free port from %d' % start)


def main():
	ap = argparse.ArgumentParser(description='Choose unit, structure and weapon sounds in a browser.')
	ap.add_argument('--port', type=int, default=8775, help='first port to try (default 8775)')
	ap.add_argument('--game-dir', default=A.SUN, help='game folder to read (default the game folder of modernization/paths.json)')
	ap.add_argument('--data-src', default=A.DATA_SRC, help='editable source of the packed game data (default <dev>/game-src)')
	ap.add_argument('--out', default=os.path.join(HERE, 'assignments.json'), help='assignments file to read and write')
	ap.add_argument('--apply-dir', default=A.DIST, help='folder for the archives Apply builds (_build/sound-apply) and the ones it replaces (_archive/sound-apply); default the dist folder')
	ap.add_argument('--no-browser', action='store_true', help='do not open the browser')
	ap.add_argument('--verbose', action='store_true', help='log every request')
	args = ap.parse_args()

	default_src = os.path.normcase(os.path.abspath(args.data_src)) == os.path.normcase(A.DATA_SRC)
	A.set_data_src(args.data_src)
	state = State(args)
	Handler.state = state
	Handler.verbose = args.verbose
	print('Game folder: ' + state.sun)
	print('Data source: ' + A.DATA_SRC + ('' if os.path.isdir(A.DATA_SRC) else '  (missing: packed project files are not shown)'))
	stale = A.stale_loose(state.sun, ['YRPARITY.INI', 'CHATTER.INI', 'BUILDSEL.INI', 'SPATIAL.INI', 'art.ini', 'Chatter', 'Ambient', 'BuildingSounds', 'Speech'])
	if stale:
		print('Loose in the game folder and also packed (the loose copy wins in the game and here): ' + ', '.join(stale))
	print('Items:       %d units, structures, weapons and features' % len(state.game.items))
	print('Saves to:    ' + state.out_path)
	if state.archives.error:
		print('Stock sounds unavailable: ' + state.archives.error)
	threading.Thread(target=lambda: [state.library.listing(r) for r in state.library.roots], daemon=True).start()

	server, port = open_server(args.port)
	server.daemon_threads = True
	url = 'http://127.0.0.1:%d/' % port
	print('Sound assignment running at ' + url, flush=True)
	default_run = os.path.normcase(state.out_path) == os.path.normcase(os.path.join(HERE, 'assignments.json')) and state.sun == os.path.abspath(A.SUN) and default_src
	if default_run:
		announce('sound-assign', url)
	print('Close this window or press Ctrl+C to stop.', flush=True)
	if not args.no_browser:
		threading.Timer(0.5, lambda: webbrowser.open(url)).start()
	try:
		server.serve_forever()
	except KeyboardInterrupt:
		pass
	finally:
		if default_run:
			withdraw('sound-assign')
		server.server_close()


if __name__ == '__main__':
	main()
