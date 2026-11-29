"""Builds modernization/assets/abandoned/_index (mix_index.json, candidates.json, names.json,
type_reachability.json, stats.json). Read only on every game file.

Usage:  py -I build_abandoned_index.py [--no-brute]

Steps
 1. Walk every MIX in C:/Westwood/SUN (nested archives included), with absolute offsets.
 2. Sniff each entry's type from its content.
 3. Resolve names: INI/map tokens, engine literals and sprintf patterns (original source at
    OpenTS-src commit dbfbfbfa), tileset expansion, speech/cameo brute force, Tiberian Dawn /
    Red Alert type names, name lists on disk (ts-client INIs, FinalSun INIs, XCC local mix
    databases), names quoted in cut_features.md. Every name keeps the methods that found it.
 4. Mount order (engine init.cpp) -> which copy the game reads; whole shadowed archives.
 5. Usage: final rules/art/sound/theme/AI, every shipped map, engine literals; technotype
    reachability (build, place, spawn); closure over the INI graph; tile sets; speech, movie,
    music and sound trigger actions.
 6. Candidates and coverage by cut_features.md / changes_from_opents.md.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import MEDIA as _SUN_MEDIA
except ImportError:
    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")
import base64, collections, glob, io, itertools, json, os, re, struct, subprocess, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import abandoned_lib as L

ROOT = r'C:\Westwood\SUN'
OUT = os.path.join(ROOT, r'modernization\assets\abandoned\_index')
DOCS = os.path.join(ROOT, r'modernization\docs')
ORIG_COMMIT = 'dbfbfbfa'
SCRATCH = os.environ.get('ABANDONED_SCRATCH') or os.path.join(os.environ.get('TEMP', '.'), 'abandoned_scan')

TOPS = ['TIBSUN.MIX', 'patch.mix', 'expand01.mix', 'sidecd01.mix', 'sidecd02.mix', 'e01scd01.mix',
        'e01scd02.mix', 'MAPS01.MIX', 'MAPS02.MIX', 'maps03.mix', 'multi.mix', 'scores.mix',
        'gmenu.mix', 'WDT.MIX', 'WDTVOX.MIX', 'MOVIES01.MIX', 'MOVIES02.MIX', 'MOVIES03.MIX']

MIXNAMES = ('LOCAL CACHE CONQUER ISOSNOW ISOTEMP SNOW TEMPERAT SNO TEM SOUNDS SOUNDS01 SPEECH01 SPEECH02 '
            'SIDEC01 SIDEC02 SIDENC01 SIDENC02 ECACHE01 ELOCAL01 E01VOX01 E01VOX02 E01SC01 E01SC02 '
            'E01SNC01 E01SNC02 GMENU SCORES01 PCACHE SIDECD01 SIDECD02 E01SCD01 E01SCD02 MAPS01 MAPS02 '
            'MAPS03 MULTI SCORES MOVIES01 MOVIES02 MOVIES03 EXPAND01 TIBSUN PATCH WDT WDTVOX').split()

EXT_TYPES = {  # extension -> content types it may carry
    'SHP': {'SHP'}, 'VXL': {'VXL'}, 'HVA': {'HVA'}, 'AUD': {'AUD'}, 'WAV': {'WAV'}, 'PAL': {'PAL'},
    'TEM': {'TMP', 'SHP'}, 'SNO': {'SHP', 'TMP'}, 'MMT': {'TMP'}, 'MMS': {'TMP'}, 'URB': {'TMP', 'SHP'},
    'INI': {'INI', 'TEXT', 'MAP'}, 'MAP': {'MAP', 'INI'}, 'MPR': {'MAP', 'INI'}, 'TXT': {'TEXT', 'INI'},
    'VQA': {'VQA'}, 'VQP': {'other'}, 'PCX': {'PCX'}, 'FNT': {'FNT'}, 'MIX': {'MIX'}, 'CSF': {'other'},
    'BIN': {'other', 'TEXT'}, 'DAT': {'other', 'TEXT', 'LMD'}, 'VPL': {'other'}, 'CPS': {'other'},
    'PKT': {'INI', 'TEXT'}, 'ENG': {'TEXT', 'other'}, 'SHA': {'other'}, 'TGA': {'other'},
}
ALL_EXTS = list(EXT_TYPES)

t0 = time.time()
def log(*a):
    print('[%6.1fs]' % (time.time() - t0), *a, flush=True)

# ============================================================================ 1. walk archives
known_mix = {L.tsid(n + '.MIX'): n + '.MIX' for n in MIXNAMES}
containers, srcs = L.walk_archives(ROOT, TOPS, known_mix)
cont_by_path = {c[0]: c for c in containers}
nested_paths = {c[0] for c in containers}
log('containers', len(containers))

# ============================================================================ 2. records + sniff
records = []          # list of dicts
by_id = collections.defaultdict(list)
texts = {}            # (container, id) -> bytes for INI/MAP/TEXT records
for cpath, top, ents, kind in containers:
    src = L.Src(top)
    for fid, (off, size) in ents.items():
        sub = cpath + '/' + known_mix.get(fid, '%08X' % fid)
        if sub in nested_paths:
            typ = {'type': 'MIX'}
            digest = None
        else:
            head = src.read(off, min(size, 65536))
            full = None
            def ra(_off=off, _size=size):
                return src.read(_off, _size)
            typ = L.sniff(head, size, ra)
            if size <= 8 * 1024 * 1024:
                full = head if size <= 65536 else src.read(off, size)
                digest = L.sha1(full)
            else:
                digest = 'head:' + L.sha1(head) + ':%d' % size
            if typ['type'] in ('INI', 'MAP', 'TEXT', 'LMD'):
                texts[(cpath, fid)] = full if full is not None else src.read(off, size)
        r = {'container': cpath, 'top_file': os.path.basename(top), 'offset': off, 'id': '%08X' % fid,
             'name': None, 'size': size, 'type': typ.pop('type'), 'info': typ, 'sha1': digest}
        records.append(r)
        by_id[fid].append(r)
log('records', len(records), 'unique ids', len(by_id))

# ============================================================================ helpers: INI
def parse_ini(data, d=None):
    d = d if d is not None else collections.OrderedDict()
    sec = None
    for line in data.decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('['):
            e = line.find(']')
            if e < 0:
                continue
            sec = line[1:e].strip().upper()
            d.setdefault(sec, collections.OrderedDict())
        elif sec is not None and '=' in line:
            k, v = line.split('=', 1)
            d[sec][k.strip()] = v.strip()
    return d

def ini_list(ini, sec):
    return [v.split(',')[0].strip().upper() for v in ini.get(sec, {}).values() if v.strip()]

TOKEN_SPLIT = re.compile(r'[,\s]+')
def vtokens(v):
    return [t.strip('$~').upper() for t in TOKEN_SPLIT.split(v) if t.strip('$~')]

# ============================================================================ 3. names
names = {}        # id -> {name: set(methods)}
idset = set(by_id)
type_of_id = {fid: {r['type'] for r in rs} for fid, rs in by_id.items()}

def ext_ok(name, fid):
    ext = name.rsplit('.', 1)[-1].upper() if '.' in name else ''
    allowed = EXT_TYPES.get(ext)
    if allowed is None:
        return True
    ts = type_of_id[fid]
    if 'MIX' in ts:
        return ext == 'MIX'
    return bool(ts & allowed) or (ts <= {'other', 'empty'} and ext not in ('SHP', 'VXL', 'HVA', 'AUD', 'PAL', 'VQA', 'WAV', 'PCX'))

def add_name(name, method):
    name = name.upper()
    fid = L.tsid(name)
    if fid in idset and ext_ok(name, fid):
        names.setdefault(fid, {}).setdefault(name, set()).add(method)
        return True
    return False

for fid, n in known_mix.items():
    add_name(n, 'mix_container_name')

SUFFIXES = ['', 'TUR', 'BARL', 'ICON', 'UICO', 'MK', 'MAKE', 'W', 'DM', 'BIB', 'UP', 'WAKE', 'TURRET', '2',
            '_A', '_B', '_C', '_D', '_E', '_F', '_G', 'A', 'B', 'C', 'D', 'E', 'F', '1', '3', '4', '5']
VAR_EXTS = ['SHP', 'VXL', 'HVA', 'AUD', 'TEM', 'SNO']

def add_token(tok, method, exts=None):
    tok = tok.upper()
    if not re.fullmatch(r'[A-Z0-9_\-~$&!#@%]{1,24}', tok):
        return
    for e in (exts or ALL_EXTS):
        add_name(tok + '.' + e, method)
    for s in SUFFIXES[1:]:
        for e in VAR_EXTS:
            add_name(tok + s + '.' + e, method + '+suffix')
    if len(tok) >= 3:
        for letter in 'GTANUD':
            v = tok[0] + letter + tok[2:]
            if v != tok:
                for e in ('SHP', 'TEM', 'SNO'):
                    add_name(v + '.' + e, method + '+theater_letter')
                    add_name(v + 'MK.SHP', method + '+theater_letter')

TOKRE = re.compile(r'[A-Za-z0-9_\-~$&!#@%]{1,24}(?:\.[A-Za-z0-9]{3})?')
SKIP_PACK = re.compile(r'^\[(ISOMAPPACK5|OVERLAYPACK|OVERLAYDATAPACK|PREVIEWPACK|DIGEST)\]', re.I)

def text_tokens(data):
    out = set()
    skip = False
    for line in data.decode('latin-1').splitlines():
        s = line.strip()
        if s.startswith('['):
            skip = bool(SKIP_PACK.match(s))
        if skip:
            continue
        for m in TOKRE.finditer(line):
            out.add(m.group(0).upper())
    return out

# 3a. tokens of every text entry in the archives
arch_tokens = set()
for data in texts.values():
    arch_tokens |= text_tokens(data)
log('archive text tokens', len(arch_tokens))
for t in arch_tokens:
    if '.' in t:
        add_name(t, 'ini_token')
        t = t.split('.')[0]
    add_token(t, 'ini_token')

# 3b. engine literals (original reconstructed source) and sprintf patterns
def export_source(commit, dest):
    if os.path.isdir(os.path.join(dest, 'code')):
        return
    os.makedirs(dest, exist_ok=True)
    tar = subprocess.run(['git', '-C', os.path.join(ROOT, 'OpenTS-src'), 'archive', commit, 'code'],
                         capture_output=True, check=True).stdout
    import tarfile
    with tarfile.open(fileobj=io.BytesIO(tar)) as tf:
        tf.extractall(dest, filter='data')

orig_dir = os.path.join(SCRATCH, 'openTS_' + ORIG_COMMIT)
export_source(ORIG_COMMIT, orig_dir)
STRLIT = re.compile(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/', re.S)

def source_literals(codedir):
    """-> list of (literal, file, line, dead) with dead=True inside #if 0."""
    out = []
    for path in glob.glob(os.path.join(codedir, '**', '*.*'), recursive=True):
        if not path.lower().endswith(('.cpp', '.h', '.hh', '.c', '.hpp', '.inl')):
            continue
        txt = open(path, 'rb').read().decode('latin-1')
        # dead ranges from #if 0
        dead = []
        stack = []
        pos = 0
        for m in re.finditer(r'^[ \t]*#[ \t]*(if|ifdef|ifndef|else|elif|endif)\b([^\n]*)', txt, re.M):
            d, arg = m.group(1), m.group(2).strip()
            if d in ('if', 'ifdef', 'ifndef'):
                stack.append([d == 'if' and arg.startswith('0'), m.start()])
            elif d in ('else', 'elif') and stack:
                if stack[-1][0]:
                    dead.append((stack[-1][1], m.start()))
                    stack[-1] = [False, m.start()]
            elif d == 'endif' and stack:
                top = stack.pop()
                if top[0]:
                    dead.append((top[1], m.start()))
        for m in STRLIT.finditer(txt):
            s = m.group(0)
            if not s.startswith('"'):
                continue
            lit = s[1:-1]
            isdead = any(a <= m.start() < b for a, b in dead)
            line = txt.count('\n', 0, m.start()) + 1
            out.append((lit, os.path.relpath(path, codedir).replace('\\', '/'), line, isdead))
    return out

