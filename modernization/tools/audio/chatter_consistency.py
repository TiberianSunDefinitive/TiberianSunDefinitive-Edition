r"""Lists, for every infantry, vehicle and aircraft type of the Definitive rules, the voice the unit-chatter engine gives it
(code/unitchatter.cpp: Profile_For, Eligible_Sets, Voice_Set_For, Event_Chain) from CHATTER.INI as the game reads it
(a loose copy in the game folder, else game-src/EXPAND99), and flags what is incomplete or inconsistent.

Run: py -I chatter_consistency.py [--csv OUT.csv] [--md OUT.md]

Per type and side it reports: the profile that serves it, the voice sets the engine can assign (a set is assignable only with a
line, exact or sibling, for each of select, move and attack the type still answers with its own VoiceSelect / VoiceMove /
VoiceAttack), the sets it drops for a missing command, whether the original voice still plays, and the profile events no
assignable set has a line for. Flags:
  dropped-set        a set named in the profile can never be assigned to this type (incomplete for its commands)
  shadowed-profile   a profile names the type but an earlier profile already serves it, so its entry is dead
  empty-profile      a profile names the type and only unknown voice sets; the engine skips it and the next profile serves
                     the type (a profile that names no voice set at all claims the type for its original voice)
  silent             no original voice and no assignable set: the unit says nothing when selected or ordered
  no-profile         a crewed unit with an original voice but no added voice
Read only.
"""
import argparse
import csv
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'assign'))
import assign_data as A  # noqa: E402

FALLBACK = {"SelectAlert": "Select", "SelectCombat": "Select", "GroupMove": "Move", "Escort": "Move", "Garrison": "Move",
            "Capture": "Move", "GroupAttack": "Attack", "NeedBackup": "UnderFire", "KillVehicle": "Kill", "KillStructure": "Kill",
            "KillStreak": "Kill", "KillStealth": "Kill"}
EXTRA = {"Select": ["SelectAlert", "SelectCombat"], "Move": ["GroupMove", "Escort", "Garrison", "Capture"], "Attack": ["GroupAttack"]}


def chain(ev):
	out = []
	e = ev
	while e and len(out) < 4:
		out.append(e)
		e = FALLBACK.get(e)
	for x in EXTRA.get(out[-1], []):
		if x not in out:
			out.append(x)
	return out


def answers(events, ev):
	return any(events.get(e) for e in chain(ev))


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument('--csv')
	ap.add_argument('--md')
	args = ap.parse_args()

	ar = A.Archives(A.SUN)
	cache = os.path.join(os.environ.get('TEMP', '.'), 'chatter_consistency_cache')
	os.makedirs(cache, exist_ok=True)
	lib = A.Library(A.SUN, ar, cache)
	g = A.GameData(A.SUN, ar).load(lib)
	names = {n.upper() for n in g.sound_names}
	general_share = int(g.chatter.get('General', 'OriginalShare', '50') or 50)

	def valid(key, tid):
		return [n for n in A.split_list(g.rules.get(tid, key, '')) if n.upper() in names]

	# Profiles as the engine loads them: a profile without a known voice set is skipped, unless its VoiceSets= is empty.
	sets = g.voicesets
	engine_profiles = []
	for name, prof in g.profiles.items():
		known = [(s, w) for s, w in prof['sets'] if s in sets and w > 0]
		emptied = not prof['sets']
		engine_profiles.append((name, prof['units'], known, emptied))

	rows = []
	for list_name, kind in A.TYPE_LISTS[:3]:
		for tid in g.rules.section(list_name).values():
			tid = tid.upper()
			sec = g.rules.section(tid)
			owners = [o.strip() for o in sec.get('OWNER', '').split(',') if o.strip()]
			sides = []
			for o in owners:
				s = 'GDI' if o.upper() == 'GDI' else 'NOD' if o.upper() == 'NOD' else ''
				if s not in sides:
					sides.append(s)
			# Neutral and civilian types (the Abandoned War Factory roster, map-placed units) can serve either side.
			if not sides or '' in sides:
				sides = [s for s in sides if s] + [s for s in ('GDI', 'NOD') if s not in sides]
			answer = {c: bool(valid('Voice' + c, tid)) for c in ('Select', 'Move', 'Attack')}
			has_original = any(answer.values())
			for side in sides:
				serving, shadowed, empty = None, [], []
				for name, units, known, emptied in engine_profiles:
					if not any(t == tid and (us == '' or us == side) for t, us in units):
						continue
					if not known and not emptied:
						empty.append(name)
						continue
					if serving is None:
						serving = (name, known)
					else:
						shadowed.append(name)
				flags = []
				eligible, dropped, missing = [], [], []
				share = None
				if serving:
					pname, known = serving
					share = g.chatter.get(pname, 'OriginalShare', '')
					share = int(share) if share.strip().lstrip('-').isdigit() and int(share) >= 0 else general_share
					pevents = [e.strip() for e in g.chatter.get(pname, 'Events', '').split(',') if e.strip()]
					for s, w in known:
						ev = sets[s]['events']
						lack = [c for c in ('Select', 'Move', 'Attack') if answer[c] and not answers(ev, c)]
						if lack:
							dropped.append('%s (no %s)' % (s, '/'.join(lack)))
						else:
							eligible.append('%s:%d' % (s, w))
					if eligible:
						for e in pevents:
							if not any(answers(sets[s.split(':')[0]]['events'], e) for s in eligible):
								missing.append(e)
				if dropped:
					flags.append('dropped-set')
				if shadowed:
					flags.append('shadowed-profile')
				if empty:
					flags.append('empty-profile')
				if not has_original and not eligible:
					flags.append('silent')
				if serving is None and has_original and kind != 'aircraft' and sec.get('ISHUMAN', '') == '':
					flags.append('no-profile')
				rows.append({'type': tid, 'kind': kind, 'side': side or 'any', 'name': sec.get('NAME', ''),
					'profile': serving[0] if serving else '', 'eligible': ' '.join(eligible), 'dropped': ' '.join(dropped),
					'original': ('%d%%' % share if serving and eligible else 'only') if has_original else 'none',
					'answers': ''.join(c[0] for c in ('Select', 'Move', 'Attack') if answer[c]) or '-',
					'missing_events': ' '.join(missing), 'shadowed': ' '.join(shadowed), 'empty': ' '.join(empty),
					'flags': ' '.join(flags)})

	cols = ['type', 'kind', 'side', 'name', 'profile', 'eligible', 'dropped', 'original', 'answers', 'missing_events', 'shadowed',
		'empty', 'flags']
	if args.csv:
		with open(args.csv, 'w', encoding='utf-8', newline='') as f:
			w = csv.DictWriter(f, fieldnames=cols)
			w.writeheader()
			w.writerows(rows)
	if args.md:
		with open(args.md, 'w', encoding='utf-8', newline='\n') as f:
			f.write('| ' + ' | '.join(cols) + ' |\n|' + '---|' * len(cols) + '\n')
			for r in rows:
				f.write('| ' + ' | '.join(r[c].replace('|', '/') for c in cols) + ' |\n')
	flagged = [r for r in rows if r['flags']]
	for r in flagged:
		print('%-9s %-5s %-18s %-22s %s | dropped: %s | shadowed: %s | empty: %s' % (r['type'], r['side'], r['flags'], r['profile'],
			r['eligible'], r['dropped'], r['shadowed'], r['empty']))
	print('%d type/side rows, %d flagged' % (len(rows), len(flagged)), file=sys.stderr)


if __name__ == '__main__':
	main()
