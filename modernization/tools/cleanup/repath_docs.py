"""Rewrites the moved-folder prefixes in the documents that are executed or that agents are told to read.

    py -I repath_docs.py [--write] FILE [FILE ...]

C:\\Westwood\\SUN\\modernization, \\OpenTS-src, \\_worktrees become <DEV>\\...; \\Reference becomes <WORK>\\Reference
(the slash style of each hit is kept). Game-folder paths (Game.exe, SUN.INI, rules.ini, Maps, ...) are not touched.
Adds one "Folder roles" note after the first heading line (once) so the placeholders are explained.
Historical records (old progress files, finished briefs, results, backups) are not given to this script.
"""
import re
import sys

PAT = re.compile(r'[A-Za-z]:([\\/])+Westwood[\\/]+SUN([\\/])+(modernization|OpenTS-src|_worktrees|Reference)(?![-\w])', re.I)
NOTE = ('> Folder roles (one setting, `modernization/paths.json`, read by `paths.ps1` and `tools/sunpaths.py`): '
        '`<GAME>` is the installed game (`C:\\Westwood\\SUN`); `<DEV>` holds `OpenTS-src`, `modernization` and `_worktrees` '
        '(today `C:\\Westwood\\SUN`, after the cleanup `C:\\Westwood\\SUN-dev`); `<WORK>` holds `Reference` and generation material '
        '(today `C:\\Westwood\\SUN`, after the cleanup `C:\\Westwood\\SUN-work`); `<DIST>` holds packages, backups and archives '
        '(`C:\\Westwood\\SUN-dist`). Read each placeholder as the folder that file names.\n')


def sub(m):
    sep = m.group(2)
    name = m.group(3)
    if name.lower() == 'reference':
        return '<WORK>%sReference' % sep
    return '<DEV>%s%s' % (sep, name)


def main():
    args = sys.argv[1:]
    write = '--write' in args
    files = [a for a in args if a != '--write']
    total = 0
    for f in files:
        raw = open(f, 'rb').read()
        crlf = b'\r\n' in raw
        bom = raw.startswith(b'\xef\xbb\xbf')
        text = raw.decode('utf-8-sig').replace('\r\n', '\n')
        new, n = PAT.subn(sub, text)
        note = 'Folder roles (one setting' not in new and (n > 0)
        if note:
            lines = new.split('\n')
            k = 1 if lines and lines[0].startswith('#') else 0
            lines[k:k] = ['', NOTE.rstrip('\n'), ''] if k else [NOTE.rstrip('\n'), '']
            new = '\n'.join(lines)
        print('%s %d%s %s' % ('write' if write else 'would', n, ' +note' if note else '', f))
        total += n
        if write and (n or note):
            if crlf:
                new = new.replace('\n', '\r\n')
            open(f, 'wb').write((b'\xef\xbb\xbf' if bom else b'') + new.encode('utf-8'))
    print('total', total)


if __name__ == '__main__':
    main()