orig_lits = source_literals(os.path.join(orig_dir, 'code'))
modern_lits = source_literals(os.path.join(ROOT, 'OpenTS-src', 'code'))
log('engine literals orig', len(orig_lits), 'modern', len(modern_lits))

FMT = re.compile(r'%(?:0?(\d+))?([sdcixX])', re.I)
def fmt_regex(lit):
    """sprintf format with an extension -> regex over upper-case names, or None if too loose."""
    if '%' not in lit:
        return None
    up = lit.upper()
    if not re.search(r'\.[A-Z%]{1,3}$', up) and '.%S' not in up:
        return None
    literal_chars = len(FMT.sub('', up))
    rx = ''
    last = 0
    for m in FMT.finditer(up):
        rx += re.escape(up[last:m.start()])
        w, c = m.group(1), m.group(2).lower()
        if c == 's':
            rx += r'[A-Z0-9_\-~]{0,16}'
        elif c in 'dix':
            rx += r'\d{%s}' % w if w else r'\d{1,4}'
        elif c == 'c':
            rx += r'[A-Z0-9]'
        last = m.end()
    rx += re.escape(up[last:])
    if literal_chars - 1 < 3:      # needs at least three fixed characters besides the dot
        return None
    return re.compile(rx + r'$')

engine_names = collections.defaultdict(list)   # NAME -> [(file, line, dead)]
engine_bare = collections.defaultdict(list)
engine_patterns = []
for lit, f, line, dead in orig_lits:
    u = lit.upper()
    if re.fullmatch(r'[A-Z0-9_\-~]{1,16}\.[A-Z0-9]{3}', u):
        engine_names[u].append((f, line, dead))
        add_name(u, 'engine_literal')
        add_token(u.split('.')[0], 'engine_literal')
    elif re.fullmatch(r'[A-Z0-9_\-]{2,16}', u):
        engine_bare[u].append((f, line, dead))
        add_token(u, 'engine_literal')
    else:
        rx = fmt_regex(lit)
        if rx:
            engine_patterns.append((lit, rx, f, line, dead))
# expand engine sprintf patterns into names: %s from literals of the same file, numbers 0-99, %c A-Z
lits_by_file = collections.defaultdict(set)
for lit, f, line, dead in orig_lits:
    if re.fullmatch(r'[A-Za-z0-9_\-]{1,10}', lit):
        lits_by_file[f].add(lit.upper())
for lit, rx, f, line, dead in engine_patterns:
    parts = re.split(r'(%0?\d*[sdcixX])', lit.upper().replace('%S', '%s').replace('%D', '%d').replace('%C', '%c'))
    choices = []
    for ptn in parts:
        if re.fullmatch(r'%0?\d*[sdcixX]', ptn):
            c = ptn[-1].lower()
            if c == 's':
                choices.append(sorted(lits_by_file[f]) + [''])
            elif c in 'dix':
                w = re.match(r'%0?(\d*)', ptn).group(1)
                choices.append([('%0' + w + 'd') % k if w else str(k) for k in range(100)])
            else:
                choices.append(list('ABCDEFGHIJKLMNOPQRSTUVWXYZ'))
        else:
            choices.append([ptn])
    total = 1
    for c in choices:
        total *= len(c)
    if total > 300000:
        continue
    for combo in itertools.product(*choices):
        add_name(''.join(combo), 'engine_pattern')
modern_names = set()
for lit, f, line, dead in modern_lits:
    u = lit.upper()
    if re.fullmatch(r'[A-Z0-9_\-~]{1,16}(\.[A-Z0-9]{3})?', u):
        modern_names.add(u)
        if '.' in u:
            add_name(u, 'engine_modern_literal')
        else:
            add_token(u, 'engine_modern_literal')
log('engine file literals', len(engine_names), 'patterns', len(engine_patterns))

# 3c. name lists on disk
disk_lists = []
for pat in [r'C:\Westwood\ts-client\INI\*.ini', r'C:\Westwood\ts-client\INI\**\*.ini',
            (_SUN_MEDIA.replace('/', '\\') + r'\source\Extras\FinalSun\*.ini'), r'C:\Westwood\ts-client\Map Editor\**\*.ini',
            r'C:\Westwood\ts-client\Resources\**\*.ini']:
    disk_lists += glob.glob(pat, recursive=True)
disk_lists = sorted(set(disk_lists))
for p in disk_lists:
    try:
        for t in text_tokens(open(p, 'rb').read()):
            if '.' in t:
                add_name(t, 'disk_namelist')
                t = t.split('.')[0]
            add_token(t, 'disk_namelist')
    except OSError:
        pass

# XCC local mix database inside any MIX on disk (ts-client mixes, FinalSun marble.mix, the game's own)
LMD_ID = L.tsid('local mix database.dat')
lmd_names = set()
def scan_lmd(path):
    try:
        cs, _ = L.walk_archives(os.path.dirname(path), [os.path.basename(path)], known_mix)
    except Exception:
        return
    for cpath, top, ents, kind in cs:
        if LMD_ID in ents:
            off, size = ents[LMD_ID]
            d = L.Src(top).read(off, size)
            for n in d[52:].split(b'\0'):
                n = n.decode('latin-1', 'ignore').strip()
                if n:
                    lmd_names.add(n.upper())
lmd_sources = glob.glob(r'C:\Westwood\ts-client\MIX\*.mix') + glob.glob((_SUN_MEDIA.replace('/', '\\') + r'\source\Extras\FinalSun\*.mix')) + \
              [os.path.join(ROOT, t) for t in TOPS if not t.upper().startswith('MOVIES')]
for p in lmd_sources:
    scan_lmd(p)
for n in lmd_names:
    add_name(n, 'xcc_local_mix_database')
log('LMD names', len(lmd_names), 'disk ini lists', len(disk_lists))

# 3d. Tiberian Dawn / Red Alert type names (leftover files use them)
TD_RA = '''HTNK MTNK LTNK STNK FTNK BGGY BIKE JEEP APC ARTY MSAM MLRS HARV MCV MHQ LST BOAT TRAN HELI ORCA C17 A10 HIND
E1 E2 E3 E4 E5 E6 E7 RMBO C1 C2 C3 C4 C5 C6 C7 C8 C9 C10 DELPHI MOEBIUS CHAN EINSTEIN SPY THF MEDI GNRL DOG SHOK MECH
FACT NUKE NUK2 PROC SILO HAND PYLE WEAP AFLD HPAD HQ FIX EYE TMPL GUN SAM OBLI GTWR ATWR BRIK SBAG CYCL BARB WOOD FENC
ARCO MISS BIO HOSP V01 V02 V03 V04 V05 V06 V07 V08 V09 V10 V11 V12 V13 V14 V15 V16 V17 V18 V19 V20 V21 V22 V23 V24 V25
V26 V27 V28 V29 V30 V31 V32 V33 V34 V35 V36 V37 1TNK 2TNK 3TNK 4TNK V2RL MRJ MGG MNLY TRUK QTNK CTNK DTRK YAK MIG BADR U2 SS
DD CA PT MSUB BARR TENT POWR APWR DOME SPEN SYRD IRON PDOX ATEK STEK GAP AGUN TSLA FTUR PBOX HBOX KENN MSLO FCOM LONGBOW
CHINOOK CH47 APCH APACHE M113 PROBE UTNK ORCA ORCB RAPC TRUCK BUS PICK CAR WINI LOCO TRAINCAR CABOOSE BOXCAR FLATCAR
FIRE1 FIRE2 FIRE3 FIRE4 FBALL1 VEH-HIT1 VEH-HIT2 VEH-HIT3 PIFF PIFFPIFF NAPALM1 NAPALM2 NAPALM3 SMOKEY ART-EXP1 FRAG1 FRAG3
ATOMSFX ATOMICUP ATOMICDN IONSFX IONBEAM CHEM-N CHEM-E CHEM-S CHEM-W FLAME-N FLAME-E FLAME-S FLAME-W SMOKEY SMOKE_M BURN-S
BURN-M BURN-L ONFIRE-S ONFIRE-M ONFIRE-L TWINKLE1 TWINKLE2 TWINKLE3 MINE CRATE WCRATE SCRATE MOUSE SELECT POWER REPAIR
SELL STRIP PIPS HPIPS PIPS2 CLOCK RADAR SIDEBAR SIDE1 SIDE2 SIDE3 TABS BTN-UP BTN-DN BTN-ST WAYPOINT LIGHTNING ION
TIBTRE01 TIBTRE02 TIBTRE03 SPLIT2 SPLIT3 TI1 TI2 TI3 TI4 TI5 TI6 TI7 TI8 TI9 TI10 TI11 TI12 GOLD01 GEM01 SC1 SC2 SC3
CR1 CR2 CR3 CR4 CR5 CR6 BIB1 BIB2 BIB3 T01 T02 T03 T04 T05 T06 T07 T08 T09 T10 T11 T12 T13 T14 T15 T16 T17 T18 TC01 TC02
TC03 TC04 TC05 SPLIT ROCK1 ROCK2 ROCK3 ROCK4 ROCK5 ROCK6 ROCK7 SKULL SCRATE'''.split()
for t in TD_RA:
    add_token(t, 'td_ra_typename')
    for pre in ('G', 'N', 'C'):
        for th in ('A', 'T'):
            add_token(pre + th + t, 'td_ra_typename+prefix')

# 3e. names quoted in cut_features.md and changes_from_opents.md (they cite TCRF, PPM, CNCNZ)
doc_tokens = set()
for doc in ('cut_features.md', 'changes_from_opents.md'):
    p = os.path.join(DOCS, doc)
    if os.path.exists(p):
        for m in re.finditer(r'`([^`]+)`', open(p, encoding='utf-8').read()):
            for t in re.split(r'[\s/,+()]+', m.group(1)):
                t = t.strip('.:;').upper()
                if re.fullmatch(r'[A-Z0-9_\-]{2,16}(\.[A-Z0-9]{3})?', t):
                    doc_tokens.add(t)
for t in doc_tokens:
    if '.' in t:
        add_name(t, 'quoted_in_docs(web_sources)')
        t = t.split('.')[0]
    add_token(t, 'quoted_in_docs(web_sources)')

