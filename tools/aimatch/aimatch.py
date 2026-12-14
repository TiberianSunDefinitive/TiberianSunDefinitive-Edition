"""Computer-player matches in the isolated harness: one match, a queue of matches, tables, the save-and-load check,
the measurement maps and the large-map cost bench.

Run with "py -I tools/aimatch/aimatch.py <command> ...". Every game run goes through modernization/bench/run_isolated.ps1
(found through modernization/paths.json), with run_match.ps1 beside this file as its inner script. See README.md.

  match     one match:     match --label L --exe <Game.exe or its folder> --out <folder> --map g_canyon.map --seed 2110
                           --frames 12000 --seat gdi:hard:steamroller:new --seat nod:easy:turtle:classic [--standin walled]
  queue     a queue file:  queue <file> --workers 2      (one "match" argument line per run; stops at the first exit 97/98)
  sum       tables:        sum <out folder or results folder> [--md table.md] [--csv table.csv]
  saveload  the check:     saveload --label L --save 3000 --exe ... --out ... <match arguments> (frames = the end frame M)
  cmp       compare two finished runs' per-frame checksum fields and decision lines: cmp <A.txt> <B.txt>
  maps      start counts of the maps, and a queue that checks which starts a ground or hover unit can reach
  prof      the large-map cost bench (sup_bh_r, seven computers): prof --exe ... --out ... --label L [--runs 3]
  profsum   the bench's table from <label>_frameprof.txt files: profsum <files...>
"""
import argparse
import glob
import json
import os
import random
import re
import shlex
import shutil
import statistics
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))


def find_dev():
    env = os.environ.get('SUN_DEV_DIR')
    if env and os.path.exists(os.path.join(env, 'modernization', 'paths.json')):
        return env.replace('\\', '/')
    d = HERE
    for _ in range(6):
        d = os.path.dirname(d)
        if os.path.exists(os.path.join(d, 'modernization', 'paths.json')):
            return d.replace('\\', '/')
    sys.exit('modernization/paths.json not found above %s; set SUN_DEV_DIR' % HERE)


DEV = find_dev()
PATHS = json.load(open(os.path.join(DEV, 'modernization', 'paths.json'), encoding='utf-8'))
WORK = os.environ.get('SUN_WORK_DIR', PATHS.get('work', DEV + '/work')).replace('\\', '/')
GAME = os.environ.get('SUN_GAME_DIR', PATHS.get('game', '')).replace('\\', '/')
ISO = DEV + '/modernization/bench/run_isolated.ps1'
RUN_MATCH = HERE.replace('\\', '/') + '/run_match.ps1'
DEFAULT_DATA = WORK + '/_scratch/aiov/base-261213'

# The [Benchmark] key that forces a computer seat "new" or "classic" (lane aibase-2400 names it). {n} is the seat's
# Multi number (2 for the first computer seat).
MODE_KEY = 'AIMode{n}'

SIDES = {'gdi': 0, 'nod': 1}
LEVELS = {'hard': 0, 'medium': 1, 'easy': 2}            # a seat's handicap: 0 is the hardest opponent
SESSION_LEVEL = {'easy': 0, 'medium': 1, 'hard': 2}     # [Settings] AIDifficulty counts the other way round
STYLES = {'balanced': 0, 'rusher': 1, 'turtle': 2, 'guerrilla': 3, 'steamroller': 4, 'urbanist': 5, 'random': 6}

# ---------------------------------------------------------------------------------------------------------------------
# Stand-ins of stage 1 (the local seat, which never gives an order). Cells are relative to its start; buildings come
# finished on frame 300, after its construction vehicle deployed (ordered on frame 5). benchplay.h documents the keys.
BASE_FRAME = 300
BASE = {
    'gdi': [('GAPOWR', 6, -2), ('GAPOWR', 6, 2), ('GAPILE', -6, -2), ('PROC', -6, 3), ('GAWEAP', 1, 6)],
    'nod': [('NAPOWR', 6, -2), ('NAPOWR', 6, 2), ('NAHAND', -6, -2), ('PROC', -6, 3), ('NAWEAP', 1, 6)],
}
GUARDS = {'gdi': ('MMCH', 'SMECH'), 'nod': ('TTNK', 'BGGY')}
GUARD_RING = [(9, 0), (-9, 0), (0, 9), (0, -9), (6, 6), (-6, -6), (6, -6), (-6, 6)]
TOWER_RING = [(10, 0), (-10, 0), (0, 10), (0, -10), (7, 7), (-7, -7), (7, -7), (-7, 7)]
WATCH_RADIUS = 16       # cells from the start: the edge of the base (turrets 10 out, laser reach about 6) for StandWatch
WATCH_EVERY = 15        # frames between two looks of StandWatch (a game second)
STANDINS = {
    'sits': 'a base that never moves',
    'scoutkill': 'a Nod base ringed by eight powered laser turrets 10 cells out and eight armed units on aggressive stance '
                 '9 cells out, which kill what comes to the edge of the base (a GDI one has the guards only)',
    'walled': 'a base inside a closed ring of walls 10 cells out',
    'stealth': 'a Nod base under a stealth generator, with the power it needs, from frame 300 (the stress case: no player can)',
    'stealthlate': 'the same base; its stealth generator and the two advanced power plants come at frame 8,000 (STEALTH_LATE_FRAME)',
    'corneryard': 'a base and a second construction yard in the map corner farthest from it',
}
# Stand-ins of stage 2: the base of 'sits' and the scripted player (code/standplayer.h, [Benchmark] Player=), whose
# reaction delay (PlayerReact, default 1000 ms) is turned into frames at --speed frames per real second.
PLAYERS = {
    'poke': 'one heavy unit that pokes the nearest known enemy building, pulls back when hurt or after a short fight, returns',
    'group': 'five heavy units doing the same, fighting until hurt',
    'artillery': 'three deploy-to-fire guns that stop at their range from the nearest enemy building and shell the defences',
    'ambush': 'four heavy units holding a third of the way to the enemy, and a bait unit that pokes and runs home past them',
    'raider': 'three fast units hunting harvesters: strike one in reach first, then run from armed enemy units close by, rest, come again',
    'rush': 'eight fast units at frame 600, straight at the enemy, never pulling back, one wave',
}
SPEEDS = {'default': 20, 'fastest': 130}
NOD_STANDINS = ('stealth', 'stealthlate', 'scoutkill')     # stand-ins that play Nod unless --standin-side says otherwise
# The frame the stand-in 'stealthlate' places its stealth generator: the first frame a player could have one standing.
# The search holds a cloak impossible before AISearchCloakFrame (8,000 at the frozen rules' build speed): the shortest
# build path to a stealth generator costs 11,100 credits, at 0.72 frames per credit. 'stealth' (frame 300) stays the
# stress case, a base cloaked from the start.
STEALTH_LATE_FRAME = 8000


def standin_keys(name, side, fps=20):
    if name in PLAYERS:
        return standin_keys('sits', side) + ['Player=%s' % name, 'PlayerFps=%d' % fps]
    if name not in STANDINS:
        sys.exit('unknown stand-in %s (known: %s)' % (name, ', '.join(list(STANDINS) + list(PLAYERS))))
    # The stand report (buildings, how many cloaked, power) comes 300 frames after the last building is placed.
    keys = ['StandDeploy=5', 'StandReport=%d' % ((STEALTH_LATE_FRAME if name == 'stealthlate' else BASE_FRAME) + 300)]
    stands = [(t, dx, dy, BASE_FRAME, None) for t, dx, dy in BASE[side]]
    if name == 'scoutkill':
        if side == 'nod':
            # Two advanced power plants pay for the turrets (StandReport shows power and drain).
            stands += [('NAAPWR', 9, -6, BASE_FRAME, None), ('NAAPWR', 9, 7, BASE_FRAME, None)]
            stands += [('NALASR', dx, dy, BASE_FRAME, None) for dx, dy in TOWER_RING]
        for i, (dx, dy) in enumerate(GUARD_RING):
            stands.append((GUARDS[side][i % 2], dx, dy, BASE_FRAME, 1))
        # Log what comes within the base's edge and whether it dies there (benchplay.h StandWatch).
        keys.append('StandWatch=%d:%d' % (WATCH_RADIUS, WATCH_EVERY))
    if name in ('stealth', 'stealthlate'):
        # The generator goes first, near the middle of the base, so every building lies inside its 12-cell radius.
        f = STEALTH_LATE_FRAME if name == 'stealthlate' else BASE_FRAME
        stands = [('NASTLH', 2, 1, f, None)] + stands + [('NAAPWR', 9, -6, f, None), ('NAAPWR', 9, 7, f, None)]
    for i, (t, dx, dy, f, stance) in enumerate(stands):
        keys.append('Stand%d=%s:%d:%d:%d%s' % (i, t, dx, dy, f, '' if stance is None else ':%d' % stance))
    if name == 'walled':
        keys.append('StandRing0=%s:10:%d' % ('GAWALL' if side == 'gdi' else 'NAWALL', BASE_FRAME + 5))
    if name == 'corneryard':
        keys.append('StandFar0=GACNST:3:%d' % (BASE_FRAME + 5))
    return keys


# ---------------------------------------------------------------------------------------------------------------------
def match_parser():
    p = argparse.ArgumentParser(prog='aimatch.py match', add_help=False)
    p.add_argument('--label', required=True)
    p.add_argument('--exe', required=True, help='Game.exe or the folder that holds it')
    p.add_argument('--out', required=True, help='folder for results/ and the run folders')
    p.add_argument('--data', default=DEFAULT_DATA, help='game data folder (read only), default the 26.12.13 reference')
    p.add_argument('--map', default='g_canyon.map')
    p.add_argument('--campaign', default='', help='a campaign mission (e.g. NOD7A.MAP) instead of a skirmish map')
    p.add_argument('--seed', type=int, default=2110)
    p.add_argument('--frames', type=int, default=12000)
    p.add_argument('--seat', action='append', default=[], help='side:level:style[:mode], one per computer seat')
    p.add_argument('--standin', default='', help='|'.join(list(STANDINS) + list(PLAYERS)))
    p.add_argument('--speed', default='default', help='a scripted stand-in\'s speed under test: default (20 frames per '
                   'real second), fastest (130) or a number')
    p.add_argument('--standin-side', default='', choices=['', 'gdi', 'nod'])
    p.add_argument('--player', action='store_true', help='the local seat plays (no stand-in keys) instead of watching')
    p.add_argument('--starts', default='', help='fixed start per seat, local seat first when it plays: "3,0,5" (-1 = drawn)')
    p.add_argument('--saveload', default='', help='N:L saves at frame N and loads at frame L')
    p.add_argument('--bench', action='append', default=[], help='extra [Benchmark] line Key=value')
    p.add_argument('--setting', action='append', default=[], help='extra or replaced [Settings] line Key=value')
    p.add_argument('--ini', action='append', default=[], help='run SUN.INI line Section/Key=value')
    p.add_argument('--loose', action='append', default=[], help='a file copied loose into the run folder')
    p.add_argument('--units', type=int, default=0, help='starting units per house ([Settings] UnitCount; the owner plays 10)')
    p.add_argument('--no-watch', action='store_true', help='leave out the decision log\'s measurement lines ([Benchmark] AIWatch)')
    p.add_argument('--no-checksum', action='store_true')
    p.add_argument('--draw-every', type=int, default=4)
    p.add_argument('--timeout', type=int, default=0, help='seconds (default from the frame count)')
    p.add_argument('--slot', default='', help='run folder name under <out>/runs (default the label)')
    return p


def parse_seat(text):
    parts = text.lower().split(':')
    while len(parts) < 4:
        parts.append('-')
    side, level, style, mode = parts[:4]
    if side not in SIDES and not side.lstrip('-').isdigit():
        sys.exit('seat %s: side must be gdi or nod' % text)
    if level not in LEVELS:
        sys.exit('seat %s: level must be easy, medium or hard' % text)
    if style != '-' and style not in STYLES:
        sys.exit('seat %s: style must be one of %s or -' % (text, ', '.join(STYLES)))
    if mode not in ('new', 'classic', '-'):
        sys.exit('seat %s: mode must be new, classic or -' % text)
    return {'side': side, 'level': level, 'style': style, 'mode': mode, 'spec': '%s:%s:%s:%s' % (side, level, style, mode)}


def exe_path(exe):
    exe = exe.replace('\\', '/')
    if os.path.isdir(exe):
        exe = exe.rstrip('/') + '/Game.exe'
    if not os.path.exists(exe):
        sys.exit('no exe at %s' % exe)
    return exe


