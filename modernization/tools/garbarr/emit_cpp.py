"""emit_cpp.py: prints the C++ facade tables for building.cpp from slots.py, and a slot-layout dump
(manning order) per type for cross-checking the C++ port."""
import sys
import slots
from common import garrisonables

print('static GarrisonAutoVStruct const GarrisonAutoV[] = {')
for k, v in slots.AUTO.items():
    print('\t{ "%s", %d, %d, %d, %d },' % ((k,) + v))
print('};')
print()
print('static GarrisonSegTableStruct const GarrisonSegTable[] = {')
for k, segs in slots.SEGMENTS.items():
    body = ', '.join('{ %d, %d, %d, %d }' % s for s in segs)
    print('\t{ "%s", %d, { %s } },' % (k, len(segs), body))
print('};')
if 'dump' in sys.argv:
    for b in garrisonables():
        print(b['name'], slots.layout(b['name'], b['fw'], b['fh'], b['maxocc']))