# 3f. theater tile sets (engine isotype.cpp naming: FileName + %02d + optional letter + .TEM/.SNO, MMT/MMS)
def effective_text(name):
    """The copy the game reads by mount priority (computed below; first use returns any)."""
    fid = L.tsid(name)
    rs = by_id.get(fid, [])
    rs = sorted(rs, key=lambda r: rank_of(r['container'])) if 'rank_of' in globals() else rs
    for r in rs:
        d = texts.get((r['container'], fid))
        if d is not None:
            return d, r
    return None, None

# ============================================================================ 4. mount order
# Engine init.cpp: PATCH, EXPAND99..00, ECACHE99..00, TIBSUN, CACHE, LOCAL (bootstrap); CONQUER,
# MAPSnn, MULTI, SOUNDS01, SOUNDS, SCORES, MOVIES (secondary); then per scenario: E01SCnn, SIDECnn,
# SIDENCnn, E01SCDnn/SIDECDnn, E01VOXnn, SPEECHnn and the theater archives. Lookup walks the list
# from the head (mixfile.cpp Offset), so the first registered archive wins. A nested archive is
# opened by name through the same lookup (a loose file on disk first), so an archive of the same
# name in an earlier-registered parent shadows it whole.
GLOBAL_ORDER = ['PATCH.MIX', 'EXPAND01.MIX', 'EXPAND01.MIX/ECACHE01.MIX', 'TIBSUN.MIX', 'TIBSUN.MIX/CACHE.MIX',
                'TIBSUN.MIX/LOCAL.MIX', 'TIBSUN.MIX/CONQUER.MIX', 'MAPS01.MIX', 'MAPS02.MIX', 'MAPS03.MIX',
                'MULTI.MIX', 'EXPAND01.MIX/SOUNDS01.MIX', 'TIBSUN.MIX/SOUNDS.MIX', 'SCORES.MIX',
                'MOVIES01.MIX', 'MOVIES02.MIX', 'MOVIES03.MIX']
CONTEXT = {
    'side1': ['EXPAND01.MIX/E01SC01.MIX', 'TIBSUN.MIX/SIDEC01.MIX', 'TIBSUN.MIX/SIDENC01.MIX', 'E01SCD01.MIX', 'SIDECD01.MIX',
              'EXPAND01.MIX/E01VOX01.MIX', 'TIBSUN.MIX/SPEECH01.MIX'],
    'side2': ['EXPAND01.MIX/E01SC02.MIX', 'TIBSUN.MIX/SIDEC02.MIX', 'TIBSUN.MIX/SIDENC02.MIX', 'E01SCD02.MIX', 'SIDECD02.MIX',
              'EXPAND01.MIX/E01VOX02.MIX', 'TIBSUN.MIX/SPEECH02.MIX'],
    'temperate': ['EXPAND01.MIX/TEMPERAT.MIX', 'TIBSUN.MIX/TEM.MIX', 'EXPAND01.MIX/ISOTEMP.MIX'],
    'snow': ['EXPAND01.MIX/SNOW.MIX', 'TIBSUN.MIX/SNO.MIX', 'TIBSUN.MIX/ISOSNOW.MIX'],
    'menu': ['GMENU.MIX'],
    'wdt': ['WDT.MIX', 'WDTVOX.MIX'],
}
SHADOWED = {}   # container -> (winner, why)
for cpath, top, ents, kind in containers:
    if '/' not in cpath:
        continue
    nm = cpath.split('/')[-1]
    loose = os.path.join(ROOT, nm)
    if os.path.exists(loose):
        SHADOWED[cpath] = (nm.upper(), 'a loose %s in the install root is opened first (ccfile.cpp Open)' % nm)
        continue
    parents = [c for c in GLOBAL_ORDER if '/' not in c]
    owner = cpath.rsplit('/', 1)[0]
    for p in parents:
        if p == owner:
            break
        cand = p + '/' + nm
        if cand in cont_by_path:
            SHADOWED[cpath] = (cand, '%s is registered before %s, so the lookup for %s finds its copy' % (p, owner, nm))
            break
# WDT.MIX opens "Local.MIX" (worlddom.cpp) after TIBSUN.MIX is registered: TIBSUN's LOCAL.MIX answers.
for c in cont_by_path:
    if c.startswith('WDT.MIX/') and c.endswith('LOCAL.MIX'):
        SHADOWED[c] = ('TIBSUN.MIX/LOCAL.MIX', 'worlddom.cpp opens Local.MIX by name; TIBSUN.MIX is registered first')

def context_of(c):
    for k, lst in CONTEXT.items():
        if c in lst:
            return k
    return None

def rank_of(c):
    if c in SHADOWED:
        return 900
    if c in GLOBAL_ORDER:
        return GLOBAL_ORDER.index(c)
    ctx = context_of(c)
    if ctx:
        return 100 + CONTEXT[ctx].index(c)
    return 500

def winner_for(fid, c):
    """The container whose copy the game reads when it asks for this id in c's context."""
    ctx = context_of(c)
    order = list(GLOBAL_ORDER) + (CONTEXT[ctx] if ctx else [c])
    if c not in order:
        order.append(c)
    holders = {r['container'] for r in by_id[fid]}
    for o in order:
        if o in holders and o not in SHADOWED:
            return o
    return None

for r in records:
    fid = int(r['id'], 16)
    if r['container'] in SHADOWED:
        w, why = SHADOWED[r['container']]
        r['overridden_by'] = w
        r['override_reason'] = 'whole archive shadowed: ' + why
        alt = winner_for(fid, w if w in cont_by_path else r['container'])
        r['readable_copy'] = alt
    else:
        w = winner_for(fid, r['container'])
        if w and w != r['container']:
            r['overridden_by'] = w
            r['override_reason'] = 'same id in an archive registered earlier'
        else:
            r['overridden_by'] = None
    if r.get('overridden_by'):
        other = [x for x in by_id[fid] if x['container'] == (r.get('readable_copy') or r['overridden_by'])]
        r['override_identical'] = bool(other) and other[0]['sha1'] == r['sha1']
        if not other:
            r['override_identical'] = None

# ============================================================================ key INI files
def eff(name):
    d, r = effective_text(name)
    return d, (r['container'] if r else None)

ini_src = {}
def load(name, base=None):
    d, c = eff(name)
    ini_src[name] = c
    if d is None:
        return base if base is not None else collections.OrderedDict()
    return parse_ini(d, base)

# Engine (OpenTS dbfbfbfa): rules.cpp processes RULES.INI then FIRESTRM.INI as a second Addition, so
# type lists are a union (Find_Or_Make) and a FIRESTRM section's keys override the RULES ones.
# ARTFS.INI and THEME01.INI are loaded into the same INI object as ART.INI / THEME.INI (key override).
# init.cpp reads SOUND01.INI *instead of* SOUND.INI when Firestorm is installed.
# AI.INI and AIFS.INI are separate INI objects (lists are a union).
RULES_TS = load('RULES.INI')
FSR = load('FIRESTRM.INI')
RULES = load('RULES.INI'); RULES = load('FIRESTRM.INI', RULES)
ART = load('ART.INI'); ART = load('ARTFS.INI', ART)
SOUND_TS = load('SOUND.INI')
SOUND = load('SOUND01.INI')
THEME = load('THEME.INI'); THEME = load('THEME01.INI', THEME)
AI_TS = load('AI.INI'); AI_FS = load('AIFS.INI')
AI = load('AI.INI'); AI = load('AIFS.INI', AI)
log('INI sources', ini_src)

def ulist(a, b, sec):
    out = []
    for x in ini_list(a, sec) + ini_list(b, sec):
        if x not in out:
            out.append(x)
    return out

# tile sets
tileset_files = {}   # NAME -> reason
for th, suf, mm in (('TEMPERAT.INI', 'TEM', 'MMT'), ('SNOW.INI', 'SNO', 'MMS')):
    d, c = eff(th)
    if d is None:
        continue
    ti = parse_ini(d)
    for sec, kv in ti.items():
        m = re.fullmatch(r'TILESET(\d{4})', sec)
        if not m:
            continue
        fn = kv.get('FileName', 'TILE').upper()
        n = int(kv.get('TilesInSet', '0') or 0)
        for i in range(1, n + 1):
            for letter in [''] + list('abcdefghijklmnopqrstuvwxyz'.upper()):
                for e in (suf, mm):
                    nm = '%s%02d%s.%s' % (fn, i, letter, e)
                    if add_name(nm, 'tileset'):
                        tileset_files[nm] = '%s [%s] FileName=%s TilesInSet=%d (isotype.cpp loads every tile of every set at theater init)' % (th, sec, fn, n)
    for e in (suf,):
        # isotype.cpp:744 opens "SLOP01Z.%s" and then patches the digit to 2, 3 and 4 (slopzname[5])
        for k in '1234':
            nm = 'SLOP0%sZ.%s' % (k, e)
            if add_name(nm, 'engine_literal'):
                tileset_files[nm] = 'isotype.cpp:744-760 SLOP01Z.%s with the digit patched to %s (ramp z-shapes, every theater load)' % (e, k)
log('tileset files', len(tileset_files))

# 3f2. World Domination Tour map art. wdtsel.cpp Init_Regions/Init_Logo and wdtmap.cpp Add_Territory
# build the names from WDTMAP.INI at run time: "%s%s.vqa"/".pal" (GDI|NOD + RegionName, and the
# PCX of the same name that MSVQAnim/MSPCXAnim load beside it, msanim.cpp:624/1532),
# "%sBack.PCX"/"%sBackh.PCX" (RegionPrefix) and "%s%02d.shp" (RegionPrefix + gr|nr, Territory01..).
wdt_files = {}   # NAME -> reason
wdt_voice_names = []
_wd, _wc = eff('WDTMAP.INI')
if _wd is not None:
    _wini = parse_ini(_wd)
    for sec, kv in _wini.items():
        pre, reg = kv.get('RegionPrefix', '').upper(), kv.get('RegionName', '').upper()
        if pre:
            nterr = sum(1 for k in kv if re.fullmatch(r'Territory\d\d', k, re.I)) or 99
            for fp in ('GR', 'NR'):
                for i in range(1, max(nterr, 40) + 1):
                    nm = '%s%s%02d.SHP' % (pre, fp, i)
                    if add_name(nm, 'engine_pattern'):
                        wdt_files[nm] = 'wdtmap.cpp:61 "%%s%%02d.shp" with WDTMAP.INI [%s] RegionPrefix=%s + %s (World Domination Tour territory %d)' % (sec, pre, fp.lower(), i)
            for suf in ('BACK', 'BACKH'):
                if add_name(pre + suf + '.PCX', 'engine_pattern'):
                    wdt_files[pre + suf + '.PCX'] = 'wdtsel.cpp:262 "%%s%s.PCX" with WDTMAP.INI [%s] RegionPrefix=%s' % (suf.title(), sec, pre)
        if reg:
            for fac in ('GDI', 'NOD'):
                for e, where in (('VQA', 'wdtsel.cpp:233'), ('PAL', 'wdtsel.cpp:242'), ('PCX', 'wdtsel.cpp:233 + msanim.cpp:624/1532 (PCX of the region movie name)')):
                    nm = fac + reg + '.' + e
                    if add_name(nm, 'engine_pattern'):
                        wdt_files[nm] = '%s "%%s%%s" with %s + WDTMAP.INI [%s] RegionName=%s' % (where, fac, sec, reg)
    # WDT voice-overs: wdtvoice.cpp:167 "00-W%03d.v00" (GDI) / "01-W%03d.v01" (Nod); the numbers the
    # engine can pick are the comma lists in WDTMAP.INI [VoiceOvers] (wdtvoice.cpp:92/279/283).
    wdt_voice_refs = collections.defaultdict(list)
    for k, v in _wini.get('VOICEOVERS', {}).items():
        sides = ['00'] if k.upper().startswith('GDI') else ['01'] if k.upper().startswith('NOD') else ['00', '01']
        for tok in v.split(','):
            if tok.strip().isdigit():
                for sd in sides:
                    wdt_voice_refs['%s-W%03d.V%s' % (sd, int(tok), sd)].append('[VoiceOvers] %s=%s' % (k, v))
    wdt_voice_names = []
    for sd in ('00', '01'):
        for i in range(1000):
            nm = '%s-W%03d.V%s' % (sd, i, sd)
            if add_name(nm, 'engine_pattern'):
                wdt_voice_names.append(nm)
    for nm in wdt_voice_names:
        if wdt_voice_refs.get(nm):
            wdt_files[nm] = 'wdtvoice.cpp:167 "%s-W%%03d.v%s" with WDTMAP.INI %s' % (nm[:2], nm[:2], wdt_voice_refs[nm][0])
