"""Writes code/psoseed.h, the pipelines a new installation makes before its first match, from the pipelines.lst files of played ones.

    py tools/psoseed.py <list> [<list> ...]

A list is <user folder>/Cache/pso/pipelines.lst and holds what its installation has drawn so far. Together they should cover all three
theatres by day and night, every stop of the camera's zoom and the menus. A pipeline is known by its shaders: after a change of shaders
the lists have to be played anew, and what is out of date in the seed is passed over by the game. The format is code/recordpack.h's.
"""
import struct
import sys
from pathlib import Path

KIND = 0x31504552		# RECIPE_KIND in code/psoahead.cpp.
HEAD = struct.Struct('<4I')
FIELDS = struct.Struct('<5I')		# Id, Vertex, Pixel, Compute, Unused: how a record begins.


def checksum(data):
	total = 2166136261
	for byte in data:
		total = ((total ^ byte) * 16777619) & 0xFFFFFFFF
	return total


def unpack(data, name):
	kind, size, count, total = HEAD.unpack_from(data)
	if kind != KIND or total != checksum(data[HEAD.size:]):
		sys.exit(f'{name}: not a list of this kind, or damaged')
	records, now, at = [], bytearray(size), HEAD.size
	for _ in range(count):
		to = 0
		while to < size:
			same, other = data[at], data[at + 1]
			to += same
			now[to:to + other] = data[at + 2:at + 2 + other]
			to += other
			at += 2 + other
		records.append(bytes(now))
	return size, records


def pack(size, records):
	out, last = bytearray(), bytes(size)
	for now in records:
		at = 0
		while at < size:
			same = 0
			while at + same < size and same < 255 and now[at + same] == last[at + same]:
				same += 1
			at += same
			other = 0
			while at + other < size and other < 255 and now[at + other] != last[at + other]:
				other += 1
			out += bytes((same, other)) + now[at:at + other]
			at += other
		last = now
	return HEAD.pack(KIND, size, len(records), checksum(out)) + bytes(out)


def main():
	if len(sys.argv) < 2:
		sys.exit(__doc__)
	found, size = {}, 0
	for name in sys.argv[1:]:
		one, records = unpack(Path(name).read_bytes(), name)
		if size not in (0, one):
			sys.exit(f'{name}: written by another version of the game')
		size, before = one, len(found)
		for record in records:
			number, vertex, pixel, compute, _ = FIELDS.unpack_from(record)
			found[number] = FIELDS.pack(number, vertex, pixel, compute, 0) + record[FIELDS.size:]
		print(f'{name}: {len(records)} pipelines, {len(found) - before} new')
	records = sorted(found.values(), key=lambda record: (FIELDS.unpack_from(record)[1], FIELDS.unpack_from(record)[0]))
	packed = pack(size, records)
	assert unpack(packed, 'the seed') == (size, records)

	header = Path(__file__).resolve().parent.parent / 'code' / 'psoseed.h'
	text = header.read_bytes().decode('ascii').replace('\r\n', '\n')
	start = text.index('inline constexpr uint8_t PSO_SEED[]')
	lines = [','.join(str(byte) for byte in packed[at:at + 40]) + ',' for at in range(0, len(packed), 40)]
	text = text[:start] + 'inline constexpr uint8_t PSO_SEED[] = {\n\t' + '\n\t'.join(lines) + '\n};\n'
	header.write_bytes(text.replace('\n', '\r\n').encode('ascii'))
	print(f'{header}: {len(records)} pipelines in {len(packed)} bytes')


if __name__ == '__main__':
	main()
