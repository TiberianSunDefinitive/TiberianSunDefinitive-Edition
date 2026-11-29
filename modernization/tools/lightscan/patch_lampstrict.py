import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
p = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\structlights.cpp')
t = open(p, 'rb').read().decode('ascii').replace('\r\n', '\n')
t = t.replace('''	bool const white = hi >= 215 && luma >= 190;
	bool const coloured = hi >= 225 && (hi - lo) >= 90;''', '''	bool const white = hi >= 235 && lo >= 200;
	bool const coloured = hi >= 240 && (hi - lo) >= 120;
	(void)luma;''')
old = '''		if (patch.Count <= MAX_LAMP_PIXELS) {
			patches.push_back(patch);
		}'''
new = '''		/*
		 * A lamp is a small patch, at least two pixels, clearly brighter than the art around it; a lone
		 * pixel or a highlight on bright paint is not.
		 */
		if (patch.Count < 2 || patch.Count > MAX_LAMP_PIXELS) {
			continue;
		}
		float ring = 0.0f;
		int ring_count = 0;
		int const x0 = int(patch.SumX / patch.Count + 0.5f);
		int const y0 = int(patch.SumY / patch.Count + 0.5f);
		int const span = 2 + int(patch.Count / 6);
		for (int yy = std::max(0, y0 - span); yy <= std::min(h - 1, y0 + span); yy++) {
			for (int xx = std::max(0, x0 - span); xx <= std::min(w - 1, x0 + span); xx++) {
				int const at = yy * w + xx;
				unsigned char const index = pixels[at];
				float tr, tg, tb, tbr;
				if (index == 0 || Is_Lit_Index(index, tr, tg, tb, tbr)) {
					continue;
				}
				RGBClass const & c = SchemePalette[index];
				ring += float(std::max({int(c.Get_Red()), int(c.Get_Green()), int(c.Get_Blue())})) / 255.0f;
				ring_count++;
			}
		}
		float const mean = patch.Bright / float(patch.Count);
		if (ring_count > 0 && ring / float(ring_count) > 0.62f * mean) {
			continue;
		}
		patches.push_back(patch);'''
assert old in t
t = t.replace(old, new)
open(p, 'wb').write(t.replace('\n', '\r\n').encode('ascii'))
print('ok')