log('WDT names', len(wdt_files))

# 3g. brute force (speech ids, cameos, short SHP names)
def unresolved_ids(types=None):
    return {fid for fid in idset if fid not in names and (types is None or type_of_id[fid] & types)}

BRUTE_STATS = {}   # method -> [guesses, targets]: expected chance matches = guesses * targets / 2**32
def brute():
    letters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'
    targets = unresolved_ids({'AUD'})
    BRUTE_STATS['brute_speech'] = [100 * 26 * 1000, len(targets)]
    for a in range(100):
        for Lt in letters:
            for b in range(1000):
                n = '%02d-%s%03d.AUD' % (a, Lt, b)
                if L.tsid(n) in targets:
                    add_name(n, 'brute_speech')
    al = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
    targets = unresolved_ids({'SHP'})
    BRUTE_STATS['brute_cameo'] = [sum(36 ** k for k in (1, 2, 3, 4)), len(targets)]
    for k in (1, 2, 3, 4):
        for t in itertools.product(al, repeat=k):
            n = ''.join(t) + 'ICON.SHP'
            if L.tsid(n) in targets:
                add_name(n, 'brute_cameo')
    al2 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-'
    for ext, typ, maxlen in (('SHP', 'SHP', 5), ('VXL', 'VXL', 4), ('HVA', 'HVA', 4), ('AUD', 'AUD', 4),
                             ('TEM', 'TMP', 4), ('SNO', 'TMP', 4), ('PAL', 'PAL', 5), ('PCX', 'PCX', 4)):
        targets = unresolved_ids({typ})
        if not targets:
            continue
        bs = BRUTE_STATS.setdefault('brute_short_name', [0, 0])
        bs[0] += sum(len(al2) ** k for k in range(1, maxlen + 1))
        bs[1] = max(bs[1], len(targets))
        for k in range(1, maxlen + 1):
            for t in itertools.product(al2, repeat=k):
                n = ''.join(t) + '.' + ext
                if L.tsid(n) in targets:
                    add_name(n, 'brute_short_name')
        log('brute', ext, 'done')

if '--no-brute' not in sys.argv:
    brute()

# pick a name per id
METHOD_RANK = ['mix_container_name', 'engine_literal', 'engine_pattern', 'tileset', 'ini_token', 'disk_namelist',
               'xcc_local_mix_database', 'quoted_in_docs(web_sources)', 'td_ra_typename', 'engine_modern_literal',
               'brute_speech', 'brute_cameo', 'brute_short_name']
def mrank(ms):
    best = 99
    for m in ms:
        base = m.split('+')[0]
        if base in METHOD_RANK:
            best = min(best, METHOD_RANK.index(base) + (0.5 if '+' in m else 0))
    return best
for fid, rs in by_id.items():
    cand = names.get(fid)
    for r in rs:
        if cand:
            best = sorted(cand.items(), key=lambda kv: (mrank(kv[1]), len(kv[0])))
            r['name'] = best[0][0]
            r['name_methods'] = sorted(best[0][1])
            if len(best) > 1:
                r['name_alternatives'] = [n for n, _ in best[1:]]
        else:
            r['name_methods'] = []
        if r['name']:
            bases_m = {m.split('+')[0] for m in r['name_methods']}
            if bases_m <= set(BRUTE_STATS):
                g, n = max((BRUTE_STATS[m] for m in bases_m), key=lambda x: x[0] * x[1])
                exp = g * n / 2.0 ** 32
                r['name_confidence'] = ('low' if exp >= 0.05 else 'medium') + \
                    ': CRC match from brute force only (%d guesses against %d unresolved ids, %.2f chance matches expected); unconfirmed' % (g, n, exp)
            elif bases_m <= {'td_ra_typename', 'quoted_in_docs(web_sources)', 'engine_modern_literal'} and \
                    all('+' in m for m in r['name_methods']):
                r['name_confidence'] = 'medium: dictionary name with a generated suffix or prefix; plausible, not named by any shipped file'
            else:
                r['name_confidence'] = 'high'
name_of ={fid: rs[0]['name'] for fid, rs in by_id.items() if rs[0]['name']}
present = collections.defaultdict(set)   # BASE -> {EXT}
for n in name_of.values():
    if '.' in n:
        b, e = n.rsplit('.', 1)
        present[b].add(e)
log('resolved ids', len(name_of), 'of', len(by_id))

# ============================================================================ 5. usage
uses = collections.defaultdict(list)          # NAME -> reasons that can occur in play
weak_uses = collections.defaultdict(list)     # NAME -> references that cannot occur (unreachable type, dead code)

def use_file(name, why, weak=False):
    (weak_uses if weak else uses)[name.upper()].append(why)

PREFIXES = ('GA', 'NA', 'GT', 'NT', 'CA', 'CT')
def files_for_base(b):
    """Existing files the engine would open for the art/sound name b."""
    b = b.upper()
    out = []
    for e in present.get(b, ()):
        out.append(b + '.' + e)
    for s in ('TUR', 'BARL', 'W'):
        for e in ('VXL', 'HVA'):
            if e in present.get(b + s, ()):
                out.append(b + s + '.' + e)
    if b[:2] in PREFIXES:
        for letter in 'TA':
            v = b[0] + letter + b[2:]
            if v != b and 'SHP' in present.get(v, ()):
                out.append(v + '.SHP')
    return out

# --- maps
maps = {}   # label -> parsed ini
for (c, fid), d in texts.items():
    rs = [r for r in by_id[fid] if r['container'] == c]
    r = rs[0]
    if r['type'] not in ('MAP', 'INI'):
        continue
    ini = parse_ini(d)
    if not ({'BASIC', 'MAP'} & set(ini) or {'UNITS', 'INFANTRY', 'STRUCTURES', 'TRIGGERS'} & set(ini)):
        continue
    label = '%s:%s' % (c, r['name'] or r['id'])
    maps[label] = (ini, r)
log('maps', len(maps))

def decode_lcw(src):
    dst = bytearray()
    i = 0
    n = len(src)
    while i < n:
        c = src[i]; i += 1
        if c == 0x80:
            break
        if not c & 0x80:
            cnt = (c >> 4) + 3
            pos = len(dst) - (((c & 0x0F) << 8) | src[i]); i += 1
            for k in range(cnt):
                dst.append(dst[pos + k])
        elif not c & 0x40:
            cnt = c & 0x3F
            dst += src[i:i + cnt]; i += cnt
        elif c == 0xFE:
            cnt = src[i] | src[i + 1] << 8; v = src[i + 2]; i += 3
            dst += bytes([v]) * cnt
        else:
            if c == 0xFF:
                cnt = src[i] | src[i + 1] << 8; pos = src[i + 2] | src[i + 3] << 8; i += 4
            else:
                cnt = (c & 0x3F) + 3; pos = src[i] | src[i + 1] << 8; i += 2
            for k in range(cnt):
                dst.append(dst[pos + k])
    return bytes(dst)

def overlay_indices(ini):
    sec = ini.get('OVERLAYPACK')
    if not sec:
        return None
    try:
        raw = base64.b64decode(''.join(sec[k] for k in sorted(sec, key=lambda x: int(x))))
        out = bytearray()
        i = 0
        while i + 4 <= len(raw):
            cs, us = struct.unpack_from('<HH', raw, i); i += 4
            out += decode_lcw(raw[i:i + cs])[:us]; i += cs
        if len(out) != 262144:
            return None
        return collections.Counter(b for b in out if b != 0xFF)
    except Exception:
        return None

INF, VEH, AIR, BLD = (set(ulist(RULES_TS, FSR, k)) for k in ('INFANTRYTYPES', 'VEHICLETYPES', 'AIRCRAFTTYPES', 'BUILDINGTYPES'))
TECHNO = INF | VEH | AIR | BLD
KIND = {}
for k, s in (('infantry', INF), ('vehicle', VEH), ('aircraft', AIR), ('building', BLD)):
    for t in s:
        KIND.setdefault(t, k)
OVERLAYS = ulist(RULES_TS, FSR, 'OVERLAYTYPES')
TERRAIN = set(ulist(RULES_TS, FSR, 'TERRAINTYPES'))
SMUDGE = set(ulist(RULES_TS, FSR, 'SMUDGETYPES'))
ANIMS = set(ulist(RULES_TS, FSR, 'ANIMATIONS'))
VOXANIMS = set(ulist(RULES_TS, FSR, 'VOXELANIMS'))
PSYS = set(ulist(RULES_TS, FSR, 'PARTICLESYSTEMS'))
PARTS = set(ulist(RULES_TS, FSR, 'PARTICLES'))
SWS = set(ulist(RULES_TS, FSR, 'SUPERWEAPONTYPES'))
TIBS = set(ulist(RULES_TS, FSR, 'TIBERIUMS'))

reach = collections.defaultdict(list)    # type -> reasons it can occur in play
mentions = collections.defaultdict(list) # type -> references that do not spawn it

map_place = collections.defaultdict(list)
map_overrides = collections.defaultdict(list)
tf_refs = collections.defaultdict(list)
overlay_use = collections.defaultdict(list)
action_refs = collections.defaultdict(lambda: collections.defaultdict(list))
theme_refs = collections.defaultdict(list)
map_tokens_all = collections.defaultdict(set)

ACTIONS = {}
enum = open(os.path.join(orig_dir, 'code', 'taction.hh'), encoding='latin-1').read()
body = enum[enum.find('enum TActionType'):]
body = body[body.find('{') + 1: body.find('}')]
idx = 0
for m in re.finditer(r'^\s*(TACTION_\w+)\s*(=\s*(-?\d+))?\s*,', body, re.M):
    if m.group(3):
        idx = int(m.group(3))
    ACTIONS[m.group(1)] = idx
    idx += 1
