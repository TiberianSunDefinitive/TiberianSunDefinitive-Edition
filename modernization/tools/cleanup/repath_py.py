"""Rewrites string literals that start with a moved project folder into calls on the single path setting.

    py -I repath_py.py [--write] [--list FILE] ROOT [ROOT ...]

A literal (not an f-string, not a docstring, not part of an implicit concatenation) whose value starts with
C:/Westwood/SUN/modernization, /OpenTS-src or /_worktrees (the dev folder) or /Reference (the work folder) becomes
(_SUN_DEV + '/modernization/...') or (_SUN_WORK + '/Reference/...'); the separator style of the rest is kept.
Game-folder paths (rules.ini, Maps, Speech, ...) stay as they are. A small prelude after the module docstring finds
modernization/tools/sunpaths.py (modernization/paths.json, env SUN_*_DIR) and falls back to the environment and
the old default. Without --write it only reports. Files that do not parse are skipped and counted.
"""
import ast
import io
import os
import re
import sys
import tokenize

SKIP_DIRS = {'upscale', 'snapshots', 'downloads', 'audio_library', 'exports', 'results', '_out', '.venv', 'venv',
             'site-packages', '__pycache__', 'build', 'build-x64', 'RunOut', 'thirdparty', '.git', 'node_modules', 'comfy'}
PAT = re.compile(r'^[A-Za-z]:[\\/]+Westwood[\\/]+SUN(?=[\\/]+(modernization|OpenTS-src|_worktrees|Reference)(?:[\\/]|$))', re.I)
DEV_KINDS = {'modernization', 'openTS-src'.lower(), '_worktrees'}

PRELUDE = '''import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV, WORK as _SUN_WORK
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
'''


def line_offsets(text):
    offs = [0]
    for line in text.splitlines(True):
        offs.append(offs[-1] + len(line))
    return offs


def process(path, write):
    raw = open(path, 'rb').read()
    try:
        text = raw.decode('utf-8-sig')
    except UnicodeDecodeError:
        return 'skip-encoding', 0, 0
    crlf = '\r\n' in text
    text = text.replace('\r\n', '\n')
    if 'Westwood' not in text or '_sun_d' in text and 'sunpaths' in text:
        return 'none', 0, 0
    try:
        tree = ast.parse(text)
    except SyntaxError:
        return 'skip-syntax', 0, 0
    doc_pos = set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Expr) and isinstance(node.value, ast.Constant) and isinstance(node.value.value, str):
            doc_pos.add((node.value.lineno, node.value.col_offset))
    offs = line_offsets(text)
    toks = list(tokenize.generate_tokens(io.StringIO(text).readline))
    edits = []   # (start, end, new)
    left = 0
    need_dev = need_work = False
    for i, t in enumerate(toks):
        if t.type != tokenize.STRING:
            continue
        m_pre = re.match(r'^([A-Za-z]*)', t.string).group(1).lower()
        if 'f' in m_pre or 'b' in m_pre:
            continue
        try:
            val = ast.literal_eval(t.string)
        except Exception:
            continue
        if not isinstance(val, str) or not PAT.match(val):
            continue
        if t.start in doc_pos:
            left += 1
            continue
        prev_t = toks[i - 1] if i else None
        next_t = toks[i + 1] if i + 1 < len(toks) else None
        if (prev_t is not None and prev_t.type == tokenize.STRING) or (next_t is not None and next_t.type == tokenize.STRING):
            left += 1
            continue
        kind = PAT.match(val).group(1)
        rest = val[len('C:/Westwood/SUN'):]
        is_dev = kind.lower() in DEV_KINDS
        name = '_SUN_DEV' if is_dev else '_SUN_WORK'
        back = '\\' in rest and '/' not in rest
        base = name + ('.replace("/", "\\\\")' if back else '')
        new = '(%s + %r)' % (base, rest)
        s = offs[t.start[0] - 1] + t.start[1]
        e = offs[t.end[0] - 1] + t.end[1]
        edits.append((s, e, new))
        need_dev |= is_dev
        need_work |= not is_dev
    if not edits:
        return 'none', 0, left
    if not write:
        return 'would', len(edits), left
    for s, e, new in sorted(edits, reverse=True):
        text = text[:s] + new + text[e:]
    # insertion point: after docstring and __future__ imports, else after leading comments
    tree2 = ast.parse(text)
    ins_line = 0
    body = tree2.body
    for n in body:
        if (isinstance(n, ast.Expr) and isinstance(n.value, ast.Constant) and isinstance(n.value.value, str) and n is body[0]) or \
           (isinstance(n, ast.ImportFrom) and n.module == '__future__'):
            ins_line = n.end_lineno
        else:
            break
    lines = text.split('\n')
    if ins_line == 0:
        while ins_line < len(lines) and (lines[ins_line].startswith('#') or not lines[ins_line].strip()) and ins_line < 3:
            ins_line += 1
    prel = PRELUDE
    if not need_work:
        prel = prel.replace('DEV as _SUN_DEV, WORK as _SUN_WORK', 'DEV as _SUN_DEV').replace('    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")\n', '')
    if not need_dev:
        prel = prel.replace('DEV as _SUN_DEV, WORK as _SUN_WORK', 'WORK as _SUN_WORK').replace('    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")\n', '')
    lines[ins_line:ins_line] = prel.rstrip('\n').split('\n')
    text = '\n'.join(lines)
    ast.parse(text)
    if crlf:
        text = text.replace('\n', '\r\n')
    bom = raw.startswith(b'\xef\xbb\xbf')
    open(path, 'wb').write((b'\xef\xbb\xbf' if bom else b'') + text.encode('utf-8'))
    return 'written', len(edits), left


def main():
    args = sys.argv[1:]
    write = '--write' in args
    args = [a for a in args if a != '--write']
    lst = None
    if '--list' in args:
        k = args.index('--list')
        lst = args[k + 1]
        del args[k:k + 2]
    files = []
    if lst:
        files = [l.strip() for l in open(lst, encoding='utf-8') if l.strip()]
    for root in args:
        for dp, dn, fn in os.walk(root):
            dn[:] = [d for d in dn if d not in SKIP_DIRS and not d.startswith('build-')]
            for f in fn:
                if f.endswith('.py') and f != 'sunpaths.py' and f != 'repath_py.py':
                    files.append(os.path.join(dp, f))
    tot = {}
    n_edits = n_left = 0
    for f in files:
        st, ne, nl = process(f, write)
        tot[st] = tot.get(st, 0) + 1
        n_edits += ne
        n_left += nl
        if st in ('would', 'written') or nl:
            print(st, ne, nl, f.replace('\\', '/'))
    print('SUMMARY', tot, 'literals', n_edits, 'left-in-doc-or-concat', n_left)


if __name__ == '__main__':
    main()