def spawn_ini(a, seats):
    bench = ['BenchmarkFrames=%d' % a.frames, 'FrameChecksum=%s' % ('no' if a.no_checksum else 'yes'), 'Background=yes',
             'AIWatch=%s' % ('no' if a.no_watch else 'yes')]
    if a.draw_every > 1:
        bench.append('DrawEvery=%d' % a.draw_every)
    if a.saveload:
        bench.append('SaveLoadFrame=%s' % a.saveload)
    if a.campaign:
        fs = 'yes' if a.campaign.upper().startswith('FS') else 'no'
        settings = ['IsSinglePlayer=yes', 'Scenario=%s' % a.campaign, 'CampaignID=-1', 'GameSpeed=0', 'Seed=%d' % a.seed,
                    'Firestorm=%s' % fs, 'DifficultyModeHuman=1', 'DifficultyModeComputer=1', 'SkipScoreScreen=yes',
                    'AutoSaveGame=0']
        settings = merge_kv(settings, a.setting)
        return '[Settings]\n' + '\n'.join(settings) + '\n\n[Benchmark]\n' + '\n'.join(merge_kv(bench, a.bench)) + '\n'
    plays = bool(a.standin) or a.player
    local_side = a.standin_side or ('nod' if a.standin in NOD_STANDINS else 'gdi')
    first_level = seats[0]['level'] if seats else 'medium'
    settings = ['Name=Bench', 'Scenario=spawnmap.ini', 'UIMapName=%s' % a.map, 'Side=%d' % SIDES[local_side], 'Color=0',
                'GameSpeed=0', 'Seed=%d' % a.seed, 'AIPlayers=%d' % len(seats), 'AIDifficulty=%d' % SESSION_LEVEL[first_level],
                'Bases=yes', 'Credits=10000', 'UnitCount=%d' % a.units, 'TechLevel=10', 'ShortGame=yes', 'Crates=no', 'FogOfWar=no',
                'Firestorm=yes', 'MCVRedeploy=yes', 'BridgeDestroy=yes', 'SkipScoreScreen=yes', 'PlayMoviesInMultiplayer=no',
                'AutoSaveGame=0']
    settings = merge_kv(settings, a.setting)
    countries, colors, pers, handicaps, starts = [], [], [], [], []
    fixed = [int(s) for s in a.starts.split(',') if s.strip() != ''] if a.starts else []
    order = (['local'] if plays else []) + list(range(len(seats)))
    for i, who in enumerate(order):
        if i < len(fixed) and fixed[i] >= 0:
            n = 1 if who == 'local' else who + 2
            starts.append('Multi%d=%d' % (n, fixed[i]))
    for k, s in enumerate(seats):
        n = k + 2
        side = SIDES[s['side']] if s['side'] in SIDES else int(s['side'])
        countries.append('Multi%d=%d' % (n, side))
        colors.append('Multi%d=%d' % (n, n - 1))
        if s['style'] != '-':
            pers.append('Multi%d=%d' % (n, STYLES[s['style']]))
        if s['level'] != first_level:
            handicaps.append('Multi%d=%d' % (n, LEVELS[s['level']]))
        if s['mode'] != '-':
            bench.append(MODE_KEY.format(n=n) + '=' + s['mode'])
    if a.standin:
        bench += standin_keys(a.standin, local_side, speed_fps(a.speed))
    text = '[Settings]\n' + '\n'.join(settings) + '\n\n[IsSpectator]\nMulti1=%s\n' % ('no' if plays else 'yes')
    for name, rows in (('HouseCountries', countries), ('HouseColors', colors), ('HousePersonalities', pers),
                       ('HouseHandicaps', handicaps), ('SpawnLocations', starts)):
        if rows:
            text += '\n[%s]\n%s\n' % (name, '\n'.join(rows))
    text += '\n[Benchmark]\n' + '\n'.join(merge_kv(bench, a.bench)) + '\n'
    return text


def speed_fps(speed):
    return SPEEDS[speed] if speed in SPEEDS else int(speed)


def standin_tag(a):
    """The stand-in as tables show it: a scripted one carries its speed (poke@130)."""
    if a.standin in PLAYERS:
        return '%s@%d' % (a.standin, speed_fps(a.speed))
    return a.standin


def merge_kv(lines, extra):
    out = list(lines)
    for kv in extra:
        k = kv.split('=', 1)[0]
        out = [l for l in out if l.split('=', 1)[0].lower() != k.lower()]
        out.append(kv)
    return out


def map_source(data, name):
    for sub in ('Maps/Standards', 'Maps/Firestorm', 'Maps/Custom'):
        p = os.path.join(data, sub, name)
        if os.path.exists(p):
            return p
    sys.exit('map %s not found under %s/Maps' % (name, data))


def system_load():
    try:
        out = subprocess.run(['powershell', '-NoProfile', '-Command', '(Get-CimInstance Win32_Processor | Measure-Object -Property LoadPercentage -Average).Average'],
                             capture_output=True, text=True, timeout=30).stdout.strip()
        return float(out) if out else None
    except Exception:
        return None


