# Copies the first 256 KB of each MIX named on the command line to <name>.head beside this script.
import os, sys
here = os.path.dirname(os.path.abspath(__file__))
for path in sys.argv[1:]:
    with open(path, 'rb') as f:
        data = f.read(262144)
    tag = os.path.basename(os.path.dirname(path)) + '_' + os.path.basename(path)
    with open(os.path.join(here, tag + '.head'), 'wb') as out:
        out.write(data)
    print(tag, len(data))