A_SPEECH, A_MOVIE, A_MUSIC, A_SOUND = (ACTIONS.get(x) for x in ('TACTION_PLAY_SPEECH', 'TACTION_PLAY_MOVIE', 'TACTION_PLAY_MUSIC', 'TACTION_PLAY_SOUND'))
A_SOUNDS = {ACTIONS.get(x) for x in ('TACTION_PLAY_SOUND', 'TACTION_PLAY_SOUND_RANDOM', 'TACTION_PLAY_SOUND_AT')}
A_MOVIES = {ACTIONS.get(x) for x in ('TACTION_PLAY_MOVIE', 'TACTION_PLAY_INGAME_MOVIE')}

for label, (ini, r) in maps.items():
    short = label.split(':', 1)[1] + ' (' + label.split(':', 1)[0] + ')'
    for sec, pos in (('UNITS', 1), ('INFANTRY', 1), ('STRUCTURES', 1), ('AIRCRAFT', 1)):
        for v in ini.get(sec, {}).values():
            p = [x.strip().upper() for x in v.split(',')]
            if len(p) > pos:
                map_place[p[pos]].append('%s [%s]' % (short, sec.title()))
    for k, v in ini.get('TERRAIN', {}).items():
        map_place[v.strip().upper()].append('%s [Terrain]' % short)
    for v in ini.get('SMUDGE', {}).values():
        map_place[v.split(',')[0].strip().upper()].append('%s [Smudge]' % short)
    for v in ini.get('BASE', {}).values():
        for t in vtokens(v):
            if t in TECHNO:
                tf_refs[t].append('%s [Base] node (computer rebuild list)' % short)
    for tf in ini_list(ini, 'TASKFORCES'):
        for k, v in ini.get(tf, {}).items():
            p = v.split(',')
            if len(p) == 2:
                tf_refs[p[1].strip().upper()].append('%s TaskForce %s' % (short, tf))
    for sec, kv in ini.items():
        if sec in TECHNO or sec in RULES:
            if sec in ('BASIC', 'MAP', 'GENERAL', 'SPECIALFLAGS', 'AI', 'IQ', 'AUDIOVISUAL', 'COMBATDAMAGE'):
                continue
            if kv:
                map_overrides[sec].append((short, dict(kv)))
    oc = overlay_indices(ini)
    if oc:
        for i, n in oc.items():
            if i < len(OVERLAYS):
                overlay_use[OVERLAYS[i]].append('%s OverlayPack (%d cells)' % (short, n))
    elif 'OVERLAYPACK' in ini:
        overlay_use['?'].append(short + ' OverlayPack not decoded')
    basic = ini.get('BASIC', {})
    for k in ('Intro', 'Brief', 'Win', 'Lose', 'Action', 'PostScore', 'PreMapSelect'):
        if basic.get(k):
            use_file(basic[k].upper() + '.VQA', '%s [Basic] %s=%s' % (short, k, basic[k]))
    if basic.get('Theme'):
        theme_refs[basic['Theme'].upper()].append('%s [Basic] Theme' % short)
    for k, v in ini.get('ACTIONS', {}).items():
        p = v.split(',')
        try:
            cnt = int(p[0])
        except ValueError:
            continue
        for j in range(cnt):
            f = p[1 + j * 8: 1 + (j + 1) * 8]
            if len(f) < 3:
                break
            try:
                a, code, val = int(f[0]), int(f[1]), f[2]
            except ValueError:
                continue
            action_refs[a][val.strip()].append('%s trigger action %s' % (short, k))
    for sec, kv in ini.items():
        if sec in ('ISOMAPPACK5', 'OVERLAYPACK', 'OVERLAYDATAPACK', 'PREVIEWPACK', 'DIGEST'):
            continue
        for v in kv.values():
            map_tokens_all[short].update(vtokens(v))

# --- technotype reachability
GLOBAL_SECS = ['GENERAL', 'AUDIOVISUAL', 'COMBATDAMAGE', 'POWERUPS', 'SPECIALWEAPONS', 'JUMPJETCONTROLS',
               'ANIMTOINFANTRY', 'IQ', 'SPECIALFLAGS', 'MULTIPLAYERDIALOGSETTINGS', 'RADIATION', 'VEINHOLEMONSTER']
def tl(s):
    try:
        return int(RULES.get(s, {}).get('TechLevel', '-1'))
    except ValueError:
        return -1

for s in TECHNO:
    sec = RULES.get(s, {})
    own = [o.strip().upper() for o in sec.get('Owner', '').split(',') if o.strip()]
    if 0 <= tl(s) <= 10 and (set(own) & {'GDI', 'NOD'}):
        reach[s].append('buildable: TechLevel=%d Owner=%s Prerequisite=%s' % (tl(s), sec.get('Owner'), sec.get('Prerequisite', '')))
    elif 0 <= tl(s) <= 10 and own:
        mentions[s].append('TechLevel=%d but Owner=%s (no playable side)' % (tl(s), sec.get('Owner')))
    if sec.get('CrateGoodie', '').lower().startswith(('y', 't', '1')):
        reach[s].append('[%s] CrateGoodie=yes (unit crate, cell.cpp)' % s)
    if map_place.get(s):
        reach[s].append('placed in %d map(s): %s' % (len(map_place[s]), '; '.join(sorted(set(map_place[s]))[:6])))
    if tf_refs.get(s):
        reach[s].append('map teams/base: ' + '; '.join(sorted(set(tf_refs[s]))[:4]) + ' (spawn depends on a trigger or the computer house; unconfirmed)')
    for short, kv in map_overrides.get(s, []):
        try:
            mtl = int(kv.get('TechLevel', tl(s)))
        except ValueError:
            mtl = tl(s)
        if 0 <= mtl <= 10:
            reach[s].append('%s redefines [%s] TechLevel=%s' % (short, s, kv.get('TechLevel', '(rules)')))
for g in GLOBAL_SECS:
    for k, v in RULES.get(g, {}).items():
        if k.startswith('Prerequisite'):
            continue
        for t in vtokens(v):
            if t in TECHNO:
                reach[t].append('rules [%s] %s=%s' % (g.title(), k, v))
for t, v in AI.items():
    pass
# AI taskforces: the computer builds them only when it could build the type anyway
ai_tf = collections.defaultdict(list)
for tf in ulist(AI_TS, AI_FS, 'TASKFORCES'):
    for k, v in AI.get(tf, {}).items():
        p = v.split(',')
        if len(p) == 2:
            ai_tf[p[1].strip().upper()].append(tf)
# superweapon spawns (Hunter Seeker set in [General]); deploy chains: fixpoint
changed = True
while changed:
    changed = False
    for s in list(TECHNO):
        if not reach.get(s):
            continue
        sec = RULES.get(s, {})
        for k in ('DeploysInto', 'UndeploysInto', 'FreeUnit'):
            t = sec.get(k, '').upper()
            if t in TECHNO and not any(x.startswith('%s=' % k) or ('[%s] %s' % (s, k)) in x for x in reach[t]):
                reach[t].append('[%s] %s=%s' % (s, k, t))
                changed = True
for t, tfs in ai_tf.items():
    if t in TECHNO:
        (mentions if not reach.get(t) else reach)[t].append('AI.INI/AIFS.INI TaskForce %s (the computer builds only what it can build)' % ','.join(sorted(set(tfs))[:3]))
# other rules references that do not spawn
for s, kv in RULES.items():
    if s in ('INFANTRYTYPES', 'VEHICLETYPES', 'AIRCRAFTTYPES', 'BUILDINGTYPES'):
        continue
    for k, v in kv.items():
        if k in ('Name', 'UIName'):
            continue
        for t in vtokens(v):
            if t in TECHNO and t != s and not reach.get(t):
                mentions[t].append('rules [%s] %s=%s' % (s, k, v[:40]))
reachable_techno = {t for t in TECHNO if reach.get(t)}

# --- generic closure over the INI graph
live = {}         # ('R'|'A'|'S'|'T', NAME) -> reason
queue = collections.deque()
# Registration lists: the engine reads them to create the type objects, which does not make any
# listed type appear in play. Following them would mark every listed animation, overlay, particle
# and sound as used, so the closure never enters them (types are reached through their users).
LIST_SECTIONS = {'R': {'INFANTRYTYPES', 'VEHICLETYPES', 'AIRCRAFTTYPES', 'BUILDINGTYPES', 'ANIMATIONS', 'VOXELANIMS',
                       'PARTICLES', 'PARTICLESYSTEMS', 'OVERLAYTYPES', 'TERRAINTYPES', 'SMUDGETYPES', 'SUPERWEAPONTYPES',
                       'WARHEADS', 'WEAPONTYPES', 'PROJECTILES', 'HOUSES', 'COUNTRIES', 'SIDES'},
                 'S': {'SOUNDLIST'}, 'T': {'THEMES'}, 'A': set()}
def activate(ns, name, why):
    key = (ns, name.upper())
    if key[1] in LIST_SECTIONS.get(ns, ()):
        return
    if key in live:
        return
    live[key] = why
    queue.append(key)

SKIPKEYS = {'Name', 'UIName', 'Owner', 'ForbiddenHouses', 'RequiredHouses', 'Category'}
referenced_by = {}   # token -> first live rules/art/sound value that names it
def follow_token(t, why, from_techno_ok=False):
    t = t.upper()
    referenced_by.setdefault(t, why)
    if t in TECHNO:
        return
    if t in RULES:
        activate('R', t, why)
    if t in ART:
        activate('A', t, why)
    if t in SOUND:
        activate('S', t, why)
    for f in files_for_base(t):
        use_file(f, why)

for t in reachable_techno:
    why = 'type %s (%s)' % (t, reach[t][0])
    activate('R', t, why)
for g in GLOBAL_SECS + ['GDI', 'NOD', 'NEUTRAL', 'SPECIAL', 'MUTANT', 'TIBERIUMS']:
    if g in RULES:
        activate('R', g, 'rules [%s] (read by the engine)' % g)
for t in TIBS:
    activate('R', t, 'rules [Tiberiums] (Tiberium type)')
# overlays, terrain, smudges placed on maps or produced by the engine
for o, why in overlay_use.items():
    if o in RULES or o in ART:
        activate('R', o, 'overlay placed: ' + why[0])
for t in TERRAIN | SMUDGE:
    if map_place.get(t):
        activate('R', t, 'placed: ' + map_place[t][0])
for t in SMUDGE:
    sec = RULES.get(t, {})
    if any(sec.get(k, '').lower().startswith(('y', 't')) for k in ('Crater', 'Burn')):
        activate('R', t, 'smudge with Crater/Burn=yes is chosen at random by explosions (smudge.cpp)')
for o in OVERLAYS:
    sec = RULES.get(o, {})
    for k in ('Wall', 'Tiberium', 'Crate', 'IsVeins', 'IsVeinholeMonster', 'Explodes'):
        if sec.get(k, '').lower().startswith(('y', 't')) and k in ('Tiberium', 'Crate', 'IsVeins'):
            activate('R', o, 'overlay %s=yes (spawned by growth or crate code)' % k)
# engine literal names as roots
for nm, locs in itertools.chain(engine_names.items(), engine_bare.items()):
    live_locs = [l for l in locs if not l[2]]
    base = nm.split('.')[0]
    for ns, d in (('R', RULES), ('A', ART), ('S', SOUND)):
        if base in d and live_locs:
            activate(ns, base, 'engine literal "%s" %s:%d' % (nm, live_locs[0][0], live_locs[0][1]))
    if base in TECHNO and live_locs:
        mentions[base].append('engine literal %s:%d' % live_locs[0][:2])