def run_match(argv, quiet=False):
    """Plays one match; returns its exit code. argv is the "match" argument list."""
    a = match_parser().parse_args(argv)
    seats = [parse_seat(s) for s in a.seat]
    out = os.path.abspath(a.out).replace('\\', '/')
    results = out + '/results'
    os.makedirs(results, exist_ok=True)
    gamedir = out + '/runs/' + (a.slot or a.label)
    user = gamedir + '/user'
    os.makedirs(user, exist_ok=True)
    data = os.path.abspath(a.data).replace('\\', '/')
    if GAME and os.path.normcase(os.path.abspath(data)) == os.path.normcase(os.path.abspath(GAME)):
        sys.exit('--data may not be the live game folder %s' % GAME)
    spawn = spawn_ini(a, seats)
    with open(user + '/SPAWN.INI', 'w', newline='\r\n') as f:
        f.write(spawn)
    # The slot folders are reused by the next run of a queue: keep each run's SPAWN.INI beside its results.
    with open('%s/%s.spawn.ini' % (results, a.label), 'w', newline='\r\n') as f:
        f.write(spawn)
    if not a.campaign:
        shutil.copyfile(map_source(data, a.map), user + '/spawnmap.ini')
    for path in a.loose:
        shutil.copyfile(path, os.path.join(gamedir, os.path.basename(path)))
    timeout = a.timeout or max(900, a.frames // 8 + 600)
    cmd = ['powershell', '-ExecutionPolicy', 'Bypass', '-File', ISO, '-Kind', 'script', '-Script', RUN_MATCH,
           '-Exe', exe_path(a.exe), '-Label', a.label, '-TimeoutSec', str(timeout), '-ResultsDir', results,
           '-GameDir', gamedir, '-DataDir', data]
    if a.ini:
        cmd += ['-IniSet', ';'.join(a.ini)]
    meta = {'label': a.label, 'argv': argv, 'exe': exe_path(a.exe), 'data': data, 'map': a.campaign or a.map,
            'seed': a.seed, 'frames': a.frames, 'seats': seats, 'standin': standin_tag(a), 'saveload': a.saveload, 'units': a.units,
            'bench': a.bench, 'load_before': system_load(), 'started': time.strftime('%Y-%m-%d %H:%M:%S')}
    t0 = time.time()
    with open('%s/%s.console.txt' % (results, a.label), 'w') as con:
        code = subprocess.call(cmd, stdout=con, stderr=subprocess.STDOUT)
    meta.update({'exit': code, 'seconds': round(time.time() - t0, 1), 'load_after': system_load()})
    txt = '%s/%s.txt' % (results, a.label)
    # A match ends cleanly at its frame count (BENCH_DONE) or when it is decided (the game loop finishes).
    meta['done'] = os.path.exists(txt) and any('BENCH_DONE' in l or 'Game loop finished' in l for l in open(txt, errors='replace'))
    with open('%s/%s.json' % (results, a.label), 'w') as f:
        json.dump(meta, f, indent=1)
    if not quiet:
        print('%s exit %d after %.0f s, finished %s' % (a.label, code, meta['seconds'], meta['done']))
    return code


# ---------------------------------------------------------------------------------------------------------------------
def queue_lines(path):
    runs = []
    for line in open(path):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        runs.append(shlex.split(line))
    return runs


def label_of(argv):
    return argv[argv.index('--label') + 1]


def out_of(argv):
    return argv[argv.index('--out') + 1]


def last_exit(argv):
    meta = os.path.join(out_of(argv), 'results', label_of(argv) + '.json')
    if not os.path.exists(meta):
        return None
    return json.load(open(meta)).get('exit')


def finished(argv):
    meta = os.path.join(out_of(argv), 'results', label_of(argv) + '.json')
    if not os.path.exists(meta):
        return False
    m = json.load(open(meta))
    return m.get('exit') == 0 and m.get('done')


def cmd_queue(args):
    p = argparse.ArgumentParser(prog='aimatch.py queue')
    p.add_argument('file')
    p.add_argument('--workers', type=int, default=2, help='game processes at once (a lane may run two)')
    p.add_argument('--retry-void', action='store_true', help='run again a label whose last run ended 97 or 98')
    a = p.parse_args(args)
    runs = [r for r in queue_lines(a.file) if not finished(r)]
    # A run that ended 97 or 98 was stopped by the harness: it is played again only when asked (after reading its
    # _isolation.txt, and for an owner's volume or display change after a wait), never by a plain resume.
    void = [r for r in runs if last_exit(r) in (97, 98)]
    if not a.retry_void:
        runs = [r for r in runs if last_exit(r) not in (97, 98)]
    stop = threading.Event()
    lock = threading.Lock()
    logpath = os.path.splitext(a.file)[0] + '_queue.log'

    def log(msg):
        with lock:
            line = time.strftime('%Y-%m-%d %H:%M:%S ') + msg
            print(line, flush=True)
            with open(logpath, 'a') as f:
                f.write(line + '\n')

    log('queue %s: %d runs to play, %d workers' % (a.file, len(runs), a.workers))
    if void:
        log('%d run(s) ended 97 or 98 before: %s (%s)' % (len(void), ' '.join(label_of(r) for r in void),
                                                          'played again (--retry-void)' if a.retry_void else 'skipped; --retry-void plays them again'))

    def worker(w):
        while not stop.is_set():
            with lock:
                if not runs:
                    return
                argv = runs.pop(0)
            if '--slot' not in argv:
                argv = argv + ['--slot', 'w%d' % w]
            code = run_match(argv, quiet=True)
            log('%s worker %d exit %d' % (label_of(argv), w, code))
            if code in (97, 98):
                log('STOP: %s ended %d; no further run starts. Read its _isolation.txt.' % (label_of(argv), code))
                stop.set()

    threads = [threading.Thread(target=worker, args=(w,)) for w in range(a.workers)]
    for t in threads:
        t.start()
        time.sleep(3)
    for t in threads:
        t.join()
    log('queue done%s' % (' (STOPPED at an exit 97 or 98)' if stop.is_set() else ''))
    return 97 if stop.is_set() else 0


# ---------------------------------------------------------------------------------------------------------------------
AI_LINE = re.compile(r'\[AI\] f=(\d+)(?: h=(\d+) (.*?))?: (.*)$')
EVENT = re.compile(r'^([A-Z][A-Z0-9_+]*)(?=[\s:]|$)')


def read_run(txt):
    """The decision lines of one run, per computer house in seat order."""
    houses = {}
    order = []
    for line in open(txt, errors='replace'):
        m = AI_LINE.search(line)
        if not m:
            continue
        frame, hid, text = int(m.group(1)), m.group(2), m.group(4)
        if hid is None:
            continue
        if text.startswith('MATCH computer') and hid not in order:
            order.append(hid)
        h = houses.setdefault(hid, {'name': m.group(3), 'events': {}, 'first': {}, 'lines': 0, 'summary': {}, 'team_sizes': [], 'attack': None})
        h['lines'] += 1
        e = EVENT.match(text)
        if e:
            ev = e.group(1)
            h['events'][ev] = h['events'].get(ev, 0) + 1
            h['first'].setdefault(ev, frame)
        if text.startswith('SEEN first building'):
            h['first'].setdefault('enemy_building_seen', frame)
        t = re.search(r'TEAM \S+ launched with (\d+) members', text)
        if t:
            h['team_sizes'].append(int(t.group(1)))
        if text.startswith('SUMMARY'):
            s = re.search(r'defeated (\d+), killed (\d+), lost (\d+) units and (\d+) buildings, harvested (\d+), spent (\d+), first sight (-?\d+), first attack (-?\d+)', text)
            if s:
                h['summary'] = dict(zip(['defeated', 'killed', 'lost_units', 'lost_buildings', 'harvested', 'spent', 'first_sight', 'first_attack'],
                                        [int(x) for x in s.groups()]))
            for k, v in re.findall(r'\b([a-z_]+)=(-?\d+)\b', text):
                h['summary'][k] = int(v)
        if text.startswith('ATTACKSUM'):
            # Stage 3 (code/ailog.cpp, both modes): attack teams sent, their median size, frames rich with a factory idle.
            h['attack'] = {k: int(v) for k, v in re.findall(r'\b([a-z_]+)=(-?\d+)\b', text)}
    return [(hid, houses[hid]) for hid in order]


METRICS = ['first_sight', 'enemy_building_seen', 'first_attack', 'killed', 'lost_units', 'lost_buildings', 'defeated', 'teams', 'mean_team']

# ---------------------------------------------------------------------------------------------------------------------
# The decision log's measurement lines ([Benchmark] AIWatch=yes, code/ailog.h): LOST, HARVSTATE, FIRSTHIT, FIRSTHITSIZE,
# FIRSTBASEHIT, FIRSTBASEHITSIZE, FIRSTHARV, HARASSON, HARASSOFF, WATCHSUM; the defence's DEFENCE_LOSS ("new" only); and
# the search's scout lines for the frames with no scout out.
LEASH = 15              # cells: the defence's leash (rules AIDefenceLeash), the line between "near" and "beyond"
HARASS_RADIUS = 25      # cells: a computer's base area (ailog.cpp HARASS_RADIUS), for the spans and the first base hit
CELL_LEPTONS = 256
GAME_MINUTE = 900       # frames (a game second is 15 frames, plan "How to read the numbers")
WATCH_AI = re.compile(r'\[AI\] f=(\d+) h=(\d+) ([^:]*): (.*)$')
STAND_GEN = re.compile(r'\[BENCHPLAY\] frame=(\d+) stand NASTLH .*: made')
HIT_KEYS = {'FIRSTHIT': ('any', 'first'), 'FIRSTHITSIZE': ('any', 'size'), 'FIRSTBASEHIT': ('base', 'first'),
            'FIRSTBASEHITSIZE': ('base', 'size')}


def kv(text):
    return dict(re.findall(r'\b([a-z_]+)=(\S+)', text))


def beyond_leash(lep):
    """Past the leash as the defence measures it: leptons against 15 cells (aidefend.cpp, code/aiwatch.h)."""
    return lep is not None and lep >= 0 and lep > LEASH * CELL_LEPTONS


def in_base_area(lep):
    """Within 25 whole cells of the base, as the harassment spans measure it (code/aiwatch.h In_Base_Area)."""
    return lep is not None and lep >= 0 and lep // CELL_LEPTONS <= HARASS_RADIUS


def loss_of(frame, text):
    """One LOST line. An exe before the fix round wrote no how=/counted=/lep=: a building lost with no killer and no
    killer's house was a sale there (the only way WhoLastHurtMe is HOUSE_NONE)."""
    d = kv(text)
    base = int(d.get('base', -1))
    lep = int(d['lep']) if 'lep' in d else (base * CELL_LEPTONS if base >= 0 else -1)
    if 'counted' in d:
        how, counted = d.get('how', 'killed'), d['counted'] == '1'
    else:
        sold = d.get('kind') == 'building' and d.get('by') == 'none' and d.get('killer') == 'none'
        how, counted = ('sold' if sold else 'killed'), not sold
    return {'frame': frame, 'lep': lep, 'kind': d.get('kind'), 'id': d.get('id'), 'how': how, 'counted': counted}


def watch_run(txt):
    """Per house id: its losses, harassment spans, harvester lines, attack picks, scout spans, first hits (per victim
    house id) and the defence's losses; and for the run: the frame the human stand-in's base fell (None if it did not),
    the last frame, the human house ids and the frame the stand-in's stealth generator stood."""
    houses = {}
    names = {}
    run = {'fell': None, 'end': 0, 'humans': set(), 'gen': None}

    def h(hid):
        return houses.setdefault(hid, {'lost': [], 'spans': [], 'open': None, 'harv': [], 'picks': [], 'sent': {}, 'ended': {},
                                       'search_begin': None, 'found': None, 'hits': {'any': {}, 'base': {}}, 'watch': False,
                                       'defloss': [], 'defence': False})

    def house_id(v):
        # Houses by id since the fix round; an older exe named them, and every computer house is "Computer" there.
        if v is None:
            return None
        return v if v.isdigit() else names.get(v)
    for line in open(txt, errors='replace'):
        g = STAND_GEN.search(line)
        if g and run['gen'] is None:
            run['gen'] = int(g.group(1))
            continue
        m = WATCH_AI.search(line)
        if not m:
            continue
        frame, hid, name, text = int(m.group(1)), m.group(2), m.group(3), m.group(4)
        names[name] = hid
        run['end'] = max(run['end'], frame)
        ev = text.split(' ', 1)[0]
        if ev == 'LOST':
            h(hid)['lost'].append(loss_of(frame, text))
            h(hid)['watch'] = True
        elif ev == 'HARASSON':
            h(hid)['open'] = frame
            h(hid)['watch'] = True
        elif ev == 'HARASSOFF':
            d = kv(text)
            h(hid)['spans'].append((int(d['start']), int(d['end'])))
            h(hid)['open'] = None
        elif ev == 'HARVSTATE':
            d = kv(text)
            h(hid)['harv'].append((frame, int(d['owned']), int(d['working'])))
            h(hid)['watch'] = True
        elif ev == 'WATCHSUM':
            h(hid)['watch'] = True
        elif ev == 'TEAM+' and text.rstrip().endswith('defence=0'):
            h(hid)['picks'].append(frame)
        elif ev == 'SCOUTSENT' and not text.startswith('SCOUTSENT failed'):
            sid = kv(text).get('id')
            h(hid)['sent'].setdefault(sid, frame)
        elif ev in ('SCOUTLOST', 'SCOUTFREE', 'SCOUTSTUCK'):
            # SCOUTSTUCK (search-2401 round 2) releases the scout as one that turned back without news.
            sid = kv(text).get('id')
            h(hid)['ended'].setdefault(sid, frame)
        elif ev == 'SEARCH' and text.startswith('SEARCH begin'):
            h(hid)['search_begin'] = frame
        elif ev == 'BASE' and 'state=found' in text:
            if h(hid)['found'] is None:
                h(hid)['found'] = frame
        elif ev == 'DEFENCE_LOSS':
            d = kv(text)
            h(hid)['defloss'].append((frame, d.get('id'), d.get('beyond') == '1'))
        elif ev == 'SUMMARY':
            s2 = re.search(r'SUMMARY (human|computer), defeated (\d)', text)
            if s2 and s2.group(1) == 'human':
                run['humans'].add(hid)
                if s2.group(2) == '1':
                    run['fell'] = frame
        if ev.startswith('DEFENCE_'):
            h(hid)['defence'] = True
        if ev in HIT_KEYS:
            d = kv(text)
            attacker, victim = house_id(d.get('by')), house_id(d.get('on')) or hid
            if attacker is not None:
                kind, part = HIT_KEYS[ev]
                rec = h(attacker)['hits'][kind].setdefault(victim, {'first': None, 'units': None})
                if part == 'first':
                    if rec['first'] is None or frame < rec['first']:
                        rec['first'] = frame
                else:
                    rec['units'] = int(d.get('units', 0))
                    if rec['first'] is None:
                        rec['first'] = int(d.get('first', frame))
    for rec in houses.values():
        if rec['open'] is not None:        # an older exe without the closing line at the match end
            rec['spans'].append((rec['open'], run['end']))
    return houses, run


def in_spans(frame, spans):
    return any(a <= frame <= b for a, b in spans)


def scout_gaps(rec, end):
    """(before, between): frames with no scout out while the enemy base was unfound, before the first scout and after it.
    A scout is out from SCOUTSENT to its SCOUTLOST, SCOUTFREE or SCOUTSTUCK. None when the house logged no search
    (classic)."""
    begin = rec['search_begin']
    if begin is None:
        return None, None
    stop = rec['found'] if rec['found'] is not None else end
    spans = sorted((f, rec['ended'].get(sid, end)) for sid, f in rec['sent'].items())
    if not spans or spans[0][0] >= stop:
        return max(0, stop - begin), 0
    before = max(0, spans[0][0] - begin)
    covered_to = spans[0][0]
    gaps = 0
    for a, b in spans:
        if a >= stop:
            break
        if a > covered_to:
            gaps += a - covered_to
        covered_to = max(covered_to, min(b, stop))
    if covered_to < stop:
        gaps += stop - covered_to
    return before, gaps


def first_hit(rec, kind, watch):
    """The earliest first hit of this house on any other house's buildings (kind 'any') or on a building within 25 cells
    of that house's base (kind 'base'), and the units of that window; -1 when a watched house made none."""
    hits = [(v['first'], v['units']) for v in rec['hits'][kind].values() if v['first'] is not None]
    if not hits:
        return (-1 if watch else None), None
    return min(hits, key=lambda x: x[0])


def per_minute(n, frames):
    return round(n * GAME_MINUTE / frames, 2) if frames else None


def watch_metrics(rec, end):
    """The plan's stage-2 and stage-1 measures of one computer house (README "The tables of round 2")."""
    spans = rec['spans']
    w = rec['watch']
    frames = sum(b - a for a, b in spans)
    lost = [l for l in rec['lost'] if l['counted']]
    lost_in = [l for l in lost if in_spans(l['frame'], spans)]
    near_in = [l for l in lost_in if in_base_area(l['lep'])]
    band_in = [l for l in near_in if beyond_leash(l['lep'])]
    # The defence's own defenders ("new" only): DEFENCE_LOSS inside the spans, beyond the leash by the LOST line's leptons
    # (the defence line compares whole cells), else by the defence line.
    lep_of = {l['id']: l['lep'] for l in rec['lost']}
    def_beyond = None
    if rec['defence']:
        def_beyond = len([1 for f, uid, b in rec['defloss'] if in_spans(f, spans) and
                          (beyond_leash(lep_of[uid]) if uid in lep_of else b)])
    harv_in = [x for x in rec['harv'] if in_spans(x[0], spans)]
    owned = sum(x[1] for x in harv_in)
    before, between = scout_gaps(rec, end)
    hit, hit_units = first_hit(rec, 'any', w)
    base_hit, base_units = first_hit(rec, 'base', w)
    return {
        'watch': w,
        'harass_frames': frames if w else None,
        'harass_spans': len(spans) if w else None,
        'lost_harassed': len(lost_in) if w else None,
        'lost_harassed_near': len(near_in) if w else None,
        'lost_harassed_far': len(lost_in) - len(near_in) if w else None,
        'lost_leash_band': len(band_in) if w else None,
        'defence_lost_beyond': def_beyond if w else None,
        'loss_rate': per_minute(len(lost_in), frames),
        'loss_rate_near': per_minute(len(near_in), frames),
        'loss_rate_band': per_minute(len(band_in), frames),
        'lost_all': len(lost) if w else None,
        'lost_beyond_all': len([l for l in lost if beyond_leash(l['lep'])]) if w else None,
        'sold_all': len([l for l in rec['lost'] if l['how'] == 'sold']) if w else None,
        'captured_all': len([l for l in rec['lost'] if l['how'] == 'captured']) if w else None,
        'picks': len(rec['picks']),
        'picks_harassed': len([f for f in rec['picks'] if in_spans(f, spans)]) if frames else None,
        'harv_share_harassed': round(100.0 * sum(x[2] for x in harv_in) / owned, 1) if owned else None,
        'harv_share_all': round(100.0 * sum(x[2] for x in rec['harv']) / sum(x[1] for x in rec['harv']), 1) if sum(x[1] for x in rec['harv']) else None,
        'noscout_before': before,
        'noscout_between': between,
        'first_hit': hit,
        'first_hit_units': hit_units,
        'first_base_hit': base_hit,
        'first_base_hit_units': base_units,
    }


WATCH_METRICS = ['harass_frames', 'harass_spans', 'lost_harassed', 'lost_harassed_near', 'lost_harassed_far', 'lost_leash_band',
                 'defence_lost_beyond', 'loss_rate', 'loss_rate_near', 'loss_rate_band', 'lost_all', 'lost_beyond_all', 'sold_all',
                 'captured_all', 'picks', 'picks_harassed', 'harv_share_harassed', 'harv_share_all', 'noscout_before', 'noscout_between',
                 'first_hit', 'first_hit_units', 'first_base_hit', 'first_base_hit_units']
RUN_METRICS = ['standin_fell', 'lost_equals_summary', 'stealth_gen', 'standin_buildings_lost', 'standin_buildings_lost_after_gen']


def standin_losses(watch, run):
    """The human stand-in's buildings lost (counted LOST lines), in all and after its stealth generator stood."""
    lost = [l for hid in run['humans'] if hid in watch for l in watch[hid]['lost'] if l['counted'] and l['kind'] == 'building']
    if not any(rec['watch'] for rec in watch.values()):
        return None, None       # an exe without the measurement lines
    after = len([l for l in lost if run['gen'] is not None and l['frame'] >= run['gen']]) if run['gen'] is not None else None
    return len(lost), after


def seat_rows(results):
    rows = []
    for meta_path in sorted(glob.glob(os.path.join(results, '*.json'))):
        meta = json.load(open(meta_path))
        txt = meta_path[:-5] + '.txt'
        if 'seats' not in meta or not os.path.exists(txt):
            continue
        watch, run = watch_run(txt)
        sb_all, sb_after = standin_losses(watch, run)
        for k, (hid, h) in enumerate(read_run(txt)):
            seat = meta['seats'][k] if k < len(meta['seats']) else {'spec': '?'}
            summ = h['summary']
            row = {'label': meta['label'], 'map': meta['map'], 'seed': meta['seed'], 'frames': meta['frames'],
                   'standin': meta.get('standin', ''), 'seat': k + 1, 'spec': seat['spec'], 'mode': seat.get('mode', '-'),
                   'house': '%s %s' % (hid, h['name']), 'exit': meta.get('exit'), 'done': meta.get('done'),
                   'first_sight': summ.get('first_sight'), 'enemy_building_seen': h['first'].get('enemy_building_seen'),
                   'first_attack': summ.get('first_attack'), 'killed': summ.get('killed'), 'lost_units': summ.get('lost_units'),
                   'lost_buildings': summ.get('lost_buildings'), 'defeated': summ.get('defeated'),
                   'teams': len(h['team_sizes']), 'mean_team': round(statistics.mean(h['team_sizes']), 2) if h['team_sizes'] else None,
                   'events': h['events'], 'first': h['first'], 'standin_fell': run['fell'], 'units': meta.get('units', 0),
                   'group': group_of(meta['label']), 'end': run['end'], 'stealth_gen': run['gen'],
                   'standin_buildings_lost': sb_all, 'standin_buildings_lost_after_gen': sb_after,
                   'found': watch[hid]['found'] if hid in watch else None}
            row.update(watch_metrics(watch[hid], run['end']) if hid in watch else {m: None for m in WATCH_METRICS})
            row.update(stage3_metrics(h['attack'], watch.get(hid), run, meta['frames']))
            # The LOST lines that the game's own count counts must equal the match summary's losses.
            total = (summ.get('lost_units') or 0) + (summ.get('lost_buildings') or 0)
            row['lost_equals_summary'] = None if row['lost_all'] is None or 'lost_units' not in summ else int(row['lost_all'] == total)
            rows.append(row)
    return rows


def stage3_metrics(attack, rec, run, frames):
    """Stage 3 (README "Stage 3"): the first hit in the stand-in's base (frame, units of its window), attack teams sent per
    10,000 frames and their median size, frames with more than 4,000 spare credits and a factory idle. None when the run's
    exe wrote no ATTACKSUM line; a first hit of -1 and a median size of -1 did not happen."""
    out = {m: None for m in STAGE3_METRICS}
    if rec is not None and rec['watch']:
        hits = [v for victim, v in rec['hits']['base'].items() if victim in run['humans'] and v['first'] is not None]
        first = min(hits, key=lambda v: v['first']) if hits else None
        out['standin_base_hit'] = first['first'] if first else -1
        out['standin_base_hit_units'] = first['units'] if first else None
    if attack is not None:
        span = max(1, run['end'] or frames)
        out['sent'] = attack.get('sent')
        out['sent_per_10k'] = round(attack.get('sent', 0) * 10000.0 / span, 2)
        out['median_size'] = attack.get('median_size')
        out['rich_idle_frames'] = attack.get('rich_idle_frames')
    return out


STAGE3_METRICS = ['standin_base_hit', 'standin_base_hit_units', 'sent', 'sent_per_10k', 'median_size', 'rich_idle_frames']
STAGE3_GROUP = [('standin_base_hit', 0, 'first hit in the stand-in\'s base'), ('standin_base_hit_units', 0, 'its size (units in 900 frames)'),
                ('sent_per_10k', 2, 'attack teams sent per 10,000 frames'), ('median_size', 0, 'their median size'),
                ('rich_idle_frames', 0, 'frames >4,000 spare with a factory idle'), ('lost_units', 0, 'computer units lost'),
                ('killed', 0, 'computer kills'), ('loss_rate', 2, 'units lost per game minute harassed')]


def stage3_table(rows):
    """The stage-3 medians per group and mode; "[n of m]": the seats in which it happened (the rest are left out)."""
    out = ['### Stage 3: attacks (medians per group and mode; "[n of m]": the seats in which it happened)', '',
           '| group | mode | seats | ' + ' | '.join(t for _, _, t in STAGE3_GROUP) + ' | stand-in base fell |',
           '|' + '---|' * (4 + len(STAGE3_GROUP))]
    groups = {}
    for r in rows:
        if r.get('sent') is None:
            continue
        groups.setdefault((r['group'], r['mode']), []).append(r)
    for (g, mode), rs in sorted(groups.items()):
        cells = [median_cell([r[m] for r in rs], d) for m, d, _ in STAGE3_GROUP]
        runs = {r['label']: r['standin_fell'] for r in rs}
        fell = [f for f in runs.values() if f is not None]
        out.append('| %s | %s | %d | %s | %s |' % (g, mode, len(rs), ' | '.join(cells),
                                                ('%d of %d, median %d' % (len(fell), len(runs), statistics.median(fell))) if fell else
                                                '0 of %d' % len(runs)))
    if not groups:
        out.append('| (no ATTACKSUM lines) |' + ' |' * (3 + len(STAGE3_GROUP)))
    return out


def fmt(v):
    return '' if v is None else str(v)


def group_of(label):
    """A run's group: its label without the mode, the seed and the seat order (harass_poke_default, find_g_canyon_hard_turtle_u10)."""
    g = re.sub(r'_(new|classic)_\d+', '', label)
    return re.sub(r'_\d+_(ab|ba)$', '', g)


def median_cell(values, digits=0):
    """The median of the values that happened (not None, not negative) and, when some did not, "[n of m]"."""
    xs = [x for x in values if x is not None and x >= 0]
    note = '' if len(xs) == len(values) else ' [%d of %d]' % (len(xs), len(values))
    if not xs:
        return 'none' + note
    m = statistics.median(xs)
    return ('%.*f' % (digits, m) if digits else '%d' % round(m)) + note


GROUP_METRICS = [('enemy_building_seen', 0, 'enemy building first seen'), ('first_hit', 0, 'first hit on an enemy building'),
                 ('first_hit_units', 0, 'units in its first 900 frames'),
                 ('first_base_hit', 0, 'first hit on a building in an enemy base'), ('first_base_hit_units', 0, 'units in its first 900 frames'),
                 ('first_attack', 0, 'first attack launch'),
                 ('noscout_before', 0, 'no scout out, before the first'), ('noscout_between', 0, 'no scout out, between scouts'),
                 ('harass_frames', 0, 'harassment frames'), ('loss_rate', 2, 'losses per game minute harassed'),
                 ('loss_rate_near', 2, 'of them within 25 cells'), ('loss_rate_band', 2, 'of them 15 to 25 cells (beyond the leash)'),
                 ('picks_harassed', 0, 'attack picks while harassed'),
                 ('harv_share_harassed', 1, '% harvesters working while harassed'), ('lost_units', 0, 'units lost'),
                 ('killed', 0, 'kills')]


def stage_tables(rows):
    """The round-2 tables: stage 2 per harassed seat, stage 1 per seat, the stealth stand-ins, and medians per group and
    mode."""
    out = ['### Stage 2: harassment (computer seats against a scripted stand-in)', '',
           'Losses are the computer\'s counted `LOST` lines (sales left out; their total equals the match summary\'s). "Within 25" '
           'is the base area of the spans; "farther" is mostly its attack teams dying at the stand-in\'s base. "Defenders lost '
           'beyond the leash" is the losses between 15 cells (leptons, as the defence) and 25 cells; the defence\'s own column '
           'counts its `DEFENCE_LOSS` lines beyond the leash ("new" only: classic has no defence lines).', '',
           '| label | mode | harassment frames (spans) | losses harassed: all / within 25 / farther | defenders lost beyond the leash (15-25 cells) | the defence\'s own beyond the leash | per game minute harassed: all / within 25 / 15-25 | losses whole match (beyond leash) [sold] | attack picks harassed / all | % harvesters working harassed (whole match) | base survived (buildings lost) | units lost | kills | stand-in base fell |',
           '|---|---|---|---|---|---|---|---|---|---|---|---|---|---|']
    n = 0
    for r in rows:
        if '@' not in (r['standin'] or ''):
            continue
        n += 1
        out.append('| %s | %s | %s (%s) | %s / %s / %s | %s | %s | %s / %s / %s | %s (%s) [%s] | %s / %s | %s (%s) | %s (%s) | %s | %s | %s |' % (
            r['label'], r['mode'], fmt(r['harass_frames']), fmt(r['harass_spans']), fmt(r['lost_harassed']), fmt(r['lost_harassed_near']),
            fmt(r['lost_harassed_far']), fmt(r['lost_leash_band']), fmt(r['defence_lost_beyond']) or '-', fmt(r['loss_rate']),
            fmt(r['loss_rate_near']), fmt(r['loss_rate_band']), fmt(r['lost_all']), fmt(r['lost_beyond_all']), fmt(r['sold_all']),
            fmt(r['picks_harassed']) or 'left out', fmt(r['picks']), fmt(r['harv_share_harassed']), fmt(r['harv_share_all']),
            'no' if r['defeated'] else 'yes', fmt(r['lost_buildings']), fmt(r['lost_units']), fmt(r['killed']), fmt(r['standin_fell'])))
    if not n:
        out.append('| (no scripted stand-in) |' + ' |' * 13)
    out += ['', '### Stage 1: scouts and the first hit (every computer seat)', '',
            '"First hit on a building in an enemy base": the first time its units damage a building within 25 cells of another '
            'house\'s base (`FIRSTBASEHIT`, the plan\'s "first attack that reaches your base"); -1 none.', '',
            '| label | mode | no scout out before the first | between scouts | enemy building first seen | first hit on an enemy building (units in 900 frames) | first hit on a building in an enemy base (units in 900 frames) | first attack launch | stand-in base fell |',
            '|---|---|---|---|---|---|---|---|---|']
    for r in rows:
        out.append('| %s | %s | %s | %s | %s | %s (%s) | %s (%s) | %s | %s |' % (
            r['label'], r['mode'], fmt(r['noscout_before']), fmt(r['noscout_between']), fmt(r['enemy_building_seen']), fmt(r['first_hit']),
            fmt(r['first_hit_units']), fmt(r['first_base_hit']), fmt(r['first_base_hit_units']), fmt(r['first_attack']), fmt(r['standin_fell'])))
    out += [''] + stealth_table(rows)
    out += ['', '### Groups: medians per group and mode ("[n of m]": the runs in which it happened; the rest are left out)', '',
            '| group | mode | seats | ' + ' | '.join(t for _, _, t in GROUP_METRICS) + ' | computer defeated | stand-in base fell |',
            '|' + '---|' * (5 + len(GROUP_METRICS))]
    groups = {}
    for r in rows:
        groups.setdefault((r['group'], r['mode']), []).append(r)
    for (g, mode), rs in sorted(groups.items()):
        cells = [median_cell([r[m] for r in rs], d) for m, d, _ in GROUP_METRICS]
        runs = {r['label']: r['standin_fell'] for r in rs}
        fell = [f for f in runs.values() if f is not None]
        has_standin = any(r['standin'] for r in rs)
        out.append('| %s | %s | %d | %s | %d of %d | %s |' % (g, mode, len(rs), ' | '.join(cells), sum(1 for r in rs if r['defeated']), len(rs),
                                                         ('%d of %d, median %d' % (len(fell), len(runs), statistics.median(fell)) if fell else
                                                          '0 of %d' % len(runs)) if has_standin else '-'))
    return out


def stealth_table(rows):
    """The two stealth stand-ins: when the generator stood, when the computer found the base, its first hit there, and
    the stand-in's fall and buildings lost."""
    out = ['### The stealth stand-ins', '',
           '`stealth`: generator at frame 300 (the stress case); `stealthlate`: at frame 8,000 (`STEALTH_LATE_FRAME`). "Found": '
           'the search\'s `BASE state=found` ("new" only); the first enemy building seen and the first hit in the base are for '
           'both modes. The stand-in\'s buildings lost are its counted `LOST` lines.', '',
           '| label | stand-in | mode | generator stood | base found | enemy building first seen | first hit in its base | stand-in base fell | stand-in buildings lost (after the generator stood) |',
           '|---|---|---|---|---|---|---|---|---|']
    n = 0
    for r in rows:
        if r['standin'] not in ('stealth', 'stealthlate'):
            continue
        n += 1
        out.append('| %s | %s | %s | %s | %s | %s | %s | %s | %s (%s) |' % (
            r['label'], r['standin'], r['mode'], fmt(r['stealth_gen']) or 'not made', fmt(r['found']) or '-', fmt(r['enemy_building_seen']),
            fmt(r['first_base_hit']), fmt(r['standin_fell']), fmt(r['standin_buildings_lost']), fmt(r['standin_buildings_lost_after_gen'])))
    if not n:
        out.append('| (no stealth stand-in) |' + ' |' * 8)
        return out
    out += ['', '| stand-in | mode | runs | generator stood | base found | first hit in its base | stand-in base fell | stand-in buildings lost after the generator stood |',
            '|---|---|---|---|---|---|---|---|']
    groups = {}
    for r in rows:
        if r['standin'] in ('stealth', 'stealthlate'):
            groups.setdefault((r['standin'], r['mode']), []).append(r)
    for (st, mode), rs in sorted(groups.items()):
        fell = [r['standin_fell'] for r in rs if r['standin_fell'] is not None]
        out.append('| %s | %s | %d | %s | %s | %s | %s | %s |' % (
            st, mode, len(rs), median_cell([r['stealth_gen'] for r in rs]), median_cell([r['found'] for r in rs]),
            median_cell([r['first_base_hit'] for r in rs]),
            ('%d of %d, median %d' % (len(fell), len(rs), statistics.median(fell))) if fell else '0 of %d' % len(rs),
            median_cell([r['standin_buildings_lost_after_gen'] for r in rs])))
    return out


def cmd_sum(args):
    p = argparse.ArgumentParser(prog='aimatch.py sum')
    p.add_argument('folder')
    p.add_argument('--md', default='')
    p.add_argument('--csv', default='')
    p.add_argument('--pair-by', default='mode', help='seat field the paired comparison compares: mode or spec')
    a = p.parse_args(args)
    results = a.folder if os.path.basename(a.folder.rstrip('/\\')) == 'results' else os.path.join(a.folder, 'results')
    rows = seat_rows(results)
    events = sorted({e for r in rows for e in r['events']})
    md = ['| label | map | seed | stand-in | seat | spec | ' + ' | '.join(METRICS) + ' | events (count@first frame) |',
          '|' + '---|' * (7 + len(METRICS))]
    for r in rows:
        ev = ' '.join('%s=%d@%d' % (e, r['events'][e], r['first'][e]) for e in sorted(r['events']))
        md.append('| %s | %s | %s | %s | %d | %s | %s | %s |' % (r['label'], r['map'], r['seed'], r['standin'] or '-', r['seat'], r['spec'],
                                                            ' | '.join(fmt(r[m]) for m in METRICS), ev))
    md += ['', '### Paired comparison (same map, seed and frames; seats swapped)', '']
    md += paired(rows, a.pair_by)
    md += ['', '### Scripted stand-in (code/standplayer.cpp)', '']
    md += player_table(results)
    md += ['', '### The edge of the scout killer (StandWatch)', '']
    md += watch_table(results)
    md += [''] + stage_tables(rows)
    md += [''] + stage3_table(rows)
    md += ['', '### Reach of the scripted stand-ins (README "The tables of round 2")', '']
    md += reach_table(results)[0]
    text = '\n'.join(md) + '\n'
    if a.md:
        open(a.md, 'w').write(text)
    else:
        print(text)
    if a.csv:
        cols = ['label', 'group', 'map', 'seed', 'frames', 'units', 'standin', 'seat', 'spec', 'mode', 'house', 'exit', 'done'] + METRICS + \
            WATCH_METRICS + RUN_METRICS + STAGE3_METRICS
        with open(a.csv, 'w') as f:
            f.write(','.join(cols + ['n_' + e for e in events] + ['f_' + e for e in events]) + '\n')
            for r in rows:
                f.write(','.join([fmt(r[c]) for c in cols] + [fmt(r['events'].get(e)) for e in events] + [fmt(r['first'].get(e)) for e in events]) + '\n')
    return 0


def paired(rows, by):
    """Runs of one map, seed and frame count whose seats hold the same specs in another order form a pair. For each
    value of the seat field (for example "new" and "classic") the metric is averaged over every seat that has it in
    the pair, so a start's advantage counts for both sides."""
    runs = {}
    for r in rows:
        runs.setdefault(r['label'], []).append(r)
    groups = {}
    for label, seats in runs.items():
        key = (seats[0]['map'], seats[0]['seed'], seats[0]['frames'], seats[0]['standin'], tuple(sorted(s['spec'] for s in seats)))
        groups.setdefault(key, []).append(seats)
    out = ['| map | seed | stand-in | %s | runs | ' % by + ' | '.join(METRICS) + ' |', '|' + '---|' * (5 + len(METRICS))]
    for key, members in sorted(groups.items(), key=lambda kv: (kv[0][0], kv[0][1])):
        orders = {tuple(s['spec'] for s in m) for m in members}
        if len(orders) < 2:
            continue
        values = sorted({s[by] for m in members for s in m})
        for v in values:
            cells = []
            for metric in METRICS:
                every = [s[metric] for m in members for s in m if s[by] == v]
                xs = [x for x in every if x is not None and x >= 0]
                # A first-frame metric of -1 (never happened) is left out of the mean and counted.
                note = '' if len(xs) == len(every) else ' [%d of %d]' % (len(xs), len(every))
                cells.append(('%.1f' % statistics.mean(xs) if xs else 'none') + note)
            out.append('| %s | %s | %s | %s | %d | %s |' % (key[0], key[1], key[3] or '-', v, len(members), ' | '.join(cells)))
    if len(out) == 2:
        out.append('| (no pairs) |' + ' |' * (4 + len(METRICS)))
    return out


PLAYER_LINE = re.compile(r'\[BENCHPLAY\] frame=(\d+) player (?:squad=(\S+) )?([A-Z]+)\b(.*)$')


def read_player(txt):
    """The scripted stand-in's lines of one run: per squad the waves, units made and lost, sorties, phase entries (count
    and first frame), orders, and the frames spent fighting (ENGAGE, the plan's "harassment")."""
    squads = {}
    last = {}
    end = 0
    for line in open(txt, errors='replace'):
        m = PLAYER_LINE.search(line)
        f = re.search(r'\bframe=(\d+)', line)
        if f:
            end = max(end, int(f.group(1)))
        if not m:
            continue
        frame, squad, ev, rest = int(m.group(1)), m.group(2) or '-', m.group(3), m.group(4)
        q = squads.setdefault(squad, {'made': 0, 'lost': 0, 'waves': 0, 'sorties': 0, 'orders': 0, 'engage_frames': 0,
                                      'phases': {}, 'first': {}})
        if ev == 'WAVE':
            q['waves'] += 1
            q['made'] += int(re.search(r'made=(\d+)', rest).group(1))
        elif ev == 'LOSS':
            q['lost'] += int(re.search(r'lost=(\d+)', rest).group(1))
        elif ev == 'ORDER':
            q['orders'] += 1
        elif ev == 'PHASE':
            frm = re.search(r'from=(\w+) to=(\w+)', rest)
            to = frm.group(2)
            q['phases'][to] = q['phases'].get(to, 0) + 1
            q['first'].setdefault(to, frame)
            if squad in last:
                q['engage_frames'] += frame - last.pop(squad)
            if to == 'ENGAGE':
                last[squad] = frame
            if to == 'ADVANCE' and frm.group(1) in ('REST', 'GONE'):
                q['sorties'] += 1
    for squad, frame in last.items():
        squads[squad]['engage_frames'] += max(0, end - frame)
    return squads, end


def player_table(results):
    # The stand-in's own losses per game minute (900 frames, plan "How to read the numbers") of its fighting frames. This
    # is NOT the plan's stage-2 headline (the computer's losses per game minute of harassment): README "What the tables
    # do not give".
    out = ['| label | stand-in | squad | waves | units made | stand-in units lost | sorties | fighting frames | stand-in losses per game minute fighting (900 frames) | phases (count@first) |',
           '|---|---|---|---|---|---|---|---|---|---|']
    n = 0
    for meta_path in sorted(glob.glob(os.path.join(results, '*.json'))):
        meta = json.load(open(meta_path))
        txt = meta_path[:-5] + '.txt'
        if '@' not in (meta.get('standin') or '') or not os.path.exists(txt):
            continue
        squads, _ = read_player(txt)
        for squad, q in sorted(squads.items()):
            if squad == '-':
                continue
            rate = '%.2f' % (q['lost'] * 900.0 / q['engage_frames']) if q['engage_frames'] else ''
            ph = ' '.join('%s=%d@%d' % (k, q['phases'][k], q['first'][k]) for k in sorted(q['phases']))
            out.append('| %s | %s | %s | %d | %d | %d | %d | %d | %s | %s |' % (meta['label'], meta['standin'], squad, q['waves'], q['made'],
                                                                         q['lost'], q['sorties'], q['engage_frames'], rate, ph))
            n += 1
    if not n:
        out.append('| (no scripted stand-in) |' + ' |' * 9)
    return out


ORDER_ATTACK = re.compile(r'mission=attack target=([^#\s]+)#(\d+) at=(\d+),(\d+) units=(\d+) from=(\d+),(\d+)')
ORDER_MOVE = re.compile(r'mission=\w+ at=(\d+),(\d+) units=(\d+) from=(\d+),(\d+)')
HARVESTER_TYPES = ('HARV', 'WEED')
BASE_REACH = 25         # cells from a computer's start: its base area for the reach table


def computer_starts(txt, meta):
    """{house id: start cell} of the computer houses of a run, from the MATCH lines' spawn and the map's waypoints."""
    spawns = {}
    for line in open(txt, errors='replace'):
        m = re.search(r'\[AI\] f=\d+ h=(\d+) [^:]*: MATCH computer:.* spawn (-?\d+)', line)
        if m:
            spawns[m.group(1)] = int(m.group(2))
    try:
        cells = map_info(map_source(meta.get('data', DEFAULT_DATA), meta['map']))['cells']
    except SystemExit:
        return {}
    return {h: cells[s] for h, s in spawns.items() if s in cells}


def cell_distance(a, b):
    dx, dy = abs(a[0] - b[0]), abs(a[1] - b[1])
    return max(dx, dy) + min(dx, dy) // 2


def read_reach_run(txt, meta):
    """What a scripted stand-in's squads reached in one run: per squad the first frame its middle came within BASE_REACH
    cells of a computer's start, the first attack order on a computer building, harvester or armed unit in that area
    (and on a harvester anywhere), the frame and place it was wiped out, and the match's end."""
    starts = list(computer_starts(txt, meta).values())
    squads = {}
    end = None
    standin_fell = None
    human = set()       # the human house's id and name (an older exe named the attacker in FIRSTHIT, a newer gives its id)
    hits = {}           # FIRSTHIT / FIRSTHARV: attacker id or name -> first frame; HARASSON: first frame
    for line in open(txt, errors='replace'):
        s = re.search(r'\[AI\] f=(\d+) h=(\d+) ([^:]*): SUMMARY (human|computer), defeated (\d)', line)
        if s:
            end = int(s.group(1))
            if s.group(4) == 'human':
                human |= {s.group(2), s.group(3)}
                if s.group(5) == '1':
                    standin_fell = end
            continue
        w = re.search(r'\[AI\] f=(\d+) h=\d+ [^:]*: (FIRSTHIT|FIRSTHARV|HARASSON) by=(\S+)', line)
        if w:
            key = 'HARASSON' if w.group(2) == 'HARASSON' else (w.group(2), w.group(3))
            hits.setdefault(key, int(w.group(1)))
            continue
        m = PLAYER_LINE.search(line)
        if not m or not m.group(2):
            continue
        frame, squad, ev, rest = int(m.group(1)), m.group(2), m.group(3), m.group(4)
        q = squads.setdefault(squad, {'near': None, 'hit_base': None, 'hit_building': None, 'hit_harvester': None,
                                      'hit_unit': None, 'engage': 0, 'gone': [], 'last_at': None, 'last_goal': None,
                                      'first_target': None})
        a = ORDER_ATTACK.search(rest)
        mv = ORDER_MOVE.search(rest)
        at = None
        if a:
            at = (int(a.group(6)), int(a.group(7)))
            tcell = (int(a.group(3)), int(a.group(4)))
            kind = 'harvester' if a.group(1) in HARVESTER_TYPES else 'other'
            in_base = any(cell_distance(tcell, c) <= BASE_REACH for c in starts)
            if q['first_target'] is None:
                q['first_target'] = '%s@%d' % (a.group(1), frame)
            if kind == 'harvester' and q['hit_harvester'] is None:
                q['hit_harvester'] = frame
            if in_base and q['hit_base'] is None:
                q['hit_base'] = frame
        elif mv:
            at = (int(mv.group(4)), int(mv.group(5)))
            q['last_goal'] = (int(mv.group(1)), int(mv.group(2)))
        elif ev == 'PHASE':
            p = re.search(r'to=(\w+) .*?at=(\d+),(\d+)', rest)
            if p and p.group(1) == 'ENGAGE':
                q['engage'] += 1
            if p and p.group(1) == 'GONE':
                q['gone'].append((frame, q['last_at']))
            elif p:
                at = (int(p.group(2)), int(p.group(3)))
        if at is not None:
            q['last_at'] = at
            if q['near'] is None and any(cell_distance(at, c) <= BASE_REACH for c in starts):
                q['near'] = frame
    # The measurement lines of an AIWatch build: a fight near a computer's base, the stand-in's first hit on a computer
    # building and on a computer harvester.
    def first(ev):
        xs = [hits[(ev, x)] for x in human if (ev, x) in hits]
        return min(xs) if xs else None
    watch = {'harass': hits.get('HARASSON'), 'building': first('FIRSTHIT'), 'harvester': first('FIRSTHARV'),
             'lines': bool(hits) or any(True for l in open(txt, errors='replace') if 'HARVSTATE' in l)}
    return squads, end, standin_fell, starts, watch


REACH_AIM = {
    # preset: (squad that must reach, what counts from its orders, what counts from the measurement lines, the words)
    'poke': ('main', 'hit_base', 'harass', 'a fight within 25 cells of the computer\'s base (HARASSON), or an attack order there'),
    'group': ('main', 'hit_base', 'harass', 'the same'),
    'rush': ('main', 'hit_base', 'harass', 'the same'),
    'artillery': ('main', 'hit_base', 'building', 'a hit on a computer building (FIRSTHIT), or an attack order within 25 cells'),
    'ambush': ('bait', 'hit_base', 'harass', 'the bait fights within 25 cells of the computer\'s base; the trap\'s fights are counted beside it'),
    'raider': ('main', 'hit_harvester', 'harvester', 'a hit on a computer harvester (FIRSTHARV), or an attack order on one'),
}


def reach_why(q, end, fell, frames):
    """Why a squad did not reach its aim: killed on the way, still on its way (route), or the match ended first."""
    if q is None:
        return 'no squad'
    if q['gone'] and (q['near'] is None or q['gone'][0][0] < q['near']):
        return 'killed on the way (first wave gone at %d)' % q['gone'][0][0]
    if q['near'] is None:
        finished = fell or end or frames
        return 'never within %d cells (route or timing; last goal %s; %s at %s)' % (
            BASE_REACH, q['last_goal'], 'stand-in base fell' if fell else 'match ended', finished)
    return 'came near at %d but attacked nothing there (choice of target; first target %s)' % (q['near'], q['first_target'])


def reach_table(results):
    """For each scripted stand-in run: did the squad that carries the preset's aim reach it, when, and if not why. Then
    per preset, speed and mode: how many runs reached it."""
    rows = []
    for meta_path in sorted(glob.glob(os.path.join(results, '*.json'))):
        meta = json.load(open(meta_path))
        txt = meta_path[:-5] + '.txt'
        tag = meta.get('standin') or ''
        if '@' not in tag or not os.path.exists(txt):
            continue
        preset, fps = tag.split('@')
        squads, end, fell, _, watch = read_reach_run(txt, meta)
        want, field, line, _ = REACH_AIM.get(preset, ('main', 'hit_base', 'harass', ''))
        q = squads.get(want)
        got = [x for x in (q.get(field) if q else None, watch.get(line)) if x is not None]
        got = min(got) if got else None
        mode = meta['seats'][0].get('mode', '-') if meta.get('seats') else '-'
        trap = squads.get('trap')
        rows.append({'label': meta['label'], 'preset': preset, 'fps': int(fps), 'mode': mode, 'seed': meta['seed'], 'units': meta.get('units', 0),
                     'reached': got, 'near': q['near'] if q else None, 'why': '' if got is not None else reach_why(q, end, fell, meta['frames']),
                     'fell': fell, 'trap_engage': trap['engage'] if trap else None})
    out = ['| label | preset | fps | mode | reached (frame) | within 25 cells (frame) | stand-in base fell | why not |',
           '|---|---|---|---|---|---|---|---|']
    for r in rows:
        extra = ' (trap fights %d)' % r['trap_engage'] if r['trap_engage'] is not None else ''
        out.append('| %s | %s | %d | %s | %s%s | %s | %s | %s |' % (r['label'], r['preset'], r['fps'], r['mode'], fmt(r['reached']), extra,
                                                                fmt(r['near']), fmt(r['fell']), r['why']))
    if not rows:
        out.append('| (no scripted stand-in) |' + ' |' * 7)
        return out, rows
    out += ['', '| preset | fps | starting units | mode | runs | reached its aim | median frame reached | aim |', '|---|---|---|---|---|---|---|---|']
    groups = {}
    for r in rows:
        groups.setdefault((r['preset'], r['fps'], r['units'], r['mode']), []).append(r)
    for (preset, fps, units, mode), rs in sorted(groups.items()):
        got = [r['reached'] for r in rs if r['reached'] is not None]
        out.append('| %s | %d | %d | %s | %d | %d | %s | %s |' % (preset, fps, units, mode, len(rs), len(got),
                                                         fmt(int(statistics.median(got))) if got else 'none',
                                                         REACH_AIM.get(preset, ('', '', '', ''))[3]))
    return out, rows


WATCH_LINE = re.compile(r'\[BENCHPLAY\] frame=(\d+) stand watch (ENTERED|KILLED|ESCAPED) (\S+)')


def watch_table(results):
    """The scout killer's edge (StandWatch): enemy vehicles and soldiers that came within its radius, how many died there
    and how many got away, with the frame of the first escape."""
    out = ['| label | stand-in | entered | killed | escaped | still inside at the end | first entry | first escape | escaped (type#id@frame) |',
           '|---|---|---|---|---|---|---|---|---|']
    n = 0
    for meta_path in sorted(glob.glob(os.path.join(results, '*.json'))):
        meta = json.load(open(meta_path))
        txt = meta_path[:-5] + '.txt'
        if not os.path.exists(txt):
            continue
        count = {'ENTERED': 0, 'KILLED': 0, 'ESCAPED': 0}
        first = {}
        escaped = []
        for line in open(txt, errors='replace'):
            m = WATCH_LINE.search(line)
            if not m:
                continue
            frame, ev = int(m.group(1)), m.group(2)
            count[ev] += 1
            first.setdefault(ev, frame)
            if ev == 'ESCAPED':
                escaped.append('%s@%d' % (m.group(3), frame))
        if not count['ENTERED']:
            continue
        inside = count['ENTERED'] - count['KILLED'] - count['ESCAPED']
        out.append('| %s | %s | %d | %d | %d | %d | %s | %s | %s |' % (meta['label'], meta.get('standin', ''), count['ENTERED'], count['KILLED'],
                                                                 count['ESCAPED'], inside, fmt(first.get('ENTERED')), fmt(first.get('ESCAPED')),
                                                                 ' '.join(escaped[:6]) + (' ...' if len(escaped) > 6 else '')))
        n += 1
    if not n:
        out.append('| (no StandWatch lines) |' + ' |' * 8)
    return out


# ---------------------------------------------------------------------------------------------------------------------
CRC_LINE = re.compile(r'\b(SIMCRC|FCRC) frame=(\d+) (.*)$')


def read_checks(txt):
    """(before, after, marks): per-frame checksum fields before and after a load, and the decision lines with frames."""
    before, after, ai_before, ai_after = {}, {}, [], []
    loaded = False
    for line in open(txt, errors='replace'):
        line = line.rstrip('\n')
        if 'saveload_load' in line:
            loaded = True
            continue
        m = CRC_LINE.search(line)
        if m:
            fields = dict(kv.split('=', 1) for kv in m.group(3).split() if '=' in kv)
            (after if loaded else before)[(m.group(1), int(m.group(2)))] = fields
            continue
        a = AI_LINE.search(line)
        if a:
            (ai_after if loaded else ai_before).append((int(a.group(1)), line[line.index('[AI]'):]))
    return before, after, ai_before, ai_after, loaded


def compare_checks(ref, test, start=0):
    """First frame >= start at which test differs from ref, per field, and the count of differing frames."""
    first_any = None
    first_field = {}
    differing = 0
    common = 0
    for key in sorted(test, key=lambda k: (k[1], k[0])):
        if key[1] < start or key not in ref:
            continue
        common += 1
        # Only fields both runs print: an older exe writes fewer parts. crc= hashes the image, not the game.
        bad = [f for f in sorted(set(ref[key]) & set(test[key])) if f != 'crc' and ref[key][f] != test[key][f]]
        if bad:
            differing += 1
            if first_any is None:
                first_any = (key, bad)
            for f in bad:
                first_field.setdefault(f, key[1])
    return {'common': common, 'differing': differing, 'first': first_any, 'first_field': first_field}


def compare_ai(ref, test, start):
    r = [l for f, l in ref if f >= start]
    t = [l for f, l in test if f >= start]
    for i in range(min(len(r), len(t))):
        if r[i] != t[i]:
            return {'matched': i, 'ref': r[i], 'test': t[i], 'ref_count': len(r), 'test_count': len(t)}
    return {'matched': min(len(r), len(t)), 'ref': None, 'test': None, 'ref_count': len(r), 'test_count': len(t)}


def cmd_cmp(args):
    p = argparse.ArgumentParser(prog='aimatch.py cmp')
    p.add_argument('ref', help='the unbroken run (.txt)')
    p.add_argument('test', help='the run to check (.txt); if it loaded a save, its frames after the load are compared')
    p.add_argument('--json', default='')
    a = p.parse_args(args)
    rb, ra, rai, raa, _ = read_checks(a.ref)
    tb, ta, tai, taa, loaded = read_checks(a.test)
    ref_all = dict(rb)
    ref_all.update(ra)
    report = {'ref': a.ref, 'test': a.test, 'loaded': loaded}
    report['before_load'] = compare_checks(ref_all, tb)
    if loaded:
        start = min(k[1] for k in ta) if ta else 0
        report['after_load_from'] = start
        report['after_load'] = compare_checks(ref_all, ta)
        report['decisions_after_load'] = compare_ai(rai + raa, taa, start)
    print_cmp(report)
    if a.json:
        json.dump(report, open(a.json, 'w'), indent=1, default=str)
    return 0


def print_cmp(r):
    def one(name, c):
        if c['first'] is None:
            print('%s: %d frame lines compared, all equal' % (name, c['common']))
        else:
            (kind, frame), fields = c['first']
            print('%s: %d frame lines compared, %d differ; first at frame %d (%s): %s' % (name, c['common'], c['differing'], frame, kind, ', '.join(fields)))
            print('   first frame per field: ' + ', '.join('%s %d' % kv for kv in sorted(c['first_field'].items(), key=lambda kv: kv[1])))
    one('before the load' if r['loaded'] else 'whole run', r['before_load'])
    if r['loaded']:
        one('after the load (from frame %d)' % r['after_load_from'], r['after_load'])
        d = r['decisions_after_load']
        if d['ref'] is None:
            print('decision lines after the load: %d of %d (ref %d) equal' % (d['matched'], d['test_count'], d['ref_count']))
        else:
            print('decision lines after the load: first %d equal, then\n   ref : %s\n   test: %s' % (d['matched'], d['ref'], d['test']))


def cmd_saveload(args):
    p = argparse.ArgumentParser(prog='aimatch.py saveload', add_help=False)
    p.add_argument('--save', type=int, required=True, help='frame N to save at; the load follows on frame N+1')
    known, rest = p.parse_known_args(args)
    m = match_parser().parse_args(rest)
    base = m.label
    unbroken = [x if x != base else base + '_unbroken' for x in rest]
    loaded = [x if x != base else base + '_saveload' for x in rest] + ['--saveload', '%d:%d' % (known.save, known.save + 1)]
    for argv in (unbroken, loaded):
        if not finished(argv):
            code = run_match(argv)
            if code in (97, 98):
                print('STOP: %s ended %d' % (label_of(argv), code))
                return code
    res = os.path.join(m.out, 'results')
    return cmd_cmp([os.path.join(res, base + '_unbroken.txt'), os.path.join(res, base + '_saveload.txt'),
                    '--json', os.path.join(res, base + '_saveload_cmp.json')])


# ---------------------------------------------------------------------------------------------------------------------
def map_info(path):
    text = open(path, encoding='latin-1').read()
    wps = {}
    m = re.search(r'^\[Waypoints\]\s*$(.*?)(^\[|\Z)', text, re.M | re.S)
    if m:
        for line in m.group(1).splitlines():
            if '=' in line:
                k, v = line.split('=', 1)
                try:
                    k, v = int(k), int(v.split(';')[0])
                except ValueError:
                    continue
                if 0 <= k < 8:
                    wps[k] = (v % 1000, v // 1000)
    def key(name, section='Basic'):
        sec = re.search(r'^\[%s\]\s*$(.*?)(^\[|\Z)' % section, text, re.M | re.S)
        r = re.search(r'^%s=(.*)$' % name, sec.group(1) if sec else '', re.M)
        return r.group(1).strip() if r else ''
    # The game uses waypoints 0 onward without a gap as the starts of an official map (scenario.cpp Assign_Start_Positions).
    run = 0
    while run in wps:
        run += 1
    return {'map': os.path.basename(path), 'name': key('Name'), 'starts': run, 'waypoints': sorted(wps), 'cells': wps,
            'max_players': key('MaxPlayer'), 'size': key('Size', 'Map'), 'local': key('LocalSize', 'Map')}


def cmd_maps(args):
    p = argparse.ArgumentParser(prog='aimatch.py maps')
    p.add_argument('--data', default=DEFAULT_DATA)
    p.add_argument('--queue', default='', help='write a queue of reach runs to this file')
    p.add_argument('--exe', default='')
    p.add_argument('--out', default='')
    p.add_argument('--reach', default='', help='read the finished reach runs in this results folder and print the table')
    a = p.parse_args(args)
    maps = []
    for sub in ('Standards', 'Firestorm'):
        for path in sorted(glob.glob(os.path.join(a.data, 'Maps', sub, '*.map'))):
            info = map_info(path)
            info['folder'] = sub
            maps.append(info)
    if a.queue:
        lines = []
        for info in maps:
            if info['starts'] < 2:
                continue
            argv = ['--label', 'reach_' + info['map'][:-4], '--exe', a.exe, '--out', a.out, '--data', a.data, '--map', info['map'],
                    '--seed', '1', '--frames', '40', '--player', '--starts', '0', '--no-checksum', '--seat', 'nod:easy:balanced']
            k = 0
            for unit in ('BGGY', 'HVR'):
                for s in range(1, info['starts']):
                    fx, fy = info['cells'][s]
                    tx, ty = info['cells'][0]
                    argv += ['--bench', 'Go%d=%s:%d:%d:%d:%d:20' % (k, unit, fx, fy, tx, ty)]
                    k += 1
                fx, fy = info['cells'][0]
                tx, ty = info['cells'][1]
                argv += ['--bench', 'Go%d=%s:%d:%d:%d:%d:20' % (k, unit, fx, fy, tx, ty)]
                k += 1
            lines.append(' '.join(shlex.quote(x) for x in argv))
        open(a.queue, 'w').write('\n'.join(lines) + '\n')
        print('%d reach runs written to %s' % (len(lines), a.queue))
    reach = read_reach(a.reach) if a.reach else {}
    print('| map | folder | name | starts | waypoints 0-7 | ground reach (zone of each start) | hover reach |')
    print('|---|---|---|---|---|---|---|')
    for info in maps:
        r = reach.get(info['map'][:-4], {})
        print('| %s | %s | %s | %d | %s | %s | %s |' % (info['map'], info['folder'], info['name'], info['starts'],
                                                     ','.join(map(str, info['waypoints'])), r.get('BGGY', ''), r.get('HVR', '')))
    return 0


def read_reach(results):
    """Per map and unit type: the movement zone of every start, from the Go orders' "zones" lines (start 0 is the
    target of every order but the last, which goes from start 0 to start 1)."""
    out = {}
    for meta_path in glob.glob(os.path.join(results, 'reach_*.json')):
        meta = json.load(open(meta_path))
        name = meta['label'][len('reach_'):]
        log = meta_path[:-5] + '.log'
        if not os.path.exists(log):
            continue
        made = {}
        zones = {}
        gos = [b for b in meta['argv'] if b.startswith('Go')]
        go_specs = {}
        for i, x in enumerate(meta['argv']):
            if x.startswith('Go') and '=' in x:
                n, spec = x.split('=', 1)
                t, fx, fy, tx, ty, fr = spec.split(':')
                go_specs[int(n[2:])] = (t, (int(fx), int(fy)), (int(tx), int(ty)))
        lines = [l for l in open(log, errors='replace') if '[BENCHPLAY]' in l]
        order = 0
        unit_zones = {}
        for l in lines:
            m = re.search(r'go (\w+) #(\d+) zones mzone=(-?\d+) from=(-?\d+) want=(-?\d+)', l)
            if m:
                # Orders fire in index order on one frame, so the n-th zones line is order n.
                while order in go_specs and go_specs[order][0] != m.group(1):
                    order += 1
                if order in go_specs:
                    unit_zones.setdefault(m.group(1), []).append((order, int(m.group(4)), int(m.group(5))))
                order += 1
        info = map_info(map_source(meta['data'], name + '.map'))
        for unit, items in unit_zones.items():
            zone_of = {}
            for n, zf, zw in items:
                t, frm, to = go_specs[n]
                s_from = [s for s, c in info['cells'].items() if c == frm]
                s_to = [s for s, c in info['cells'].items() if c == to]
                if s_from:
                    zone_of.setdefault(s_from[0], zf)
                if s_to:
                    zone_of.setdefault(s_to[0], zw)
            parts = ['%d:%d' % (s, zone_of[s]) for s in sorted(zone_of)]
            groups = len(set(zone_of.values()))
            out.setdefault(name, {})[unit] = ('all one zone' if groups == 1 else '%d zones' % groups) + ' (' + ' '.join(parts) + ')'
    return out


# ---------------------------------------------------------------------------------------------------------------------
# The phase2 check (plan C32): the local key [Benchmark] Phase2Opt picks one of two ways to compute a computer's sight
# (aivision.cpp: the stamp grid or the plain walk). Both must give the same simulation and the same memory digest.
PHASE2_MAPS = [('g_canyon.map', ['gdi:hard:steamroller:new', 'nod:hard:turtle:new']),
               ('springs.map', ['nod:hard:steamroller:new', 'gdi:hard:guerrilla:new']),
               ('forestfr.map', ['gdi:hard:steamroller:new', 'nod:hard:turtle:new', 'nod:medium:rusher:new', 'gdi:easy:balanced:new'])]
PHASE2_SEEDS = [2110, 4242, 90125]


def phase2_runs(exe, out, data, frames):
    runs = []
    for mp, seats in PHASE2_MAPS:
        for seed in PHASE2_SEEDS:
            for opt in ('yes', 'no'):
                argv = ['--label', 'p2_%s_%d_%s' % (mp[:-4], seed, opt), '--exe', exe, '--out', out, '--data', data, '--map', mp,
                        '--seed', str(seed), '--frames', str(frames), '--draw-every', '1', '--bench', 'Phase2Opt=%s' % opt]
                for s in seats:
                    argv += ['--seat', s]
                runs.append(argv)
    return runs


def cmd_phase2(args):
    p = argparse.ArgumentParser(prog='aimatch.py phase2')
    p.add_argument('--exe', required=True)
    p.add_argument('--out', required=True)
    p.add_argument('--data', default=DEFAULT_DATA)
    p.add_argument('--frames', type=int, default=10000)
    p.add_argument('--workers', type=int, default=2)
    p.add_argument('--md', default='', help='write the table here')
    p.add_argument('--table-only', action='store_true', help='only read finished runs')
    a = p.parse_args(args)
    runs = phase2_runs(a.exe, a.out, a.data, a.frames)
    if not a.table_only:
        os.makedirs(a.out, exist_ok=True)
        qfile = os.path.join(a.out, 'phase2.queue')
        open(qfile, 'w').write('\n'.join(' '.join(shlex.quote(x) for x in r) for r in runs) + '\n')
        code = cmd_queue([qfile, '--workers', str(a.workers)])
        if code:
            return code
    res = os.path.join(a.out, 'results')
    md = ['| map | seed | computers | frame lines compared | differing | first differing frame and fields | [AI] lines (yes / no) | first differing [AI] line |',
          '|---|---|---|---|---|---|---|---|']
    for mp, seats in PHASE2_MAPS:
        for seed in PHASE2_SEEDS:
            y = os.path.join(res, 'p2_%s_%d_yes.txt' % (mp[:-4], seed))
            n = os.path.join(res, 'p2_%s_%d_no.txt' % (mp[:-4], seed))
            if not (os.path.exists(y) and os.path.exists(n)):
                md.append('| %s | %d | %d | missing | | | | |' % (mp, seed, len(seats)))
                continue
            yb, ya, yai, yaa, _ = read_checks(y)
            nb, na, nai, naa, _ = read_checks(n)
            ref = dict(yb)
            ref.update(ya)
            test = dict(nb)
            test.update(na)
            c = compare_checks(ref, test)
            fields = sorted({f for k in ref for f in ref[k]})
            d = compare_ai(yai + yaa, nai + naa, 0)
            first = 'none' if c['first'] is None else 'frame %d: %s' % (c['first'][0][1], ', '.join(c['first'][1]))
            first_ai = 'none' if d['ref'] is None and d['ref_count'] == d['test_count'] else '%s / %s' % (d['ref'], d['test'])
            md.append('| %s | %d | %d | %d (fields %s) | %d | %s | %d / %d | %s |' % (mp, seed, len(seats), c['common'], ' '.join(f for f in fields if f != 'crc'),
                                                                     c['differing'], first, d['ref_count'], d['test_count'], first_ai))
    text = '\n'.join(md) + '\n'
    if a.md:
        open(a.md, 'w').write(text)
    print(text)
    return 0


# ---------------------------------------------------------------------------------------------------------------------
# The slice-1 matrix (plan "How every stage is measured" and the "Measured" paragraphs of stages 1 and 2). Run time
# model for the sizing: MATRIX_SEC_START seconds per run plus MATRIX_SEC_PER_KFRAME per 1,000 frames at DrawEvery=4.
# The dry run (28 runs, two workers, other lanes' load 20-99 %) took 84 s per run on average, 3.4 s per 1,000 frames
# all in; the model gives 111 s for a 24,000-frame run, a third more, as room for four workers at once.
MATRIX_SEEDS = [2110, 4242, 90125, 1337, 31415]
MATRIX_SEC_START = 15.0
MATRIX_SEC_PER_KFRAME = 4.0
MATRIX_HOURS = 3.0
MATRIX_WORKERS = 4


def matrix_runs():
    """(group, label, frames, match arguments without --exe/--out/--data) for every run of the matrix."""
    runs = []

    def add(group, label, frames, args):
        runs.append((group, label, frames, ['--label', label, '--frames', str(frames)] + args))

    # 1. Stage 1, finding the base: the stand-in that sits against one computer, before (classic) and after (new).
    for mp, frames, levels in (('g_canyon.map', 24000, ['easy', 'medium', 'hard']), ('forestfr.map', 30000, ['hard'])):
        for level in levels:
            for style in ('steamroller', 'turtle'):
                for mode in ('new', 'classic'):
                    for seed in MATRIX_SEEDS:
                        add('find', 'find_%s_%s_%s_%s_%d' % (mp[:-4], level, style, mode, seed), frames,
                            ['--map', mp, '--seed', str(seed), '--standin', 'sits', '--seat', 'nod:%s:%s:%s' % (level, style, mode)])
    # 2. Stage 1 stand-ins with a trick: walled, stealth, scout killer, second yard in a corner (Hard Steamroller).
    for standin in ('walled', 'stealth', 'scoutkill', 'corneryard'):
        side = 'gdi' if standin in NOD_STANDINS else 'nod'    # the computer plays the other side from the stand-in
        for mode in ('new', 'classic'):
            for seed in MATRIX_SEEDS:
                add('trick', 'trick_%s_%s_%d' % (standin, mode, seed), 24000,
                    ['--map', 'g_canyon.map', '--seed', str(seed), '--standin', standin, '--seat', '%s:hard:steamroller:%s' % (side, mode)])
    # 3. The two-start map.
    for mode in ('new', 'classic'):
        for seed in MATRIX_SEEDS:
            add('two', 'two_springs_%s_%d' % (mode, seed), 20000,
                ['--map', 'springs.map', '--seed', str(seed), '--standin', 'sits', '--seat', 'nod:hard:steamroller:%s' % mode])
    # 4. Tread Lightly: starts 6 and 7 are out of reach for ground units. The stand-in sits on a reachable start and the
    #    search must not stall on the two it cannot reach (reaching them is stage 1b: no target for "first seen").
    for label, starts, seed in (('reach_tread_l_a', '0,4', 2110), ('reach_tread_l_b', '3,1', 4242)):
        add('reach', label, 30000, ['--map', 'tread_l.map', '--seed', str(seed), '--standin', 'sits', '--starts', starts,
                                    '--seat', 'nod:hard:steamroller:new'])
    # 5. New against classic, seats swapped (the seat order decides the start), the new seat's side alternating by seed.
    for k, seed in enumerate(MATRIX_SEEDS):
        a, b = ('gdi', 'nod') if k % 2 == 0 else ('nod', 'gdi')
        seats = ['%s:hard:steamroller:new' % a, '%s:hard:steamroller:classic' % b]
        for order, ss in (('ab', seats), ('ba', seats[::-1])):
            add('versus', 'versus_g_canyon_%d_%s' % (seed, order), 30000,
                ['--map', 'g_canyon.map', '--seed', str(seed)] + sum((['--seat', x] for x in ss), []))
        seats = ['%s:hard:steamroller:new' % a, '%s:hard:steamroller:classic' % b, '%s:hard:turtle:new' % b, '%s:hard:turtle:classic' % a]
        for order, ss in (('ab', seats), ('ba', seats[::-1])):
            add('versus', 'versus_forestfr_%d_%s' % (seed, order), 30000,
                ['--map', 'forestfr.map', '--seed', str(seed)] + sum((['--seat', x] for x in ss), []))
    # 6. Stage 2: the scripted stand-ins at the default speed and at the fastest, against Hard Steamroller.
    for preset in PLAYERS:
        for speed in ('default', 'fastest'):
            for mode in ('new', 'classic'):
                for seed in MATRIX_SEEDS:
                    add('harass', 'harass_%s_%s_%s_%d' % (preset, speed, mode, seed), 24000,
                        ['--map', 'g_canyon.map', '--seed', str(seed), '--standin', preset, '--speed', speed,
                         '--seat', 'nod:hard:steamroller:%s' % mode])
    # 7. Round 2: matches that start as the owner's do, with ten starting units per house (UnitCount=10), otherwise as
    #    above: finding the base on Grand Canyon at Hard Steamroller, Hard Turtle and Easy Steamroller, and the heavy group
    #    at the fastest speed.
    for level, style in (('hard', 'steamroller'), ('hard', 'turtle'), ('easy', 'steamroller')):
        for mode in ('new', 'classic'):
            for seed in MATRIX_SEEDS:
                add('find10', 'find_g_canyon_%s_%s_%s_%d_u10' % (level, style, mode, seed), 24000,
                    ['--map', 'g_canyon.map', '--seed', str(seed), '--standin', 'sits', '--units', '10',
                     '--seat', 'nod:%s:%s:%s' % (level, style, mode)])
    for mode in ('new', 'classic'):
        for seed in MATRIX_SEEDS:
            add('harass10', 'harass_group_fastest_%s_%d_u10' % (mode, seed), 24000,
                ['--map', 'g_canyon.map', '--seed', str(seed), '--standin', 'group', '--speed', 'fastest', '--units', '10',
                 '--seat', 'nod:hard:steamroller:%s' % mode])
    # 8. Round 2 fix: the stealth base as a player could build it, its generator at frame 8,000 (STEALTH_LATE_FRAME), as
    #    the trick runs against 'stealth' (last, so that the earlier runs and the tenth keep their places).
    for mode in ('new', 'classic'):
        for seed in MATRIX_SEEDS:
            add('trick', 'trick_stealthlate_%s_%d' % (mode, seed), 24000,
                ['--map', 'g_canyon.map', '--seed', str(seed), '--standin', 'stealthlate', '--seat', 'gdi:hard:steamroller:%s' % mode])
    return runs


def matrix_estimate(runs, workers=MATRIX_WORKERS):
    seconds = sum(MATRIX_SEC_START + MATRIX_SEC_PER_KFRAME * f / 1000.0 for _, _, f, _ in runs)
    return seconds / 3600.0 / workers


def cmd_matrix(args):
    p = argparse.ArgumentParser(prog='aimatch.py matrix')
    p.add_argument('--exe', required=True)
    p.add_argument('--out', required=True, help='results folder of the runs')
    p.add_argument('--data', default=DEFAULT_DATA)
    p.add_argument('--file', required=True, help='the queue file to write')
    p.add_argument('--tenth', action='store_true', help='every tenth run only (the dry run)')
    a = p.parse_args(args)
    runs = matrix_runs()
    if a.tenth:
        # Every tenth run, plus the partner of one swapped "versus" pair, so the dry run also exercises the pairing.
        picked = runs[::10]
        versus = [r for r in picked if r[0] == 'versus'] or [r for r in runs if r[0] == 'versus'][:1]
        if versus:
            pair = (versus[0][1][:-3], )
            names = {r[1] for r in picked}
            picked += [r for r in runs if r[1][:-3] == pair[0] and r[1] not in names]
        runs = picked
    groups = {}
    for g, _, f, _ in runs:
        n, fr = groups.get(g, (0, 0))
        groups[g] = (n + 1, fr + f)
    head = ['# slice-1 matrix (round 2): %d runs%s, written by aimatch.py matrix' % (len(runs), ' (every tenth: the dry run)' if a.tenth else ''),
            '# estimate: %.2f hours with %d workers (%.0f s per run + %.1f s per 1,000 frames)' % (
                matrix_estimate(runs), MATRIX_WORKERS, MATRIX_SEC_START, MATRIX_SEC_PER_KFRAME)]
    for g, (n, fr) in groups.items():
        head.append('#   %-7s %3d runs, %8d frames' % (g, n, fr))
    head += ['# Cut to fit about three hours with four workers (README "The slice matrix"): the eight-start map plays',
             '# Hard only; the stand-ins with a trick play Hard Steamroller only; one two-start map; two Tread Lightly runs.',
             '# Round 2 adds 40 runs with ten starting units (find10, harass10) and, last, 10 trick runs against the',
             '# stealth base whose generator comes at frame 8,000 (stealthlate). Every run writes the measurement lines',
             '# ([Benchmark] AIWatch=yes) that the stage-1 and stage-2 tables of "aimatch.py sum" read (README).']
    lines = []
    for _, _, _, argv in runs:
        full = argv + ['--exe', a.exe, '--out', a.out, '--data', a.data]
        lines.append(' '.join(shlex.quote(x) for x in full))
    os.makedirs(os.path.dirname(os.path.abspath(a.file)), exist_ok=True)
    with open(a.file, 'w') as f:
        f.write('\n'.join(head + lines) + '\n')
    print('\n'.join(head))
    print('wrote %s' % a.file)
    return 0


# ---------------------------------------------------------------------------------------------------------------------
PROF_WINDOWS = [('early', 300, 6000), ('middle', 6000, 18000), ('late', 18000, 36000)]
PROF_STAGES = ['sim_total', 'sim_ai', 'ai_houses', 'ai_teams', 'body']


def cmd_prof(args):
    p = argparse.ArgumentParser(prog='aimatch.py prof')
    p.add_argument('--exe', required=True)
    p.add_argument('--out', required=True)
    p.add_argument('--label', required=True)
    p.add_argument('--data', default=DEFAULT_DATA)
    p.add_argument('--runs', type=int, default=3)
    p.add_argument('--frames', type=int, default=36000)
    p.add_argument('--bench', action='append', default=[])
    a = p.parse_args(args)
    files = []
    for k in range(a.runs):
        label = '%s_%d' % (a.label, k + 1)
        argv = ['--label', label, '--exe', a.exe, '--out', a.out, '--data', a.data, '--map', 'sup_bh_r.map', '--seed', '12345',
                '--frames', str(a.frames), '--no-checksum', '--no-watch', '--starts', '0,1,2,3,4,5,6', '--slot', 'prof', '--setting', 'ShortGame=no']
        for b in a.bench:
            argv += ['--bench', b]
        for s in range(7):
            argv += ['--seat', '%s:medium:-' % ('nod' if s % 2 == 0 else 'gdi')]
        if not finished(argv):
            code = run_match(argv)
            if code in (97, 98):
                print('STOP: %s ended %d' % (label, code))
                return code
        files.append(os.path.join(a.out, 'results', label + '_frameprof.txt'))
    return cmd_profsum(files)


def read_prof(path):
    lines = open(path).read().splitlines()
    at = lines.index('csv')
    head = lines[at + 1].split(',')
    rows = []
    for l in lines[at + 2:]:
        parts = l.split(',')
        if len(parts) == len(head):
            rows.append(dict(zip(head, parts)))
    return rows


def cmd_profsum(files):
    per_run = []
    for path in files:
        if not os.path.exists(path):
            print('missing %s' % path)
            continue
        rows = read_prof(path)
        run = {}
        for name, lo, hi in PROF_WINDOWS:
            w = [r for r in rows if lo <= int(r['frame']) < hi]
            for st in PROF_STAGES:
                if not w or st not in w[0]:
                    continue
                v = [float(r[st]) for r in w]
                run[(name, st)] = (statistics.mean(v), sorted(v)[int(len(v) * 0.99) - 1] if len(v) > 1 else v[0], max(v), len(v))
        per_run.append((path, run))
    print('| window | stage | mean ms per frame (median of %d runs) | runs | p99 ms (median) | max ms (largest) | frames |' % len(per_run))
    print('|---|---|---|---|---|---|---|')
    for name, lo, hi in PROF_WINDOWS:
        for st in PROF_STAGES:
            vals = [run[(name, st)] for _, run in per_run if (name, st) in run]
            if not vals:
                continue
            print('| %s %d-%d | %s | %.3f | %s | %.3f | %.3f | %d |' % (name, lo, hi, st, statistics.median(v[0] for v in vals),
                  ' '.join('%.3f' % v[0] for v in vals), statistics.median(v[1] for v in vals), max(v[2] for v in vals), vals[0][3]))
    return 0


def main():
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'):
        print(__doc__)
        return 0
    cmd, rest = sys.argv[1], sys.argv[2:]
    if cmd == 'match':
        return run_match(rest)
    if cmd == 'queue':
        return cmd_queue(rest)
    if cmd == 'sum':
        return cmd_sum(rest)
    if cmd == 'saveload':
        return cmd_saveload(rest)
    if cmd == 'cmp':
        return cmd_cmp(rest)
    if cmd == 'maps':
        return cmd_maps(rest)
    if cmd == 'prof':
        return cmd_prof(rest)
    if cmd == 'profsum':
        return cmd_profsum(rest)
    if cmd == 'phase2':
        return cmd_phase2(rest)
    if cmd == 'matrix':
        return cmd_matrix(rest)
    print('unknown command %s' % cmd)
    return 2


if __name__ == '__main__':
    sys.exit(main())
