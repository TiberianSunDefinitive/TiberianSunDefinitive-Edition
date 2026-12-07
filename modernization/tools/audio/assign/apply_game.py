"""The "Apply to the game" step of the sound assignment tool: makes the saved choices, rebuilds the archives whose source
changed and installs them in the game folder, then sums it up in one line.

Used by assign_sounds.py (POST /api/apply). Each step is a function so a test can run it on scratch folders.

The choices are written to game-src before the archives are packed. When the pack or the install does not finish (a pack
error, the game started meanwhile, a locked archive), the archives still owed are kept in a pending record
(`pending.json` beside the builds) until an install succeeds, so the next Apply rebuilds and installs them even though
game-src already holds every choice.
"""

import contextlib
import datetime
import io
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
	sys.path.insert(0, HERE)
import assign_data as A  # noqa: E402

PACK = os.path.normpath(os.path.join(HERE, '..', '..', 'mix', 'pack_game_data.py'))


def archives_touched(paths, data_src):
	"""The archive names (EXPAND99.MIX and so on) whose game-src folder holds one of the paths, sorted."""
	names = set()
	root = os.path.abspath(data_src)
	for p in paths:
		try:
			rel = os.path.relpath(os.path.abspath(p), root)
		except ValueError:
			continue
		if rel.startswith('..') or os.path.isabs(rel):
			continue
		top = rel.split(os.sep, 1)[0]
		if top and top != '.':
			names.add(top.upper() + '.MIX')
	return sorted(names)


def game_running(sun):
	"""True when Game.exe in the game folder is running: Windows refuses to open a running program for writing.
	Nothing is written."""
	exe = os.path.join(sun, 'Game.exe')
	if not os.path.isfile(exe):
		return False
	try:
		with open(exe, 'r+b'):
			return False
	except PermissionError:
		return True
	except OSError:
		return False


def _same_dir(a, b):
	return os.path.normcase(os.path.abspath(a)) == os.path.normcase(os.path.abspath(b))


def pending_read(path, sun):
	"""The archive names an earlier Apply wrote to game-src but did not install in this game folder, sorted."""
	try:
		with open(path, encoding='utf-8') as f:
			data = json.load(f)
	except (OSError, ValueError):
		return []
	if not isinstance(data, dict) or not _same_dir(str(data.get('game', '')), sun):
		return []
	return sorted({str(n).upper() for n in data.get('archives', []) if str(n).upper().endswith('.MIX')})


def pending_write(path, sun, archives):
	"""Records the archives still owed to the game folder; an empty list removes the record."""
	if not archives:
		with contextlib.suppress(FileNotFoundError):
			os.remove(path)
		return
	os.makedirs(os.path.dirname(path), exist_ok=True)
	tmp = path + '.tmp'
	with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
		json.dump({'game': os.path.abspath(sun), 'archives': sorted(set(archives))}, f, indent=1)
	os.replace(tmp, path)


def summary(ini_lines, ini_files, copies, archives, installed, stale):
	"""The one result line the page shows."""
	if not ini_lines and not copies and not archives:
		return 'Nothing to apply: the game already plays every saved choice.'
	parts = []
	if ini_lines:
		parts.append('%d INI line%s in %d file%s' % (ini_lines, '' if ini_lines == 1 else 's', ini_files, '' if ini_files == 1 else 's'))
	if copies:
		parts.append('%d sound file%s' % (copies, '' if copies == 1 else 's'))
	if parts:
		line = 'Applied ' + ' and '.join(parts) + '.'
	else:
		line = 'No new choices; the last Apply had not finished installing.'
	if archives:
		names = ', '.join(archives)
		line += (' Rebuilt and installed %s.' % names) if installed else (' Rebuilt %s but did not install %s.' % (names, 'it' if len(archives) == 1 else 'them'))
	if stale:
		line += ' Loose copies in the game folder hide the packed ones: ' + ', '.join(stale) + '.'
	if not archives or installed:
		line += ' Start the game to hear it.'
	return line


