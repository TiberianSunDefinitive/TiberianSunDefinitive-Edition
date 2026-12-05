r"""Extract the walker (mech) sounds of Command & Conquer 3: Tiberium Wars: footsteps, gear and servo movement, move starts and
idle loops of the Juggernaut, the Avatar, the Mammoth tank and the Scrin tripod. Read only on the install.

Run:  py -I cnc3_mech_extract.py [--game DIR] [--out DIR]
      default out: <dev>/modernization/audio_library/cnc3_mech

Each AudioFile the listed AudioEvents reference (newest manifest of every archive, base first, patches after, as cnc3_extract.py
reads them) is decoded with ffmpeg (ea_cdata, EA XAS ADPCM), mixed to mono, resampled to 22050 Hz (swr, 64-tap filter) and written as 16-bit
PCM WAV named tw_<unit>_<event>_<letter>.wav, with a 3 ms fade in and a 10 ms fade out and no gain change. index.csv lists the
event, the source asset and archive, the length and the peak. The sound assignment tool shows the folder as the library
"Tiberium Wars mech sounds". Nothing is written inside the game or the install folder.
"""
import argparse
import csv
import math
import os
import subprocess
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cnc3_extract as X  # noqa: E402
import cnc3_manifest as M  # noqa: E402
import cnc3_refpack  # noqa: E402

MOD = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(MOD, 'audio_library', 'cnc3_mech')

# AudioEvent name -> (unit, event) used in the file names.
EVENTS = {
	'GDI_Juggernaught_Footstep': ('juggernaut', 'step'),
	'GDI_Juggernaught_MoveStart': ('juggernaut', 'movestart'),
	'GDI_Juggernaught_MoveSweetener': ('juggernaut', 'servo'),
	'NOD_AvatarWarMech_Footstep': ('avatar', 'step'),
	'NOD_AvatarWarMech_GearMovement_Long': ('avatar', 'gear'),
	'NOD_AvatarWarMech_GearMovement_Short': ('avatar', 'gear'),
	'NOD_AvatarWarMech_MoveStart': ('avatar', 'movestart'),
	'NOD_AvatarWarMech_IdleLoop': ('avatar', 'idle'),
	'MammothMoveStart': ('mammoth', 'movestart'),
	'MammothIdleLoop': ('mammoth', 'idle'),
	'ALI_AnnihilatorTripod_Foostep': ('tripod', 'step'),
}
SR = 22050


def decode(blob, dst, tmp):
	if blob[:2] == b'\x10\xfb':
		blob = cnc3_refpack.decompress(blob)
	src = os.path.join(tmp, 'in.cdata')
	with open(src, 'wb') as f:
		f.write(blob)
	nsamp = int.from_bytes(blob[4:8], 'big')
	r = subprocess.run([X.FFMPEG, '-hide_banner', '-loglevel', 'error', '-y', '-f', 'ea_cdata', '-i', src,
		'-af', 'atrim=end_sample=%d,aresample=%d:filter_size=64:cutoff=0.97,afade=t=in:d=0.003,areverse,afade=t=in:d=0.010,areverse' % (nsamp, SR),
		'-ac', '1', '-ar', str(SR), '-c:a', 'pcm_s16le', dst], capture_output=True, text=True)
	os.remove(src)
	return r.returncode == 0 and os.path.isfile(dst) and os.path.getsize(dst) > 44, r.stderr.strip()[:200]


def measure(path):
	with wave.open(path, 'rb') as w:
		n = w.getnframes()
		data = w.readframes(n)
	peak = 0
	for i in range(0, len(data), 2):
		v = abs(int.from_bytes(data[i:i + 2], 'little', signed=True))
		peak = max(peak, v)
	return round(n / float(SR), 3), peak


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument('--game', default=X.GAME)
	ap.add_argument('--out', default=OUT)
	a = ap.parse_args()
	cdata, manifests = X.scan_archives(a.game)
	assets = {}
	events = {}
	for p, off, size, base in sorted(manifests, key=lambda m: (X.version_key(m[0]), m[0])):
		try:
			lst = M.load(X.read_blob(p, off, size))
		except Exception:
			continue
		for x in lst:
			assets[(x.type_id, x.instance_id)] = x
			if x.name.startswith('AudioEvent:') and x.name[len('AudioEvent:'):] in EVENTS:
				events[x.name[len('AudioEvent:'):]] = x
	os.makedirs(a.out, exist_ok=True)
	rows = []
	tmp = tempfile.mkdtemp(prefix='cnc3mech_')
	seen = set()
	for name, (unit, ev) in EVENTS.items():
		e = events.get(name)
		if e is None:
			print('event not found:', name)
			continue
		# Events that share recordings (the Avatar's long and short gear movement) give each file once.
		files = [assets[r] for r in e.refs if r in assets and assets[r].name.startswith('AudioFile:') and assets[r].name not in seen]
		seen.update(af.name for af in files)
		for i, af in enumerate(files):
			cname = af.cdata_name()
			if cname not in cdata:
				print('no stream for', af.name)
				continue
			p, off, size = cdata[cname]
			out = 'tw_%s_%s_%s.wav' % (unit, ev, chr(ord('a') + i) if i < 26 else str(i))
			ok, err = decode(X.read_blob(p, off, size), os.path.join(a.out, out), tmp)
			if not ok:
				print('decode failed', af.name, err)
				continue
			sec, peak = measure(os.path.join(a.out, out))
			rows.append({'file': out, 'unit': unit, 'event': ev, 'audio_event': name, 'asset': af.name[len('AudioFile:'):],
				'archive': os.path.relpath(p, a.game).replace(os.sep, '/'), 'seconds': sec, 'peak_dbfs': round(20 * math.log10(max(peak, 1) / 32768.0), 1)})
	os.rmdir(tmp)
	with open(os.path.join(a.out, 'index.csv'), 'w', encoding='utf-8', newline='') as f:
		w = csv.DictWriter(f, fieldnames=['file', 'unit', 'event', 'audio_event', 'asset', 'archive', 'seconds', 'peak_dbfs'])
		w.writeheader()
		w.writerows(rows)
	print('%d files written to %s' % (len(rows), a.out))


if __name__ == '__main__':
	main()
