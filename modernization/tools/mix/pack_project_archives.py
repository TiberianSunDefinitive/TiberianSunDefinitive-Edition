"""Select the project's own loose game files, stage copies of them and write the project archives.

    py -I pack_project_archives.py build  <game dir> <out dir> [--stage <dir>]
    py -I pack_project_archives.py testcopy <game dir> <archives dir> <test dir> --packed|--loose|--bare

`build` copies the selected loose files to <stage dir> (default <out dir>/_src, same relative names) and writes
the archives into <out dir> with write_mix.py, then checks each one (read back with mixlib, bytes and SHA-256,
stock id collisions).

`testcopy` makes a data folder for the isolated bench (-DataDir): hard links (same volume, no copy) of the stock
archives, the loose-only kinds and the stock-named override files, plus
    --packed  the project archives and none of the packed loose files
    --loose   the packed files as loose files and no project archive
    --bare    neither (a negative control)
Only the kinds proven to load from an archive in the stage 3 prove-out are selected here (see the "Proven layout"
heading of modernization/docs/_triage/cleanup-packing.md).
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

# Stock names that stay loose: they win over patch.mix / expand01.mix only as loose files, or would win in more
# lookups than today if packed (cleanup-packing.md 3.2 and the coordinator's decision).
STOCK_NAMED_SHP = {'CA0008.SHP', 'CT0008.SHP', 'CHAMSPY.SHP', 'SBAGICON.SHP', 'UMAGICON.SHP', 'WEATICON.SHP', 'WEEDICON.SHP'}
STOCK_NAMED_INI = {'RULES.INI', 'ART.INI', 'AI.INI', 'AIFS.INI', 'FIRESTRM.INI', 'MAPSEL01.INI', 'THEME01.INI', 'WDTCHOICE.INI'}
# INI files the game writes, reads raw or that belong to the old install: never packed.
NOT_PACKED_INI = {'SUN.INI', 'LASTGAME.INI', 'CNC-DDRAW.INI', 'DDRAW.INI', 'OPENTS.INI', 'WDTHIST.INI'}
# Project INI files that no run can show loading from an archive: nothing reads them today (SNIPER.INI: the mode was
# cancelled; MUSCHAIR.INI: no mode names it; TACITUS.INI: the mode is switched off in gamemode.cpp) or only a deprecated
# ruleset path does (CNCNET.INI). They stay loose.
NOT_PROVEN_INI = {'SNIPER.INI', 'MUSCHAIR.INI', 'CNCNET.INI', 'TACITUS.INI'}
# TEM and SNO (the infected and crystallised tree art) appear only after minutes of play and no bench scene shows them, so
# their load from an archive is not proven: they stay loose. SHP (icons, spike, sensor array), VXL and HVA are proven.
ART_EXT = ('.shp', '.vxl', '.hva')


def _files(d, ext=('.wav',)):
    return sorted(n for n in os.listdir(d) if os.path.isfile(os.path.join(d, n)) and n.lower().endswith(ext))


def select(game, kinds=None):
    """Return {archive name: [(stored name, absolute source path), ...]} for the project archives."""
    root = [n for n in os.listdir(game) if os.path.isfile(os.path.join(game, n))]
    art = sorted(n for n in root if n.lower().endswith(ART_EXT) and n.upper() not in STOCK_NAMED_SHP)
    ini = sorted(n for n in root if n.lower().endswith('.ini') and n.upper() not in STOCK_NAMED_INI | NOT_PACKED_INI | NOT_PROVEN_INI)
    sets = {
        'PCACHE.MIX': [(n, os.path.join(game, n)) for n in art],
        'EXPAND99.MIX': [(n, os.path.join(game, n)) for n in ini]
                        + [('Taunts\\TAUNTS.INI', os.path.join(game, 'Taunts', 'TAUNTS.INI'))]
                        + [(n, os.path.join(game, n)) for n in _files(game)],
        'EXPAND98.MIX': [],
        'EXPAND97.MIX': [],
    }
    for sub in ('Speech/EVA', 'Speech/CABAL', 'Speech/Duel/EVA', 'Speech/Duel/CABAL', 'Taunts', 'BuildingSounds', 'Ambient'):
        d = os.path.join(game, *sub.split('/'))
        sets['EXPAND98.MIX'] += [(sub.replace('/', '\\') + '\\' + n, os.path.join(d, n)) for n in _files(d)]
    cd = os.path.join(game, 'Chatter')
    for s in sorted(os.listdir(cd)):
        if os.path.isdir(os.path.join(cd, s)):
            sets['EXPAND97.MIX'] += [('Chatter\\' + s + '\\' + n, os.path.join(cd, s, n)) for n in _files(os.path.join(cd, s))]
    if kinds:
        sets = {k: v for k, v in sets.items() if k in kinds}
    return sets


def build(game, out, stage=None, kinds=None):
    out = os.path.abspath(out)
    stage = os.path.abspath(stage or os.path.join(out, '_src'))
    os.makedirs(out, exist_ok=True)
    sets = select(game, kinds)
    recipe = {'out_dir': out, 'stock_dir': game, 'allow_override': [], 'archives': []}
    for arch, ents in sets.items():
        staged = []
        for name, src in ents:
            dst = os.path.join(stage, arch, name.replace('\\', os.sep))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            staged.append({'name': name, 'src': dst})
        recipe['archives'].append({'name': arch, 'entries': staged})
    rp = os.path.join(out, 'recipe.json')
    json.dump(recipe, open(rp, 'w'), indent=1)
    return subprocess.call([sys.executable, '-I', os.path.join(HERE, 'write_mix.py'), 'build', rp])


def _link(src, dst):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.exists(dst):
        return
    try:
        os.link(src, dst)
    except OSError:
        shutil.copy2(src, dst)


def testcopy(game, arch_dir, dest, mode):
    packed = {n.upper() for ents in select(game).values() for n, _ in ents}
    skip_top = {'.git', 'modernization', 'OpenTS-src', '_worktrees', 'Reference', 'Exceptions', 'Debug', 'Cache', 'rmcache', 'Profiles',
                'Saved Games', 'Chatter', 'Speech', 'Taunts', 'BuildingSounds', 'Ambient', 'Chatter_untreated', 'cutscenes', 'Extras',
                'Graphics', 'Documentation', 'discord_social_sdk', 'CnCNet5', '_parked', 'New Sounds (Renegade)', 'unsloth-tmp', 'Saved'}
    n = 0
    for name in os.listdir(game):
        p = os.path.join(game, name)
        if os.path.isfile(p):
            low = name.lower()
            if '.bak' in low or '.pre-' in low or low.endswith(('.pdb', '.map')) and low.startswith('game'):
                continue
            if low.startswith('game') and low.endswith('.exe') or low.startswith('language'):
                continue
            if name.upper() in packed and mode != '--loose':
                continue
            _link(p, os.path.join(dest, name))
            n += 1
        elif name not in skip_top and not name.startswith('_') and 'backup' not in name.lower():
            for dp, dn, fn in os.walk(p):
                dn[:] = [d for d in dn if not d.startswith('_') and 'backup' not in d.lower()]
                for f in fn:
                    if '.bak' in f.lower() or '.pre-' in f.lower():
                        continue
                    _link(os.path.join(dp, f), os.path.join(dest, os.path.relpath(os.path.join(dp, f), game)))
                    n += 1
        # packed folders are present only in the loose copy
    cu = os.path.join(game, 'cutscenes', '_Upscale')
    if os.path.isdir(cu):
        for f in os.listdir(cu):
            if os.path.isfile(os.path.join(cu, f)):
                _link(os.path.join(cu, f), os.path.join(dest, 'cutscenes', '_Upscale', f))
    if mode == '--loose':
        for ents in select(game).values():
            for name, src in ents:
                _link(src, os.path.join(dest, name.replace('\\', os.sep)))
                n += 1
    if mode == '--packed':
        for a in os.listdir(arch_dir):
            if a.upper().endswith('.MIX'):
                _link(os.path.join(arch_dir, a), os.path.join(dest, a))
                n += 1
    print('test copy %s: %d files linked in %s' % (mode, n, dest))
    return 0


def main(argv):
    if len(argv) >= 4 and argv[1] == 'build':
        stage = argv[argv.index('--stage') + 1] if '--stage' in argv else None
        return build(argv[2], argv[3], stage)
    if len(argv) >= 6 and argv[1] == 'testcopy':
        return testcopy(argv[2], argv[3], argv[4], argv[5])
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