def pack(data_src, build_dir, archives, stock_dir):
	"""Runs pack_game_data.py for the named archives into build_dir; returns (ok, output)."""
	cmd = [sys.executable, '-I', PACK, '--src', data_src, '--out', build_dir, '--stock-dir', stock_dir]
	for n in archives:
		cmd += ['--archive', n]
	run = subprocess.run(cmd, capture_output=True, text=True, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
	return run.returncode == 0, (run.stdout or '') + (run.stderr or '')


def install(build_dir, sun, archives, backup_dir):
	"""Moves each named archive in the game folder to backup_dir (a move, so hard links to the old file keep it) and
	copies the rebuilt one in."""
	os.makedirs(backup_dir, exist_ok=True)
	for n in archives:
		new = os.path.join(build_dir, n)
		old = os.path.join(sun, n)
		# Copy first under a temporary name, so a failed copy leaves the installed archive in place.
		tmp = old + '.apply-new'
		shutil.copy2(new, tmp)
		kept = os.path.join(backup_dir, n)
		moved = False
		try:
			if os.path.isfile(old):
				shutil.move(old, kept)
				moved = True
			os.replace(tmp, old)
		except OSError:
			if moved and not os.path.exists(old):
				shutil.move(kept, old)
			raise
		finally:
			with contextlib.suppress(OSError):
				os.remove(tmp)


def apply_to_game(doc, sun, game, history_dir, build_root, backup_root, packer=pack, pending_path=None):
	"""Makes the saved choices, rebuilds and installs the archives they touched, and any an earlier Apply left
	uninstalled (pending_path, default build_root/pending.json). Returns {ok, line, log}."""
	import apply_assignments
	if pending_path is None:
		pending_path = os.path.join(build_root, 'pending.json')
	if game_running(sun):
		return {'ok': False, 'line': 'Not applied: the game is running from ' + sun + '. Close it and press Apply again.', 'log': ''}
	owed = pending_read(pending_path, sun)
	if hasattr(game, 'apply_excluded_clips'):
		game.apply_excluded_clips(doc.get('excluded_clips'))
	plan = apply_assignments.plan_doc(doc, sun, game)
	ini_files = sorted({o[0] for o in plan.ops})
	ini_lines = sum(1 for o in plan.ops if o[1] in ('set', 'delete', 'section', 'list'))
	copies = len(plan.copies) + len(plan.replaces)
	if not ini_lines and not copies and not owed:
		return {'ok': True, 'line': summary(0, 0, 0, [], False, []), 'log': ''}
	log = ''
	written = []
	if ini_lines or copies:
		out = io.StringIO()
		with contextlib.redirect_stdout(out):
			apply_assignments.write_plan(plan, history_dir)
		log = out.getvalue()
		if plan.notes:
			log += '\nnotes:\n' + '\n'.join('  %s: %s' % (k, t) for k, t in plan.notes) + '\n'
		written = [plan.files[f].path for f in ini_files] + [dst for src, dst in plan.copies + plan.replaces]
	archives = sorted(set(archives_touched([p for p in written if A.is_packed(p)], A.DATA_SRC)) | set(owed))
	# Game-src now differs from the installed archives until the install below succeeds.
	pending_write(pending_path, sun, archives)
	if owed:
		log += '\narchives left uninstalled by an earlier Apply: %s\n' % ', '.join(owed)
	installed = False
	if archives:
		stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
		build_dir = os.path.join(build_root, stamp)
		ok, text = packer(A.DATA_SRC, build_dir, archives, sun)
		log += '\n' + text
		if not ok:
			line = summary(ini_lines, len(ini_files), copies, archives, False, []) + ' The archive build reported a problem; see the log. Apply again rebuilds it.'
			return {'ok': False, 'line': line, 'log': log}
		if game_running(sun):
			return {'ok': False, 'line': summary(ini_lines, len(ini_files), copies, archives, False, []) + ' The game started meanwhile; close it and press Apply again.', 'log': log}
		try:
			install(build_dir, sun, archives, os.path.join(backup_root, stamp))
		except OSError as e:
			log += '\ninstall failed: %s\n' % e
			line = summary(ini_lines, len(ini_files), copies, archives, False, []) + ' Installing failed (%s); close whatever holds the archive and press Apply again.' % e.__class__.__name__
			return {'ok': False, 'line': line, 'log': log}
		pending_write(pending_path, sun, [])
		log += '\ninstalled %s in %s; the old ones are in %s\n' % (', '.join(archives), sun, os.path.join(backup_root, stamp))
		installed = True
	rels = sorted({A.data_rel(p, sun) for p in written if A.is_packed(p)})
	stale = [r for r in rels if os.path.exists(os.path.join(sun, r))]
	return {'ok': True, 'line': summary(ini_lines, len(ini_files), copies, archives, installed, stale), 'log': log}