# Engine enums that index a type list by position (overlay.hh OverlayType against [OverlayTypes],
# anim.hh AnimType against [Animations], vanim.hh against [VoxelAnims], voc.hh VocType against
# SOUND01.INI [SoundList]). An entry is live when code outside its header uses the enumerator,
# or when a ">= A ... <= B" range test on one line covers it (bridge and train spans).
# The mapping is applied only when the enum length equals the list length.
orig_code = {}
for path in glob.glob(os.path.join(orig_dir, 'code', '*.*')):
    if path.lower().endswith(('.cpp', '.h', '.hh')):
        orig_code[os.path.basename(path)] = open(path, encoding='latin-1').read()
def enum_entries(header, enum_name):
    t = orig_code.get(header, '')
    i = t.find('enum ' + enum_name)
    if i < 0:
        return []
    body = t[t.find('{', i) + 1: t.find('}', i)]
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    body = re.sub(r'//[^\n]*', '', body)
    out = []
    for x in body.split(','):
        n = x.split('=')[0].strip()
        if not n or n.endswith('_NONE'):
            continue
        if n.endswith('_COUNT'):
            break
        out.append(n)
    return out
enum_use = {}
ENUM_LISTS = [('overlay.hh', 'OverlayType', 'R', ulist(RULES_TS, FSR, 'OVERLAYTYPES'), 'OverlayTypes'),
              ('anim.hh', 'AnimType', 'R', ulist(RULES_TS, FSR, 'ANIMATIONS'), 'Animations'),
              ('vanim.hh', 'VoxelAnimType', 'R', ulist(RULES_TS, FSR, 'VOXELANIMS'), 'VoxelAnims'),
              ('voc.hh', 'VocType', 'S', ini_list(SOUND, 'SOUNDLIST'), 'SoundList')]
for header, en, ns, lst, lname in ENUM_LISTS:
    ents = enum_entries(header, en)
    if len(ents) != len(lst):
        enum_use[lname] = 'not applied: enum %s has %d entries, list has %d' % (en, len(ents), len(lst))
        continue
    pos = {e: i for i, e in enumerate(ents)}
    hits = {}
    for fn, txt in orig_code.items():
        if fn == header:
            continue
        for m in re.finditer(r'\b(%s)\b' % '|'.join(map(re.escape, ents)), txt):
            hits.setdefault(m.group(1), '%s:%d' % (fn, txt.count('\n', 0, m.start()) + 1))
        for line in txt.splitlines():
            a = re.search(r'>=\s*(\w+)', line)
            b = re.search(r'<=\s*(\w+)', line)
            if a and b and a.group(1) in pos and b.group(1) in pos:
                for k in range(pos[a.group(1)], pos[b.group(1)] + 1):
                    hits.setdefault(ents[k], '%s range %s..%s' % (fn, a.group(1), b.group(1)))
    n_live = 0
    for e, where in hits.items():
        name = lst[pos[e]]
        activate(ns, name, 'engine enum %s (position %d in [%s] = %s) used at %s' % (e, pos[e], lname, name, where))
        n_live += 1
    enum_use[lname] = 'applied: %d of %d entries used by the engine through %s' % (n_live, len(ents), en)
log('engine enums', enum_use)

# Trigger actions that name a type by its list position (taction.cpp): Play Anim (Data = [Animations]
# index), Meteor Impact (Data.VAnim = [VoxelAnims] index), Particle Anim (Data.PAnim =
# [ParticleSystems] index). Meteor Shower spawns METLARGE/METSMALL (literals, handled above).
for aname, lst, lname in (('TACTION_PLAY_ANIM', ulist(RULES_TS, FSR, 'ANIMATIONS'), 'Animations'),
                          ('TACTION_METEOR_IMPACT', ulist(RULES_TS, FSR, 'VOXELANIMS'), 'VoxelAnims'),
                          ('TACTION_PARTICLE_ANIM', ulist(RULES_TS, FSR, 'PARTICLESYSTEMS'), 'ParticleSystems')):
    for val, whys in action_refs.get(ACTIONS.get(aname), {}).items():
        try:
            activate('R', lst[int(val)], '%s %s ([%s] position %s): %s' % (aname, lst[int(val)], lname, val, whys[0]))
        except (ValueError, IndexError):
            pass

# Theater INIs: tile sets name their tile animations (e.g. waterfalls WA01X, tunnel tops TUNTOP01).
for th in ('TEMPERAT.INI', 'SNOW.INI'):
    d, c = eff(th)
    if d is None:
        continue
    for sec, kv in parse_ini(d).items():
        for k, v in kv.items():
            if any(re.search(r'\s', p.strip()) for p in v.split(',')):
                continue
            for t in vtokens(v):
                if t in RULES or t in ART:
                    follow_token(t, '%s [%s] %s=%s (theater tile set)' % (th, sec, k, v[:30]))

# Map files that redefine a reachable type: their values are live in that map.
for sec, lst in map_overrides.items():
    if sec in reachable_techno:
        for short, kv in lst:
            for k, v in kv.items():
                if k in SKIPKEYS or k.startswith('Prerequisite'):
                    continue
                for t in vtokens(v):
                    follow_token(t, '%s redefines [%s] %s=%s' % (short, sec, k, v[:30]))

while queue:
    ns, name = queue.popleft()
    why = live[(ns, name)]
    src = {'R': RULES, 'A': ART, 'S': SOUND, 'T': THEME}[ns].get(name, {})
    tag = {'R': 'rules', 'A': 'art', 'S': 'sound', 'T': 'theme'}[ns]
    if ns in ('R', 'A'):
        img = RULES.get(name, {}).get('Image', name).upper() if ns == 'R' else name
        if ns == 'R':
            activate('A', img, 'Image of [%s]' % name if img != name else 'art of [%s]' % name)
        for f in files_for_base(img):
            use_file(f, '%s; %s [%s]' % (why.split(';')[0], tag, name) if ns == 'R' else '%s [%s] image (%s)' % (tag, name, why.split(';')[0][:120]))
    if ns == 'S':
        for f in vtokens(src.get('Sounds', name)):
            if 'AUD' in present.get(f, ()):
                use_file(f + '.AUD', 'sound [%s] Sounds= (%s)' % (name, why[:120]))
        if not src and 'AUD' in present.get(name, ()):
            use_file(name + '.AUD', 'sound name %s (%s)' % (name, why[:120]))
    for k, v in src.items():
        if k in SKIPKEYS or k.startswith('Prerequisite'):
            continue
        for t in vtokens(v):
            follow_token(t, '%s [%s] %s=%s' % (tag, name, k, v[:40]))
    # sound keys may name a sound that has no section but a file
    for k, v in src.items():
        if 'Sound' in k or k in ('Report', 'VoiceSelect', 'VoiceMove', 'VoiceAttack', 'VoiceFeedback', 'DieSound'):
            for t in vtokens(v):
                if t not in SOUND and 'AUD' in present.get(t, ()):
                    use_file(t + '.AUD', '%s [%s] %s=%s' % (tag, name, k, v[:40]))

# unreachable technotypes: the files only they name (weak)
for t in TECHNO - reachable_techno:
    img = RULES.get(t, {}).get('Image', t).upper()
    for f in files_for_base(img):
        use_file(f, 'only by unreachable type [%s] (Image=%s)' % (t, img), weak=True)
    a = ART.get(img, {})
    for k, v in a.items():
        for tok in vtokens(v):
            for f in files_for_base(tok):
                use_file(f, 'only by art [%s] %s of unreachable type %s' % (img, k, t), weak=True)

# tiles
for nm, why in tileset_files.items():
    use_file(nm, why)

# engine literals and patterns
for nm, locs in engine_names.items():
    live_locs = [l for l in locs if not l[2]]
    if live_locs:
        use_file(nm, 'engine literal %s:%d' % live_locs[0][:2])
    else:
        use_file(nm, 'engine literal only inside #if 0 at %s:%d' % locs[0][:2], weak=True)
all_names = set(name_of.values())
for lit, rx, f, line, dead in engine_patterns:
    for nm in all_names:
        if rx.match(nm):
            use_file(nm, 'engine pattern "%s" %s:%d' % (lit, f, line), weak=dead)
# speech
vox = open(os.path.join(orig_dir, 'code', 'vox.cpp'), encoding='latin-1').read()
tbl = vox[vox.find('char const * Speech[VOX_COUNT]'):]
tbl = tbl[:tbl.find('};')]
speech = re.findall(r'"([^"]+)"\s*,\s*(?:///\s*(\w+))?', tbl)
code_text = ''
for path in glob.glob(os.path.join(orig_dir, 'code', '*.*')):
    if os.path.basename(path).lower() not in ('vox.cpp', 'vox.h', 'voc.h') and path.lower().endswith(('.cpp', '.h')):
        code_text += open(path, encoding='latin-1').read()
code_ids = set(re.findall(r'\bVOX_\w+\b', code_text))
vox_enum = [e for _, e in speech]
vox_ranges = []
for m in re.finditer(r'Random_Pick\(\s*(VOX_\w+)\s*,\s*(VOX_\w+)\s*\)', code_text):
    if m.group(1) in vox_enum and m.group(2) in vox_enum:
        i0, i1 = vox_enum.index(m.group(1)), vox_enum.index(m.group(2))
        vox_ranges.append((i0, i1, m.group(0)))
ini_text_all = b'\n'.join(texts.values()).decode('latin-1').upper()
for i, (nm, enum_name) in enumerate(speech):
    fn = nm.upper() + '.AUD'
    whys = []
    if enum_name and enum_name in code_ids:
        whys.append('engine plays %s (vox.cpp entry %d)' % (enum_name, i))
    for i0, i1, call in vox_ranges:
        if i0 <= i <= i1:
            whys.append('engine picks it at random: %s (options.cpp, voice volume feedback during a game)' % call)
    if str(i) in action_refs.get(A_SPEECH, {}):
        whys.append('Play speech %d: %s' % (i, action_refs[A_SPEECH][str(i)][0]))
    if re.search(r'=\s*' + re.escape(nm.upper()) + r'\b', ini_text_all):
        whys.append('named in an INI (speech by name)')
    if whys:
        for w in whys:
            use_file(fn, w)
    else:
        use_file(fn, 'only in the engine speech table vox.cpp entry %d (%s); no code or trigger plays it' % (i, enum_name or '-'), weak=True)
# movies
movies = [v.strip().upper() for k, v in ART.get('MOVIES', {}).items()]  # rules.cpp Do_Movies(ArtINI)
for a in A_MOVIES:
    for val, whys in action_refs.get(a, {}).items():
        try:
            mv = movies[int(val)]
            use_file(mv + '.VQA', 'Play movie %s: %s' % (val, whys[0]))
        except (ValueError, IndexError):
            pass
