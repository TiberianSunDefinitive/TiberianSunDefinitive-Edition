"""Dump every campaign map's houses, triggers, tags, speech and variables.

Run: py -I mapdump.py [outdir]
Reads maps straight from the MIX archives (loose files in the game folder win, as in the engine).
Names for event/action/vox types are parsed from the engine source so they cannot drift.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, os, re, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mixlib

ENGINE = os.environ.get('OPENTS_SRC', (_SUN_DEV + '/_worktrees/missions-0238'))
GAME = 'C:/Westwood/SUN'
OUT = sys.argv[1] if len(sys.argv) > 1 else (_SUN_DEV + '/modernization/docs/_triage/missions_tables')


def enum_names(path, prefix):
    """Names of an enum in declaration order (aliases written NAME=value are skipped)."""
    txt = open(path, encoding='latin1').read()
    names = []
    for line in txt.splitlines():
        line = re.sub(r'/\*.*?\*/', '', line)
        line = line.split('//')[0].strip()
        m = re.match(r'(%s[A-Z0-9_]+)\s*(=\s*[^,]*)?,?$' % prefix, line)
        if m and not m.group(2):
            names.append(m.group(1))
    return names


ACTIONS = [a for a in enum_names(os.path.join(ENGINE, 'code', 'taction.hh'), 'TACTION_') if a != 'TACTION_COUNT']
EVENTS = [a for a in enum_names(os.path.join(ENGINE, 'code', 'tevent.hh'), 'TEVENT_') if a != 'TEVENT_COUNT']


def vox_table():
    txt = open(os.path.join(ENGINE, 'code', 'vox.hh'), encoding='latin1').read()
    return re.findall(r'/\*\s*([0-9A-Za-z\-_]+)\s*\*/\s*(VOX_[A-Z0-9_]+)\s*,', txt)


VOX = vox_table()


def parse_ini(text):
    secs = collections.OrderedDict()
    cur = None
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith(';'):
            continue
        if line.startswith('['):
            end = line.find(']')
            name = line[1:end]
            cur = secs.setdefault(name.upper(), collections.OrderedDict())
            cur['__name__'] = name
            continue
        if cur is None or '=' not in line:
            continue
        k, v = line.split('=', 1)
        cur[k.strip().upper()] = v.split(';')[0].strip()
    return secs


NESTED = ['SPEECH01.MIX', 'SPEECH02.MIX', 'E01VOX01.MIX', 'E01VOX02.MIX', 'LOCAL.MIX', 'CACHE.MIX', 'CONQUER.MIX']
TOP_ORDER = ['patch.mix', 'expand01.mix', 'maps03.mix', 'MAPS01.MIX', 'MAPS02.MIX', 'TIBSUN.MIX']


class Files:
    def __init__(self):
        self.top = mixlib.load_all()
        self.nest = {}
        for pn, pm in self.top.items():
            for n in NESTED:
                if pm.has(n):
                    self.nest[(pn, n)] = mixlib.Nested(pm, n)

    def get(self, name):
        p = os.path.join(GAME, name)
        if os.path.isfile(p):
            return open(p, 'rb').read(), 'loose'
        for pn in TOP_ORDER:
            m = self.top.get(pn)
            if m and m.has(name):
                return m.get(name), pn
        for (pn, n), nm in self.nest.items():
            if nm.has(name):
                return nm.get(name), pn + '>' + n
        return None, None

    def has_speech(self, base, side):
        found = []
        for (pn, n), nm in self.nest.items():
            if n in ('SPEECH0%d.MIX' % side, 'E01VOX0%d.MIX' % side) and nm.has(base + '.AUD'):
                found.append(n)
        return found


F = Files()

MAPS = []
for i in range(1, 13):
    for s in 'ABCD':
        MAPS.append('GDI%d%s.MAP' % (i, s))
        MAPS.append('NOD%d%s.MAP' % (i, s))
for i in range(1, 10):
    MAPS.append('FSGDI%02d.MAP' % i)
    MAPS.append('FSNOD%02d.MAP' % i)
MAPS = [m for m in MAPS if F.get(m)[0]]


def split(s):
    return [t.strip() for t in s.split(',')]


def parse_events(sec, tid):
    line = sec.get(tid.upper())
    out = []
    if not line:
        return out
    t = split(line)
    n = int(t[0])
    t = t[1:]
    for i in range(n):
        chunk = t[i * 3:i * 3 + 3]
        if len(chunk) < 3:
            out.append(('?', chunk))
            continue
        out.append((int(chunk[0]), int(chunk[1]), chunk[2]))
    return out


def parse_actions(sec, tid):
    line = sec.get(tid.upper())
    out = []
    if not line:
        return out
    t = split(line)
    n = int(t[0])
    t = t[1:]
    for i in range(n):
        chunk = t[i * 8:i * 8 + 8]
        if len(chunk) < 7:
            out.append(('?', chunk))
            continue
        out.append(tuple(chunk))
    return out


def ev_name(t):
    return EVENTS[t] if 0 <= t < len(EVENTS) else 'EVENT_%s' % t


def act_name(t):
    t = int(t)
    return ACTIONS[t] if 0 <= t < len(ACTIONS) else 'ACTION_%d' % t


def vox_of(idx):
    idx = int(idx)
    return VOX[idx] if 0 <= idx < len(VOX) else ('?', 'VOX_%d' % idx)


def load_tutorial():
    out = {}
    d = F.top['expand01.mix'].get('TUTORIAL.INI')
    out['expand01'] = parse_ini(d.decode('latin1')).get('TUTORIAL', {})
    for (pn, n), nm in F.nest.items():
        if nm.has('TUTORIAL.INI'):
            out[pn + '>' + n] = parse_ini(nm.get('TUTORIAL.INI').decode('latin1')).get('TUTORIAL', {})
    return out


def main():
    os.makedirs(OUT, exist_ok=True)
    tut = load_tutorial()
    tut_fs = tut.get('expand01', {})
    tut_ts = tut.get('TIBSUN.MIX>LOCAL.MIX', {})
    speech_rows = []
    count = 0
    for name in MAPS:
        data, src = F.get(name)
        ini = parse_ini(data.decode('latin1'))
        lines = []
        P = lines.append
        basic = ini.get('BASIC', {})
        P('MAP %s (from %s)  Name=%s' % (name, src, basic.get('NAME')))
        keys = ['PLAYER', 'SPEECHSIDE', 'NEXTSCENARIO', 'ALTNEXTSCENARIO', 'THEME', 'INTRO', 'BRIEF', 'WIN', 'LOSE', 'ACTION', 'PREMAPSELECT', 'ENDOFGAME', 'SKIPMAPSELECT', 'REQUIREDADDON', 'IGNOREGLOBALAITRIGGERS', 'TIMERINHERIT', 'CARRYOVERMONEY', 'CARRYOVERCAP', 'FREERADAR', 'HOMECELL']
        P('Basic: ' + ', '.join('%s=%s' % (k.title(), basic.get(k)) for k in keys if k in basic))
        P('')
        houses = ini.get('HOUSES', {})
        hnames = [v for k, v in houses.items() if k != '__name__']
        P('HOUSES')
        P('  %-14s %-6s %-5s %-4s %-6s %-5s %-4s %-8s %-9s %s' % ('name', 'side', 'acts', 'iq', 'tech', 'cred', 'edge', 'control', 'color', 'allies'))
        for h in hnames:
            s = ini.get(h.upper(), {})
            P('  %-14s %-6s %-5s %-4s %-6s %-5s %-4s %-8s %-9s %s' % (h, s.get('SIDE'), s.get('ACTSLIKE'), s.get('IQ'), s.get('TECHLEVEL'), s.get('CREDITS'), (s.get('EDGE') or '')[:4], s.get('PLAYERCONTROL'), s.get('COLOR'), s.get('ALLIES')))
        P('')
        trig = ini.get('TRIGGERS', {})
        evs = ini.get('EVENTS', {})
        acts = ini.get('ACTIONS', {})
        tags = ini.get('TAGS', {})
        attach = collections.defaultdict(list)
        for sec in ['STRUCTURES', 'UNITS', 'INFANTRY', 'AIRCRAFT', 'TERRAIN', 'SMUDGE']:
            for k, v in ini.get(sec, {}).items():
                if k == '__name__':
                    continue
                t = split(v)
                for x in t:
                    if x.upper() in tags:
                        attach[x.upper()].append('%s %s' % (sec.title(), t[1] if len(t) > 1 else ''))
        for k, v in ini.get('CELLTAGS', {}).items():
            if k != '__name__' and v.upper() in tags:
                attach[v.upper()].append('cell %s' % k)
        trig_by_tag = collections.defaultdict(list)
        for tid, tv in tags.items():
            if tid == '__name__':
                continue
            t = split(tv)
            trig_by_tag[t[2].upper() if len(t) > 2 else ''].append(tid)
        P('TRIGGERS (%d)' % (len(trig) - 1))
        for tid, tv in trig.items():
            if tid == '__name__':
                continue
            t = split(tv)
            house, linked, tname = t[0], t[1], t[2]
            rest = (t[3:] + ['', '', '', ''])[:4]
            tagdesc = []
            for tg in trig_by_tag.get(tid.upper(), []):
                tv2 = split(tags[tg])
                tagdesc.append('%s[repeat=%s name=%s attached=%s]' % (tg, tv2[0], tv2[1] if len(tv2) > 1 else '', ';'.join(attach.get(tg, [])) or 'none'))
            P('  %s "%s" house=%s linked=%s disabled=%s diff=%s%s%s tags=%s' % (tid, tname, house, linked, rest[0], rest[1], rest[2], rest[3], ' '.join(tagdesc) or 'none'))
            for ev in parse_events(evs, tid):
                if ev[0] == '?':
                    P('      EVENT ?? %s' % (ev[1],))
                else:
                    P('      EVENT %d %s code=%s p=%s' % (ev[0], ev_name(ev[0]), ev[1], ev[2]))
            for ac in parse_actions(acts, tid):
                if ac[0] == '?':
                    P('      ACTION ?? %s' % (ac[1],))
                    continue
                an = act_name(ac[0])
                extra = ''
                if an == 'TACTION_PLAY_SPEECH':
                    f, vn = vox_of(ac[2])
                    side = 2 if (basic.get('SPEECHSIDE') or basic.get('PLAYER', 'GDI')).upper().startswith('NOD') else 1
                    where = F.has_speech(f, side)
                    extra = ' -> %s %s [%s]' % (f, vn, ','.join(where) or 'MISSING')
                    speech_rows.append((name, tid, tname, f, vn, ','.join(where) or 'MISSING'))
                elif an == 'TACTION_TEXT_TRIGGER':
                    sid = ac[2]
                    txt = tut_fs.get(sid) or tut_ts.get(sid)
                    extra = ' -> text %s: %s' % (sid, txt)
                    if not txt:
                        extra += ' MISSING'
                P('      ACTION %s %s p=%s%s' % (ac[0], an, ','.join(ac[1:]), extra))
        P('')
        P('TAGS')
        for tid, tv in tags.items():
            if tid != '__name__':
                P('  %s = %s   attached=%s' % (tid, tv, ';'.join(attach.get(tid.upper(), [])) or 'none'))
        P('')
        P('VARIABLES (local)')
        for k, v in ini.get('VARIABLENAMES', {}).items():
            if k != '__name__':
                P('  %s = %s' % (k, v))
        for sec in ['TEAMTYPES', 'TASKFORCES', 'SCRIPTTYPES', 'AITRIGGERTYPES', 'AITRIGGERTYPESENABLE', 'WAYPOINTS']:
            s = ini.get(sec, {})
            P('%s: %d entries' % (sec, len(s) - 1 if s else 0))
        open(os.path.join(OUT, name.replace('.MAP', '') + '.txt'), 'w', encoding='utf8').write('\n'.join(lines) + '\n')
        count += 1
    with open(os.path.join(OUT, '_speech.csv'), 'w', encoding='utf8') as f:
        f.write('map,trigger,trigger_name,file,vox,archive\n')
        for r in speech_rows:
            f.write(','.join('"%s"' % x for x in r) + '\n')
    print('maps', count, 'speech actions', len(speech_rows))
    print('events', len(EVENTS), 'actions', len(ACTIONS), 'vox', len(VOX))
    print('ACTIONS[102]=', ACTIONS[102], 'ACTIONS[21]=', ACTIONS[21], 'EVENTS[48]=', EVENTS[48], 'EVENTS[29]=', EVENTS[29])


if __name__ == '__main__':
    main()
