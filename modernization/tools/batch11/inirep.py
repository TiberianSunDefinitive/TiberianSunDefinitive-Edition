"""inirep.py FILE OLDFILE NEWFILE : replace exactly one occurrence of OLD text with NEW text,
matching with normalised line endings and preserving the file's own line ending style."""
import sys
path, oldp, newp = sys.argv[1:4]
raw = open(path, 'rb').read().decode('latin-1')
crlf = '\r\n' in raw
txt = raw.replace('\r\n', '\n')
old = open(oldp, 'rb').read().decode('latin-1').replace('\r\n', '\n')
new = open(newp, 'rb').read().decode('latin-1').replace('\r\n', '\n')
n = txt.count(old)
if n != 1:
    print('MATCHES', n, '- nothing changed'); sys.exit(1)
txt = txt.replace(old, new)
if crlf: txt = txt.replace('\n', '\r\n')
open(path, 'wb').write(txt.encode('latin-1'))
print('ok', path)