# themes
themes = ini_list(THEME, 'THEMES')
for i, th in enumerate(themes):
    sec = THEME.get(th, {})
    whys = []
    if sec.get('Normal', 'yes').lower().startswith(('y', 't', '1')):
        whys.append('THEME [Themes] %s Normal=yes (random play and the music list)' % th)
    if theme_refs.get(th):
        whys.append(theme_refs[th][0])
    if str(i) in action_refs.get(A_MUSIC, {}):
        whys.append('Play music %d: %s' % (i, action_refs[A_MUSIC][str(i)][0]))
    for w in whys:
        use_file(th + '.AUD', w)
    if not whys:
        use_file(th + '.AUD', 'theme %s Normal=no and no map or trigger names it' % th, weak=True)
# sounds by trigger index
soundlist = ini_list(SOUND, 'SOUNDLIST')
for a in A_SOUNDS:
    for val, whys in action_refs.get(a, {}).items():
        try:
            sname = soundlist[int(val)]
        except (ValueError, IndexError):
            continue
        for f in vtokens(SOUND.get(sname, {}).get('Sounds', sname)):
            if 'AUD' in present.get(f, ()):
                use_file(f + '.AUD', 'Play sound %s (%s): %s' % (val, sname, whys[0]))
# engine bare literals ("TITLE" + ".PCX" built at run time, sidebar and cursor art names, etc.)
for nm, locs in engine_bare.items():
    locs = [l for l in locs if l[0] != 'vox.cpp']   # the speech table is handled with its play sites
    if not locs:
        continue
    live_locs = [l for l in locs if not l[2]]
    if len(nm) < 3 or nm.isdigit():
        continue
    for e in present.get(nm, ()):
        use_file(nm + '.' + e, 'engine literal "%s" %s:%d (extension added at run time; unconfirmed)' % ((nm,) + live_locs[0][:2]) if live_locs
                 else 'engine literal "%s" only inside #if 0' % nm, weak=not live_locs)

# data INIs the engine reads by name (NEWMENU, BATTLE, MISSION, MAPSEL, MPMAPS, TUTORIAL, WDT ...):
# their values name maps, movies, PCX/SHP art and sounds. Fixpoint, since one INI names another.
CORE = {'RULES.INI', 'FIRESTRM.INI', 'ART.INI', 'ARTFS.INI', 'SOUND.INI', 'SOUND01.INI', 'THEME.INI', 'THEME01.INI',
        'AI.INI', 'AIFS.INI', 'TEMPERAT.INI', 'SNOW.INI'}
text_by_name = {}
for (c, fid), d in texts.items():
    n = name_of.get(fid)
    if n and n not in text_by_name:
        rs = sorted([r for r in by_id[fid] if (r['container'], fid) in texts], key=lambda r: rank_of(r['container']))
        text_by_name[n] = texts[(rs[0]['container'], fid)]
done = set()
while True:
    todo = [n for n in text_by_name if uses.get(n) and n not in done and n not in CORE
            and not any(n == lbl.split(':', 1)[1] for lbl in maps)]
    if not todo:
        break
    for n in todo:
        done.add(n)
        ini = parse_ini(text_by_name[n])
        for sec, kv in ini.items():
            for k, v in kv.items():
                # Briefing and description prose (MISSION.INI, MAPSEL01.INI, TUTORIAL.INI) is shown
                # as text and opens no file: skip any value whose comma-separated items hold spaces.
                # Keys are labels, not file names, unless they carry an extension.
                if any(re.search(r'\s', p.strip()) for p in v.split(',')):
                    continue
                for t in vtokens(v) + ([k.upper()] if '.' in k else []):
                    if len(t) < 3 or t.isdigit():
                        continue
                    if '.' in t and t in all_names:
                        use_file(t, '%s [%s] %s' % (n, sec, k))
                    else:
                        for e in present.get(t, ()):
                            use_file(t + '.' + e, '%s [%s] %s=%s' % (n, sec, k, v[:30]))
            for e in present.get(sec, ()):
                if e in ('MAP', 'MPR', 'INI', 'VQA'):
                    use_file(sec + '.' + e, '%s section [%s]' % (n, sec))
# World Domination Tour art built from WDTMAP.INI (names resolved in 3f2)
for nm, why in wdt_files.items():
    use_file(nm, why)
for nm in wdt_voice_names:
    if nm not in wdt_files:
        use_file(nm, 'WDT voice-over %s: its number is in no WDTMAP.INI [VoiceOvers] list, the only source of '
                     'WDT voice numbers (wdtvoice.cpp:92/279/283)' % nm, weak=True)
# MSVQAnim (map selection movies, MAPSEL*.INI MapVQ=) also loads the PCX of the same name as the
# still background (msanim.cpp:624). Mission movies go through Play_Movie, which does not.
for nm in list(uses):
    if nm.endswith('.VQA') and any(' MapVQ' in w for w in uses[nm]):
        pcx = nm[:-4] + '.PCX'
        if 'PCX' in present.get(nm[:-4], ()):
            use_file(pcx, 'msanim.cpp:624 MSVQAnim loads %s beside %s (%s)' % (pcx, nm, uses[nm][0]))

# every map that is used (named by a data INI) makes its [Basic] movies live; maps never named are flagged
for lbl, (ini, r) in maps.items():
    if r['name'] and not uses.get(r['name']):
        for k in ('Intro', 'Brief', 'Win', 'Lose', 'Action', 'PostScore', 'PreMapSelect'):
            v = ini.get('BASIC', {}).get(k)
            if v and v.upper() + '.VQA' in uses:
                uses[v.upper() + '.VQA'] = [w for w in uses[v.upper() + '.VQA'] if not w.startswith(lbl.split(':', 1)[1])] or uses[v.upper() + '.VQA']

# ============================================================================ 6. classify, coverage, output
def doc_cover_map():
    cov = {}
    p = os.path.join(DOCS, 'cut_features.md')
    txt = open(p, encoding='utf-8').read()
    cur = None
    for line in txt.splitlines():
        m = re.match(r'### (A\d+)\.', line)
        if m:
            cur = m.group(1)
        m2 = re.match(r'\| (B\d+) \|', line)
        if m2:
            cur = m2.group(1)
        if line.startswith('## 4.'):
            cur = 'section 4'
        if line.startswith('## 5.') or line.startswith('## 1.'):
            cur = None if line.startswith('## 5.') else 'section 1'
        if cur and cur != 'section 1':
            for m in re.finditer(r'`([^`]+)`', line):
                for t in re.split(r'[\s/,+()…]+', m.group(1)):
                    t = t.strip('.:;').upper()
                    if re.fullmatch(r'[A-Z0-9_\-]{2,16}(\.[A-Z0-9]{3})?', t) and not t.endswith(('.CPP', '.H', '.MD')):
                        cov.setdefault(t.split('.')[0], set()).add(cur)
            for m in re.finditer(r'\b([0-9A-F]{8})\b', line):
                cov.setdefault('#' + m.group(1), set()).add(cur)
    return cov
COV = doc_cover_map()
for k in ('1TNK', '2TNK', '3TNK', 'M113', 'MNLY', 'MRJ', 'MLRS', 'ARTY', 'HELI', 'HIND', 'TRAN', 'JEEP', 'UTNK', 'PROBE'):
    COV.setdefault(k, set()).add('B4')
GENERIC = {'RULES', 'ART', 'ARTFS', 'FIRESTRM', 'SOUND01', 'TEMPERAT', 'SNOW', 'TIBSUN', 'EXPAND01', 'LOCAL', 'CACHE',
           'CONQUER', 'GDI', 'NOD', 'TS', 'FS', 'TL', 'ISOTEMP', 'ISOSNOW', 'SPEECH01', 'SPEECH02', 'E01VOX01', 'E01VOX02'}
for g in GENERIC:
    COV.pop(g, None)

def changes_cover():
    cov = {}
    p = os.path.join(DOCS, 'changes_from_opents.md')
    lines = open(p, encoding='utf-8').read().splitlines()
    on = False
    sub = None
    for line in lines:
        if line.startswith('## '):
            on = line.strip() in ('## Structures and units', '## Added content and credits')
            chap = line[3:].strip()
        elif on and line.startswith('### '):
            sub = line[4:].strip()
        elif on and line.startswith('- **'):
            title = re.match(r'- \*\*([^*]+)\*\*', line).group(1).rstrip('.')
            for m in re.finditer(r'`([^`]+)`', line):
                for t in re.split(r'[\s/,+()]+', m.group(1)):
                    t = t.strip('.:;').upper()
                    if re.fullmatch(r'[A-Z0-9_\-]{2,16}(\.[A-Z0-9]{3,4})?', t) and not t.endswith(('.CPP', '.H', '.MD', '.INI', '.PY')):
                        cov.setdefault(t.split('.')[0], set()).add('changes_from_opents.md: %s / %s' % (sub, title))
    return cov
CHG = changes_cover()
for g in GENERIC | {'TEMPERAT', 'GAMEPLAY', 'RULES'}:
    CHG.pop(g, None)

STRIP_SFX = ('TUR', 'BARL', 'ICON', 'MK', 'W')
def bases(name):
    b = name.rsplit('.', 1)[0].upper() if name else ''
    out = {b}
    for s in STRIP_SFX:
        if b.endswith(s) and len(b) > len(s) + 1:
            out.add(b[:-len(s)])
    if b[:2] in PREFIXES:
        for letter in 'AGTN':
            out |= {x[0] + letter + x[2:] for x in list(out)}
    return out

SPEECH_RX = re.compile(r'^\d\d-[A-Z]\d\d\d\.AUD$')
def coverage(r):
    hits = set()
    if r['name']:
        for b in bases(r['name']):
            hits |= COV.get(b, set())
            hits |= CHG.get(b, set())
        if SPEECH_RX.match(r['name']):
            hits.add('A9')
    hits |= COV.get('#' + r['id'], set())
    return sorted(hits)

img_kind = {}
for t in TECHNO:
    img = RULES.get(t, {}).get('Image', t).upper()
    img_kind.setdefault(img, KIND[t])
    img_kind.setdefault(t, KIND[t])
for t in ANIMS | VOXANIMS | PARTS | PSYS:
    img_kind.setdefault(t, 'anim')
for t in TERRAIN | SMUDGE | set(OVERLAYS):
    img_kind.setdefault(t, 'terrain')

def klass(r):
    t, n = r['type'], (r['name'] or '')
    if t in ('AUD', 'WAV'):
        return 'audio'
    bs = bases(n) if n else set()
    kinds = {img_kind[b] for b in bs if b in img_kind}
    if n.rsplit('.', 1)[0].endswith('ICON') or n.endswith('UICO.SHP'):
        return 'animations_effects_interface'
    if kinds & {'vehicle', 'aircraft'}:
        return 'vehicles_aircraft'
    if 'infantry' in kinds:
        return 'infantry_creatures'
    if kinds & {'building', 'terrain'}:
        return 'structures_terrain_overlays'
    if 'anim' in kinds:
        return 'animations_effects_interface'
    if t in ('VXL', 'HVA'):
        return 'vehicles_aircraft'
    if t == 'TMP' or n.endswith(('.TEM', '.SNO', '.MMT', '.MMS')):
        return 'structures_terrain_overlays'
    if t == 'SHP':
        if n[:2] in PREFIXES:
            return 'structures_terrain_overlays'
        i = r['info']
        if i.get('frames', 0) >= 150 and 30 <= i.get('width', 0) <= 90 and 30 <= i.get('height', 0) <= 90:
            return 'infantry_creatures'
        return 'animations_effects_interface'
    if t in ('PAL', 'PCX', 'FNT'):
        return 'animations_effects_interface'
    return 'video_text_other'

