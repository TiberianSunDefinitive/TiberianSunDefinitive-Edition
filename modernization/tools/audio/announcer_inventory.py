r"""Inventory of every announcer line of the engine's table (code/vox.hh): which side's speech has a recording of it, and
what speaks it in the game (engine call sites, rules keys, campaign map triggers). Read only.

Run: py -I announcer_inventory.py [--code DIR] [--csv OUT.csv]

  --code   the engine's code folder (default: <dev>/OpenTS-src/code; give a worktree's code folder to inventory a branch)

Recordings: an original line counts for GDI when TIBSUN.MIX > SPEECH01.MIX or expand01.mix > E01VOX01.MIX holds <table>.AUD, for
Nod when SPEECH02.MIX or E01VOX02.MIX does (Prep_Speech_For_Side mounts these per side). A Definitive line (from VOX_EXTENDED_FIRST
on, or one in vox.cpp MissingLines) counts when game-src/EXPAND98/Speech/<EVA|CABAL>/<VOX_ID>.wav exists.
Hooks: every mention of the VOX_ id in code/*.cpp and *.h outside vox.cpp (comment lines skipped), every rules or project INI value
that names the table name (rules.ini, firestrm.ini, the game-src INI files), the campaign map triggers listed in
docs/_triage/missions_tables/_speech.csv (TACTION_PLAY_SPEECH of the shipped maps) and the team scripts of the campaign maps
(TMISSION_PLAY_SPEECH in [ScriptTypes], read from the archives with tools/missions/mapdump.py).
"""
import argparse
import collections
import csv
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'assign'))
import assign_data as A  # noqa: E402

MOD = A.MOD
MAP_SPEECH = os.path.join(MOD, 'docs', '_triage', 'missions_tables', '_speech.csv')


def read_table(code):
	hh = open(os.path.join(code, 'vox.hh'), encoding='latin-1').read()
	body = hh.split('enum VoxType', 1)[1].split('VOX_COUNT', 1)[0]
	lines = re.findall(r'^/\*\s*(\d\d-[IN]\d{3})\s*\*/\s*(VOX_\w+)\s*,[ \t]*(?://+[ \t]*(.*))?$', body, re.M)
	ids = [l[1] for l in lines]
	ext0 = ids.index(re.search(r'VOX_EXTENDED_FIRST\s*=\s*(VOX_\w+)', hh).group(1))
	cpp = open(os.path.join(code, 'vox.cpp'), encoding='latin-1').read()
	missing = re.findall(r'\{\s*(VOX_\w+)\s*,\s*(true|false)\s*,\s*"(VOX_\w+)"\s*\}', cpp.split('MissingLines[] = {', 1)[1].split('};', 1)[0])
	return [(t, v, (c or '').strip(), i >= ext0) for i, (t, v, c) in enumerate(lines)], missing


def code_hooks(code):
	refs = collections.defaultdict(list)
	for f in sorted(glob.glob(os.path.join(code, '*.cpp')) + glob.glob(os.path.join(code, '*.h'))):
		base = os.path.basename(f)
		if base == 'vox.cpp':
			continue
		for n, ln in enumerate(open(f, encoding='latin-1'), 1):
			if ln.lstrip().startswith('//'):
				continue
			for m in set(re.findall(r'\bVOX_[A-Z0-9_]+\b', ln.split('//')[0])):
				refs[m].append('%s:%d' % (base, n))
	return refs


def ini_hooks():
	refs = collections.defaultdict(list)
	files = [os.path.join(A.SUN, n) for n in ('rules.ini', 'firestrm.ini')]
	for folder in ('EXPAND99', 'SUNFIRST'):
		files += glob.glob(os.path.join(A.DATA_SRC, folder, '*.INI')) + glob.glob(os.path.join(A.DATA_SRC, folder, '*.ini'))
	sec = ''
	for f in files:
		if not os.path.isfile(f):
			continue
		for n, ln in enumerate(open(f, encoding='latin-1'), 1):
			ln = ln.split(';')[0]
			m = re.match(r'\s*\[(.+?)\]', ln)
			if m:
				sec = m.group(1)
				continue
			if '=' not in ln:
				continue
			key, val = ln.split('=', 1)
			for t in re.findall(r'\b(\d\d-[IN]\d{3})\b', val):
				refs[t].append('%s [%s] %s' % (os.path.basename(f), sec, key.strip()))
	return refs


def map_hooks():
	refs = collections.defaultdict(set)
	if os.path.isfile(MAP_SPEECH):
		for r in csv.DictReader(open(MAP_SPEECH, encoding='utf-8')):
			refs[r['vox']].add(r['map'])
	return refs


