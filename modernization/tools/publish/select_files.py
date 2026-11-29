"""Select the project files that go into the published repository.

Prints one relative path per line for the tree to build (paths under modernization/ and game/), with the source file
on the same line after a tab. The rule reproduces the first publication (see docs/_triage/github-published.md):
text and source kinds only, whitelisted folders, no ignored or generated folders, no file over 50 MB, minus the
exclusion list in exclude.txt. Run with py -I.
"""
import fnmatch
import os
import sys

DEV = 'C:/Westwood/SUN-dev'
GAME = 'C:/Westwood/SUN'
HERE = os.path.dirname(os.path.abspath(__file__)).replace(chr(92), '/')
MAXSIZE = 50 * 1024 * 1024

TEXT_EXT = {'.py', '.txt', '.md', '.ps1', '.cpp', '.json', '.hpp', '.inc', '.ini', '.bat', '.html', '.csv',
            '.hlsl', '.tsv', '.patch', '.awk', '.c', '.h', '.vtt'}
# top-level folders of modernization/ that are published (with the depth rule noted)
MOD_DIRS = ['assets/abandoned', 'bench', 'docs', 'include', 'ini', 'package', 'shaders', 'src', 'tests', 'tools']
MOD_TOP_FILES = {'build_all_locked.ps1', 'build_and_report.ps1', 'build_locked.ps1', 'build_worktree_locked.ps1',
                 'mk_taunts.py', 'paths.json', 'paths.ps1'}
# folder names that are never published, at any depth
SKIP_DIRS = {'__pycache__', 'node_modules', '.git', 'results', 'snapshots', '_out', 'raw', 'staged', 'work',
             '_cache', 'ComfyUI', 'Piper', 'models', 'venv', '.venv', 'site-packages', 'Lib', 'Scripts', 'dist',
             'build', 'out', '_work', '_from_game', '_history', '_downloads'}
SKIP_FILE = ['*.log', '*.bak', '*.orig', '_tmp_*', 'commitmsg.txt', 'SUN.INI*', '*.pyc']
SKIP_PATHS = ['tools/mix/ini/*', 'tools/crashcatch.py', 'tools/hangwatch.py']


def skip_name(name):
    return any(fnmatch.fnmatch(name, p) for p in SKIP_FILE)


def walk(root, prefix):
    for r, ds, fs in os.walk(root):
        ds[:] = sorted(d for d in ds if d not in SKIP_DIRS)
        for f in sorted(fs):
            full = os.path.join(r, f)
            rel = prefix + os.path.relpath(full, root).replace(chr(92), '/')
            yield rel, full.replace(chr(92), '/')


def excluded(path, patterns):
    return any(fnmatch.fnmatch(path, p) for p in patterns)


def selection():
    excl = []
    with open(HERE + '/exclude.txt', encoding='utf-8') as fh:
        for line in fh:
            line = line.strip()
            if line and not line.startswith('#'):
                excl.append(line)
    out = {}
    mod = DEV + '/modernization'
    for name in MOD_TOP_FILES:
        if os.path.isfile(mod + '/' + name):
            out['modernization/' + name] = mod + '/' + name
    for d in MOD_DIRS:
        for rel, full in walk(mod + '/' + d, 'modernization/' + d + '/'):
            sub = rel[len('modernization/'):]
            name = os.path.basename(rel)
            ext = os.path.splitext(name)[1].lower()
            if ext not in TEXT_EXT or skip_name(name) or excluded(sub, SKIP_PATHS):
                continue
            if sub.startswith('tools/upscale/') and '/' in sub[len('tools/upscale/'):]:
                continue  # only the top-level files of tools/upscale (the pilot, models and ComfyUI folders stay out)
            if d == 'docs' and '/' in sub[len('docs/'):]:
                continue  # documents only, not the working folders below docs/
            if d == 'assets/abandoned' and ext != '.md':
                continue
            out[rel] = full
    # game data: (published folder, source folder, extensions)
    for pub, src, exts in [('game/EXPAND99', DEV + '/game-src/EXPAND99', {'.ini'}),
                           ('game/Captions/en', GAME + '/Captions/en', {'.vtt', '.csv'}),
                           ('game/Shell', GAME + '/Shell', {'.txt'}),
                           ('game/Cameos', GAME + '/Cameos', {'.json'})]:
        if not os.path.isdir(src):
            continue
        for rel, full in walk(src, pub + '/'):
            if os.path.splitext(rel)[1].lower() in exts and not skip_name(os.path.basename(rel)):
                out[rel] = full
    for n in ['CNCNET.INI', 'SNIPER.INI', 'MUSCHAIR.INI', 'TACITUS.INI', 'SPATIAL.INI']:
        if os.path.isfile(GAME + '/' + n):
            out['game/root/' + n] = GAME + '/' + n
    return {k: v for k, v in out.items() if not excluded(k, excl) and os.path.getsize(v) <= MAXSIZE}


if __name__ == '__main__':
    for k, v in sorted(selection().items()):
        print(k + '\t' + v)