counts = collections.Counter()
for r in records:
    n = r['name']
    reasons = uses.get(n, []) if n else []
    if r['type'] == 'MIX':
        reasons = ['archive (opened by name, init.cpp)'] if r['container'] + '/' + (n or '') not in SHADOWED else []
    if r.get('overridden_by'):
        r['used'] = False
        r['used_reasons'] = []
        r['unused_reason'] = 'the game reads the copy in %s (%s)%s' % (
            r.get('readable_copy') or r['overridden_by'], r['override_reason'],
            '; identical content' if r.get('override_identical') else ('; content differs' if r.get('override_identical') is False else '; no other copy of this id'))
    else:
        r['used'] = bool(reasons)
        r['used_reasons'] = sorted(set(reasons))[:8]
        if not reasons:
            weak = weak_uses.get(n, []) if n else []
            r['unused_reason'] = ('; '.join(sorted(set(weak))[:4])) if weak else ('name unresolved' if not n else 'no shipped INI, map or engine reference')
    if n and n in modern_names or (n and n.split('.')[0] in modern_names):
        r['named_by_modern_engine'] = True
    if os.path.exists(os.path.join(ROOT, n)) if n else False:
        r['loose_file_in_install_root'] = True
    r['class'] = klass(r)
    r['covered'] = coverage(r)
    counts['used' if r['used'] else 'unused'] += 1

os.makedirs(OUT, exist_ok=True)
out_records = []
for r in sorted(records, key=lambda r: (r['container'], r['name'] or '~' + r['id'])):
    o = dict(r)
    pass
    out_records.append(o)
json.dump({'generated': time.strftime('%Y-%m-%d %H:%M'), 'root': ROOT, 'records': out_records},
          open(os.path.join(OUT, 'mix_index.json'), 'w'), indent=1)

# type-level candidates
def files_named(t):
    img = RULES.get(t, {}).get('Image', t).upper()
    return sorted(set(files_for_base(img)) | set(files_for_base(t)))
type_cands = []
for t in sorted(TECHNO - reachable_techno):
    k = KIND[t]
    cls = {'vehicle': 'vehicles_aircraft', 'aircraft': 'vehicles_aircraft', 'infantry': 'infantry_creatures',
           'building': 'structures_terrain_overlays'}[k]
    cov = set()
    for b in {t, RULES.get(t, {}).get('Image', t).upper()}:
        cov |= COV.get(b, set()) | CHG.get(b, set())
    type_cands.append({'kind': 'rules_type', 'list': k, 'type': t, 'class': cls,
                       'name': RULES.get(t, {}).get('Name'), 'TechLevel': RULES.get(t, {}).get('TechLevel'),
                       'Owner': RULES.get(t, {}).get('Owner'), 'image': RULES.get(t, {}).get('Image', t),
                       'files_present': files_named(t), 'non_spawning_mentions': sorted(set(mentions.get(t, [])))[:6],
                       'evidence': 'not buildable (TechLevel/Owner), no CrateGoodie, not placed in any of %d shipped maps, no spawn key names it' % len(maps),
                       'covered': sorted(cov)})
listed_but_used_elsewhere = []
listed_all = TECHNO | TERRAIN | SMUDGE | set(OVERLAYS) | ANIMS | VOXANIMS | PSYS | PARTS | SWS | TIBS
for s, kv in RULES.items():
    if 'Strength' in kv and s not in listed_all:
        type_cands.append({'kind': 'unlisted_rules_section', 'type': s, 'class': 'video_text_other',
                           'name': kv.get('Name'), 'files_present': files_named(s),
                           'evidence': 'has Strength= but is in no type list, so the engine never creates the type unless a map names it',
                           'placed': map_place.get(s, [])[:3], 'covered': sorted(COV.get(s, set()) | CHG.get(s, set()))})
for lst, ns, cls in ((ANIMS, 'Animations', 'animations_effects_interface'), (VOXANIMS, 'VoxelAnims', 'animations_effects_interface'),
                     (PSYS, 'ParticleSystems', 'animations_effects_interface'), (PARTS, 'Particles', 'animations_effects_interface'),
                     (TERRAIN, 'TerrainTypes', 'structures_terrain_overlays'), (SMUDGE, 'SmudgeTypes', 'structures_terrain_overlays'),
                     (set(OVERLAYS), 'OverlayTypes', 'structures_terrain_overlays'), (SWS, 'SuperWeaponTypes', 'animations_effects_interface')):
    for t in sorted(lst):
        if ('R', t) in live or ('A', t) in live:
            continue
        if t in referenced_by:
            # e.g. GACNSTMK in [Animations] but loaded as [GACNST] Buildup=: the art is used even
            # though the list entry itself is never spawned as an animation.
            listed_but_used_elsewhere.append({'list': ns, 'type': t, 'referenced_by': referenced_by[t]})
            continue
        type_cands.append({'kind': 'rules_type', 'list': ns, 'type': t, 'class': cls, 'files_present': files_for_base(t),
                           'evidence': 'listed in [%s] but no live rules/art/sound value, map, or engine literal names it' % ns +
                                       ('' if ns not in ('TerrainTypes', 'OverlayTypes') else '; the random map generator is not modelled'),
                           'covered': sorted(COV.get(t, set()) | CHG.get(t, set()))})
rules_secs = set(RULES)
for s, kv in ART.items():
    if ('A', s) in live:
        continue
    referenced = any(s in vtokens(v) for sec in RULES.values() for v in sec.values()) if False else False
    if s in rules_secs or s in TECHNO:
        continue
    type_cands.append({'kind': 'orphan_art_section', 'type': s, 'class': 'animations_effects_interface',
                       'keys': list(kv)[:8], 'files_present': files_for_base(s),
                       'evidence': 'art section that no live rules, art or sound value reaches',
                       'covered': sorted(COV.get(s, set()) | CHG.get(s, set()))})

used_name = {}
for r in records:
    if r['name']:
        used_name[r['name']] = used_name.get(r['name'], False) or r['used']
for t in type_cands:
    fp = t.get('files_present') or []
    t['files_used_elsewhere'] = {f: (uses.get(f) or ['?'])[0] for f in fp if used_name.get(f)}
    if fp and len(t['files_used_elsewhere']) == len(fp):
        t['note'] = 'the type is dead but every file it names is loaded by another path, so no art is abandoned with it'

CLASSES = ['vehicles_aircraft','infantry_creatures', 'structures_terrain_overlays', 'animations_effects_interface', 'audio', 'video_text_other']
cand = {c: {'files': [], 'types': []} for c in CLASSES}
for r in out_records:
    if r['used'] or r['type'] in ('MIX', 'empty'):
        continue
    if r.get('overridden_by') and r.get('override_identical'):
        continue   # an identical shadowed copy: not an abandoned asset
    cand[r['class']]['files'].append({k: r.get(k) for k in ('container', 'id', 'name', 'name_methods', 'name_confidence', 'type', 'info', 'size',
                                                           'overridden_by', 'override_identical', 'unused_reason', 'covered',
                                                           'named_by_modern_engine', 'loose_file_in_install_root')})
for t in type_cands:
    cand[t['class']]['types'].append(t)
summary = {c: {'files': len(v['files']), 'files_covered': sum(1 for x in v['files'] if x['covered']),
               'types': len(v['types']), 'types_covered': sum(1 for x in v['types'] if x['covered'])} for c, v in cand.items()}
# Every record (used or not) whose name matches a cut_features.md item, so covered items whose
# files were never extracted (B4 voxels, A6 4TNK, A8 FTNK ...) can be extracted by id.
covered_by_id = collections.defaultdict(list)
for r in out_records:
    for cid in r['covered']:
        if r['type'] != 'MIX' and not (r.get('overridden_by') and r.get('override_identical')):
            covered_by_id[cid].append({k: r.get(k) for k in ('container', 'id', 'name', 'type', 'used')})
json.dump({'generated': time.strftime('%Y-%m-%d %H:%M'), 'summary': summary, 'classes': cand,
           'listed_types_used_only_as_art_keys': listed_but_used_elsewhere,
           'covered_items_files': dict(sorted(covered_by_id.items()))},
          open(os.path.join(OUT, 'candidates.json'), 'w'), indent=1)

json.dump({'%08X' % fid: {n: sorted(m) for n, m in d.items()} for fid, d in names.items()},
          open(os.path.join(OUT, 'names.json'), 'w'), indent=0)
json.dump({t: {'kind': KIND[t], 'reachable': bool(reach.get(t)), 'reasons': reach.get(t, []), 'mentions': sorted(set(mentions.get(t, [])))[:8]}
           for t in sorted(TECHNO)}, open(os.path.join(OUT, 'type_reachability.json'), 'w'), indent=1)

method_count = collections.Counter()
for r in records:
    if r['name']:
        method_count[r['name_methods'][0].split('+')[0] if r['name_methods'] else '?'] += 1
stats = {
    'archives': len(containers), 'shadowed_archives': {k: v[0] for k, v in SHADOWED.items()},
    'records': len(records), 'unique_ids': len(by_id),
    'resolved_records': sum(1 for r in records if r['name']), 'unresolved_records': sum(1 for r in records if not r['name']),
    'resolved_ids': len(name_of), 'unresolved_ids': len(by_id) - len(name_of),
    'used': counts['used'], 'unused': counts['unused'],
    'overridden_records': sum(1 for r in records if r.get('overridden_by')),
    'overridden_differing': sum(1 for r in records if r.get('overridden_by') and r.get('override_identical') is False),
    'by_type': collections.Counter(r['type'] for r in records),
    'unresolved_by_type': collections.Counter(r['type'] for r in records if not r['name']),
    'resolved_by_first_method': method_count,
    'candidates': summary, 'maps_scanned': len(maps), 'technotypes': len(TECHNO), 'reachable_technotypes': len(reachable_techno),
    'ini_sources': ini_src, 'lmd_names': len(lmd_names), 'disk_name_lists': disk_lists,
    'engine_literals': len(engine_names), 'engine_patterns': len(engine_patterns),
    'overlay_unpacked_maps': sum(1 for l, (ini, r) in maps.items() if overlay_indices(ini) is not None),
    'action_ids': {'speech': A_SPEECH, 'movie': A_MOVIE, 'music': A_MUSIC, 'sound': A_SOUND},
    'brute_force': {m: {'guesses': g, 'targets': n, 'expected_chance_matches': round(g * n / 2.0 ** 32, 3)} for m, (g, n) in BRUTE_STATS.items()},
    'name_confidence': collections.Counter((r.get('name_confidence') or 'unresolved').split(':')[0] for r in records),
    'wdt_names': len(wdt_files),
    'engine_enum_lists': enum_use,
    'listed_types_used_only_as_art_keys': len(listed_but_used_elsewhere),
    'unused_by_class': collections.Counter(r['class'] for r in records if not r['used']),
}
json.dump(stats, open(os.path.join(OUT, 'stats.json'), 'w'), indent=1, default=dict)
log('done', json.dumps({k: stats[k] for k in ('archives', 'records', 'resolved_records', 'unresolved_records', 'used', 'unused')}))
print(json.dumps(summary, indent=1))