def script_hooks(code, ids):
	"""VOX id -> maps whose team scripts speak it."""
	refs = collections.defaultdict(set)
	hh = open(os.path.join(code, 'tmission.hh'), encoding='latin-1').read().split('enum TMissionType', 1)[-1]
	names = [m for m in re.findall(r'^\s*(TMISSION_[A-Z0-9_]+)\s*,', hh, re.M)]
	speech = names.index('TMISSION_PLAY_SPEECH')
	sys.path.insert(0, os.path.join(MOD, 'tools', 'missions'))
	os.environ.setdefault('OPENTS_SRC', os.path.dirname(os.path.abspath(code)))
	import mapdump as D
	for name in D.MAPS:
		data, _ = D.F.get(name)
		ini = D.parse_ini(data.decode('latin1'))
		for key, script in ini.get('SCRIPTTYPES', {}).items():
			if key == '__name__':
				continue
			for k, v in ini.get(script.upper(), {}).items():
				parts = [t.strip() for t in v.split(',')]
				if k.isdigit() and len(parts) == 2 and parts[0] == str(speech) and parts[1].isdigit() and int(parts[1]) < len(ids):
					refs[ids[int(parts[1])]].add(name)
	return refs


def classify(table, vid, text, ext, gdi, nod, hooks):
	if hooks:
		return 'wired'
	if not gdi and not nod:
		return 'no recording'
	if 'RETIRED' in vid:
		return 'retired'
	if vid.startswith(('VOX_GDI_TAUNT', 'VOX_NOD_TAUNT')):
		return 'wired: taunt (the voice volume slider speaks a random one, options.cpp; in-match taunts play Taunts\\*.wav copies)'
	if vid.startswith('VOX_TUTORIAL'):
		return 'tutorial hint, no tutorial in the game'
	if table[:2] not in ('00', '01', '99'):
		return 'character dialogue, no shipped map plays it'
	if '-N' in table:
		return 'mission line, no shipped map plays it'
	return 'announcer line, no event speaks it'


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument('--code', default=os.path.join(A.DEV, 'OpenTS-src', 'code'))
	ap.add_argument('--csv')
	args = ap.parse_args()
	lines, missing = read_table(args.code)
	ar = A.Archives(A.SUN)
	speech = os.path.join(A.DATA_SRC, 'EXPAND98', 'Speech')
	loose = {v: {os.path.splitext(f)[0] for f in os.listdir(os.path.join(speech, v))} for v in ('EVA', 'CABAL')}
	miss = {m[0]: m[1] == 'true' for m in missing}
	cref, iref, mref = code_hooks(args.code), ini_hooks(), map_hooks()
	for vid, maps in script_hooks(args.code, [l[1] for l in lines]).items():
		mref[vid] |= {m + ' (script)' for m in maps}
	rows = []
	for table, vid, text, ext in lines:
		if ext:
			gdi, nod = vid in loose['EVA'], vid in loose['CABAL']
		else:
			gdi, nod = ar.speech_aud('EVA', table) is not None, ar.speech_aud('CABAL', table) is not None
			if vid in miss:
				nod = nod or (miss[vid] and vid in loose['CABAL'])
				gdi = gdi or (not miss[vid] and vid in loose['EVA'])
		hooks = cref.get(vid, []) + iref.get(table, []) + sorted(mref.get(vid, []))
		rows.append({'table': table, 'id': vid, 'words': text, 'definitive': 'yes' if ext else '', 'gdi': 'yes' if gdi else '',
			'nod': 'yes' if nod else '', 'engine': ' '.join(cref.get(vid, [])), 'rules': '; '.join(iref.get(table, [])),
			'maps': ' '.join(sorted(mref.get(vid, []))), 'status': classify(table, vid, text, ext, gdi, nod, hooks)})
	if args.csv:
		with open(args.csv, 'w', encoding='utf-8', newline='') as f:
			w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
			w.writeheader()
			w.writerows(rows)
	count = collections.Counter(r['status'] for r in rows)
	for k, v in count.most_common():
		print('%5d  %s' % (v, k))
	one_side = [r for r in rows if r['status'] == 'wired' and r['engine'] and (not r['gdi'] or not r['nod'])]
	print('wired in the engine but recorded for one side only:', ' '.join('%s(%s)' % (r['table'], 'GDI' if r['gdi'] else 'Nod') for r in one_side))


if __name__ == '__main__':
	main()
