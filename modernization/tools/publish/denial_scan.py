"""Denial scan for the published tree (patterns of docs/_triage/github-prepush.md, section 2).

usage: py -I denial_scan.py <tree-dir>

Prints the hits (class and file) and exits 1 when there is one. The owner's name forms, the machine and
profile names, the player handle and the Discord ids are read at run time from the owner's own files
(docs/_triage/authorless-survey.md, the game's SUN.INI, docs/_triage/discord-status.md, the environment) and are
never written into any file or into the output: hits are reported by class only.
Not repeated from the first publication: the comparison of file ids and SHA-256 with the stock archives (only text
kinds are selected, and the stock-named files found then are in exclude.txt).
"""
import os
import re
import sys

BS = chr(92)
DEV = 'C:/Westwood/SUN-dev'
GAME = 'C:/Westwood/SUN'
SURVEY = DEV + '/modernization/docs/_triage/authorless-survey.md'
DISCORD = DEV + '/modernization/docs/_triage/discord-status.md'
BAD_EXT = {'.exe', '.dll', '.pdb', '.lib', '.obj', '.ilk', '.map', '.mix', '.vqa', '.aud', '.mp4', '.mkv', '.sav',
           '.dmp', '.mdmp', '.log', '.wav', '.png', '.shp', '.vxl', '.hva', '.pal', '.jpg', '.gif', '.bmp', '.ttf'}
BAD_NAME = re.compile(r'(^|/)(SUN\.INI|\.env|credentials[^/]*|settings\.local\.json|Debug|Exceptions)(/|$)', re.I)
# a hit that was reviewed and found harmless: (class, path suffix)
ALLOW = {('first-name-ci', 'tools/audio/assign/proposals.json')}
TOKENS = [('github-token', re.compile(r'\b(gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,})')),
          ('aws-key', re.compile(r'\bAKIA[0-9A-Z]{16}\b')),
          ('private-key', re.compile(r'-----BEGIN [A-Z ]*PRIVATE KEY-----')),
          ('slack-token', re.compile(r'\bxox[abprs]-[A-Za-z0-9-]{10,}')),
          ('auth-header', re.compile(r'Authorization:\s*(Bearer|Basic|token)\s+[A-Za-z0-9._~+/=-]{16,}', re.I)),
          ('google-key', re.compile(r'\bAIza[0-9A-Za-z_-]{35}\b')),
          ('hf-key', re.compile(r'\bhf_[A-Za-z0-9]{30,}')),
          ('sk-key', re.compile(r'\bsk-(ant-)?[A-Za-z0-9_-]{30,}')),
          ('jwt', re.compile(r'\beyJ[A-Za-z0-9_-]{10,}\.eyJ[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]{10,}')),
          ('discord-context', re.compile(r'(application_id|client_id|user_id)\W{1,6}\d{17,20}', re.I))]
USERPATH = re.compile(r'[A-Za-z]:[\\/]+Users[\\/]+([^\\/\s"\'<>:*?|]+)', re.I)
PLACEHOLDER = {'public', 'default', 'default user', 'all users', '%username%', '<user>', '<name>', 'user', 'you',
               'username', 'name', 'x', '*'}


def read(path):
    try:
        with open(path, encoding='utf-8', errors='replace') as fh:
            return fh.read()
    except OSError:
        return ''


def forms():
    """name forms to look for, read at run time: (class, compiled regex)"""
    out = []
    survey = read(SURVEY)
    m = re.search(r'"Author of the Definitive Edition",\s*"([^"]+)"', survey)
    if m:
        full = m.group(1).split()
        out.append(('owner-full-name', re.compile(re.escape(' '.join(full)), re.I)))
        if len(full) > 1:
            out.append(('owner-surname', re.compile(r'\b' + re.escape(full[-1]) + r'\b', re.I)))
            out.append(('first-name', re.compile(r'\b' + re.escape(full[0]) + r'\b')))
            out.append(('first-name-ci', re.compile(r'\b' + re.escape(full[0]) + r'\b', re.I)))
    m = re.search(r'committed as "([^"]+)"', survey)
    if m:
        old = m.group(1).strip()
        out.append(('old-project-name', re.compile(r'[\s_-]*'.join(re.escape(c) for c in old.replace(' ', '')), re.I)))
        out.append(('old-name-pair', re.compile(re.escape(old).replace(r'\ ', r'[\s_-]*'), re.I)))
        out.append(('old-name-word', re.compile(r'\b' + re.escape(old.split()[-1]) + r'\b')))
    for cls, val in (('windows-profile', os.environ.get('USERNAME', '')),
                     ('profile-folder', os.path.basename(os.environ.get('USERPROFILE', ''))),
                     ('machine-name', os.environ.get('COMPUTERNAME', ''))):
        if len(val) >= 3:
            out.append((cls, re.compile(re.escape(val), re.I)))
    ini = read(GAME + '/SUN.INI')
    m = re.search(r'^Handle=(.+)$', ini, re.M)
    if m and len(m.group(1).strip()) >= 3:
        out.append(('player-handle', re.compile(re.escape(m.group(1).strip()), re.I)))
    m = re.search(r'^LastUsed=(.+)$', read(GAME + '/Profiles/PROFILES.INI'), re.M)
    if m and len(m.group(1).strip()) >= 3:
        out.append(('profile-name', re.compile(r'\b' + re.escape(m.group(1).strip()) + r'\b')))
    return out


def discord_ids(tree):
    allowed = set(re.findall(r'\d{17,20}', read(os.path.join(tree, 'code/discordrpc.h'))))
    ids = set(re.findall(r'\b\d{17,20}\b', read(DISCORD) + read(GAME + '/SUN.INI')))
    return {i for i in ids if i not in allowed}


def scan(tree):
    hits = []
    pats = forms()
    ids = discord_ids(tree)
    sub = tree.rstrip('/') + '/thirdparty/bgfx.cmake'
    for root, dirs, files in os.walk(tree):
        dirs[:] = [d for d in dirs if d != '.git' and (root.replace(BS, '/') + '/' + d) != sub]
        for f in files:
            full = os.path.join(root, f)
            rel = os.path.relpath(full, tree).replace(BS, '/')
            ext = os.path.splitext(f)[1].lower()
            if ext in BAD_EXT and not rel.startswith(('code/', 'manual/', 'thirdparty/')):
                hits.append(('binary-or-stock-kind', rel))
            if BAD_NAME.search(rel):
                hits.append(('forbidden-file-name', rel))
            try:
                with open(full, 'rb') as fh:
                    data = fh.read()
            except OSError:
                continue
            if b'\x00' in data[:4096]:
                continue
            text = data.decode('utf-8', errors='replace')
            found = set()
            for cls, rx in pats:
                if rx.search(text) and not any(rel.endswith(a[1]) and cls == a[0] for a in ALLOW):
                    found.add(cls)
            for cls, rx in TOKENS:
                if rx.search(text):
                    found.add(cls)
            for m in USERPATH.finditer(text):
                if m.group(1).lower() not in PLACEHOLDER:
                    found.add('windows-user-path')
            for i in ids:
                if i in text:
                    found.add('discord-id')
            for cls in sorted(found):
                hits.append((cls, rel))
    return hits


if __name__ == '__main__':
    tree = sys.argv[1].replace(BS, '/')
    hits = scan(tree)
    for cls, rel in hits:
        print('%s\t%s' % (cls, rel))
    print('denial scan: %d hit(s)' % len(hits))
    sys.exit(1 if hits else 0)
