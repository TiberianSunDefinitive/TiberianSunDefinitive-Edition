import sys
path = sys.argv[1]
raw = open(path, 'rb').read().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')
def rep(old, new):
    global t
    assert t.count(old) == 1, (t.count(old), old[:90])
    t = t.replace(old, new)

# 1. Shaped light (flare / hard spot) drawing, after Glow_Draw_Occluded.
anchor = '\n\n/*\n * Tiberium field haze (render only).'
func = r'''


/*
 * Shaped lights (render only), drawn after the ground glows through the same occlusion mask:
 *  - a flare: a small round light where a lamp physically is on a structure, a tight core and
 *    a faint halo (two records), optionally with a short horizontal lens streak. It is never
 *    hidden by its own structure (its light point sits on that structure's front corner) and
 *    keeps full strength on it; a structure standing in front of it does hide it.
 *  - a spot: an iso ellipse lit evenly to a short soft rim, for the light tower's pool.
 */
struct ShapedLight
{
	int X, Y, RX, RY;		// Composite pixels.
	int Red, Green, Blue;	// Peak 0..255.
	int LightX, LightY;		// World point the light stands for (occlusion).
	bool Flare;				// Flare falloff and full strength on its own structure; else spot.
	bool Streak;			// Add a horizontal lens streak (flares only).
};
static std::vector<ShapedLight> _ShapedLights;


static inline void Screen_Blend(unsigned short & pixel, int ar, int ag, int ab)
{
	unsigned int const p = pixel;
	int const r8 = (p >> 8) & 0xF8;
	int const g8 = (p >> 3) & 0xFC;
	int const b8 = (p << 3) & 0xF8;
	int const nr = r8 + ((ar * (255 - r8)) >> 8);
	int const ng = g8 + ((ag * (255 - g8)) >> 8);
	int const nb = b8 + ((ab * (255 - b8)) >> 8);
	pixel = static_cast<unsigned short>(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
}


/// <summary>
/// Is a light standing at (light_x, light_y) hidden at composite pixel (x, y) by a structure?
/// Returns 0 hidden, 256 open ground, or a lower weight on a structure's face it lights.
/// </summary>
static inline int Occlusion_Weight(int x, int y, int light_x, int light_y, bool full_on_face)
{
	if (_GroundOcc.empty()) return(256);
	int const qx = (x - _GroundOccRect.X) >> 2;
	int const qy = (y - _GroundOccRect.Y) >> 2;
	if (qx < 0 || qy < 0 || qx >= _GroundOccW || qy >= _GroundOccH) return(256);
	unsigned short const id = _GroundOcc[size_t(qy) * size_t(_GroundOccW) + size_t(qx)];
	if (id == 0) return(256);
	GroundOccluder const & o = _GroundOccluders[id - 1];
	if (light_x < o.X1 && light_y < o.Y1) return(0);
	return(full_on_face ? 256 : 180);
}


static void Shaped_Draw(unsigned short * buffer, int pitch, Rect const & clip, ShapedLight const & s)
{
	int const rx = std::max(1, s.RX);
	int const ry = std::max(1, s.RY);
	int const top = std::max(s.Y - ry, clip.Y);
	int const bottom = std::min(s.Y + ry, clip.Y + clip.Height - 1);
	int const left = std::max(s.X - rx, clip.X);
	int const right = std::min(s.X + rx, clip.X + clip.Width - 1);
	float const irx2 = 1.0f / float(rx * rx);
	float const iry2 = 1.0f / float(ry * ry);

	for (int y = top; y <= bottom; y++) {
		unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(y) * pitch);
		float const dy2 = float((y - s.Y) * (y - s.Y)) * iry2;
		for (int x = left; x <= right; x++) {
			float const d2 = float((x - s.X) * (x - s.X)) * irx2 + dy2;
			if (d2 >= 1.0f) continue;
			float w;
			if (s.Flare) {
				float const t = 1.0f - std::sqrt(d2);
				w = t * t * t;
			} else {
				float const d = std::sqrt(d2);
				w = d <= 0.82f ? 1.0f : 1.0f - (d - 0.82f) / 0.18f;
				w = w * w * (3.0f - 2.0f * w);
			}
			int wi = int(w * 256.0f);
			if (wi <= 0) continue;
			wi = (wi * Occlusion_Weight(x, y, s.LightX, s.LightY, s.Flare)) >> 8;
			if (wi <= 0) continue;
			Screen_Blend(line[x], (s.Red * wi) >> 8, (s.Green * wi) >> 8, (s.Blue * wi) >> 8);
		}
	}

	if (s.Flare && s.Streak && s.Y >= clip.Y && s.Y < clip.Y + clip.Height) {
		int const len = rx * 3;
		unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(s.Y) * pitch);
		for (int x = std::max(s.X - len, clip.X); x <= std::min(s.X + len, clip.X + clip.Width - 1); x++) {
			float const t = 1.0f - float(std::abs(x - s.X)) / float(len);
			int wi = int(t * t * 110.0f);
			wi = (wi * Occlusion_Weight(x, s.Y, s.LightX, s.LightY, true)) >> 8;
			if (wi <= 0) continue;
			Screen_Blend(line[x], (s.Red * wi) >> 8, (s.Green * wi) >> 8, (s.Blue * wi) >> 8);
		}
	}
}'''
rep(anchor, func + anchor)

# 2. Clear the shaped list each frame with the occlusion mask.
rep('''				_GroundOcc.clear();
				_GroundOccluders.clear();
''', '''				_GroundOcc.clear();
				_GroundOccluders.clear();
				_ShapedLights.clear();
''')

# 3. Lamps become flares at their physical position.
a = t.index('\t\t\t\t\t/*\n\t\t\t\t\t * Throws one lamp onto the ground.')
b = t.index('\t\t\t\t\t/*\n\t\t\t\t\t * The body\'s current frame')
flare = r'''					/*
					 * One lamp as a small lens flare where it physically is on the art. sx/sy are its screen
					 * offset from the building's Render_Coord pixel. Its light point is this structure's front
					 * corner, so the structure never hides its own lamps but anything in front of it does.
					 * Body lamps (windows, floodlights) carry a faint streak; overlay blinkers are small and soft.
					 */
					int lamp_index = 0;
					int const own_x1 = corner.X + b->Class->Width() * CELL_LEPTON;
					int const own_y1 = corner.Y + b->Class->Height() * CELL_LEPTON;
					auto throw_lamp = [&](StructureLamp const & lamp, float sx, float sy, float scale) {
						int const li = lamp_index++;
						if (GpuSprite_Skip_Cpu || _ShapedLights.size() >= 1500) return;
						if (red && (Cell_Hash(bi, li) & 3u) == 0) return;		// Some lamps of a wrecked building are out.
						float lamp_level = level;
						if (yellow) {
							unsigned int const lamp_hash = Cell_Hash(bi * 16 + li, static_cast<int>(flicker_step));
							lamp_level *= 0.55f + 0.45f * static_cast<float>(lamp_hash & 255u) / 255.0f;
						}
						bool const blinker = scale < 1.0f;
						float const strength = scale * lamp.Weight * lamp_level * (blinker ? (0.20f + 0.80f * lamp_night) : lamp_night);
						if (strength < 0.03f) return;

						int const px = bpx.X + TacticalRect.X + static_cast<int>(sx);
						int const py = bpx.Y + TacticalRect.Y + static_cast<int>(sy);
						if (px < ground_clip.X - 16 || px >= ground_clip.X + ground_clip.Width + 16 ||
							py < ground_clip.Y - 16 || py >= ground_clip.Y + ground_clip.Height + 16) return;

						auto peak = [](float c, float s) { return std::clamp(static_cast<int>(c * s * 255.0f), 0, 255); };
						float const core_s = std::min(1.0f, strength * 0.95f);
						float const halo_s = strength * 0.30f;
						// Core: lamp colour washed toward white, as a hot light reads.
						float const cr = 0.5f + 0.5f * lamp.Red;
						float const cg = 0.5f + 0.5f * lamp.Green;
						float const cb = 0.5f + 0.5f * lamp.Blue;
						int const core_r = blinker ? 2 : 3;
						int const halo_r = blinker ? 6 : 10;

						ShapedLight halo = { px, py, halo_r, halo_r, peak(lamp.Red, halo_s), peak(lamp.Green, halo_s), peak(lamp.Blue, halo_s), own_x1, own_y1, true, false };
						ShapedLight core = { px, py, core_r, core_r, peak(cr, core_s), peak(cg, core_s), peak(cb, core_s), own_x1, own_y1, true, !blinker && strength > 0.25f };
						_ShapedLights.push_back(halo);
						_ShapedLights.push_back(core);
					};

'''
t = t[:a] + flare + t[b:]
rep('throw_lamp(lamp, ox + static_cast<float>(lamp.DX), oy + static_cast<float>(lamp.DY), 0.85f);',
    'throw_lamp(lamp, ox + static_cast<float>(lamp.DX), oy + static_cast<float>(lamp.DY), 0.45f);')

# 4. Light tower: a crisp spot, no wash (the soft glows remain only as the GPU fallback).
a = t.index('\t\t\t\t\tfloat const s = 0.55f + 0.35f * night;\n\t\t\t\t\tadd_glow(spot, 360.0f')
b = t.index('\t\t\t\t/*\n\t\t\t\t * Vehicle and infantry lights (vehiclelights_data.h).')
spot = r'''					float const s = 0.55f + 0.35f * night;
					if (GpuSprite_Skip_Cpu) {
						add_glow(spot, 300.0f, 1.0f, 0.97f, 0.88f, 0.50f * s);		// GPU view: its glow path only.
						continue;
					}
					Point2D spx;
					if (!Coord_To_Pixel(spot, spx)) continue;
					spx += Point2D(TacticalRect.X, TacticalRect.Y);
					int const peak_r = std::clamp(static_cast<int>(255.0f * 0.46f * s), 0, 255);
					ShapedLight disc = { spx.X, spx.Y, 40, 20, peak_r, (peak_r * 248) >> 8, (peak_r * 226) >> 8, spot.X, spot.Y, false, false };
					_ShapedLights.push_back(disc);
					ShapedLight hot = { spx.X, spx.Y, 22, 11, peak_r / 3, (peak_r * 82) >> 8, (peak_r * 76) >> 8, spot.X, spot.Y, false, false };
					_ShapedLights.push_back(hot);
				}

'''
t = t[:a] + spot + t[b:]
rep(' * Light tower spotlights. The pool on the ground is drawn here as a soft glow (the 1999 fixed\n\t\t\t\t * box ring is left to the classic mode, see BuildingLightClass::Draw_It), with a faint wash\n\t\t\t\t * along the ground under the beam. The beam\'s edge lines are still drawn by the light itself.',
    ' * Light tower spotlights. The pool on the ground is a crisp, evenly lit disc with a short soft\n\t\t\t\t * rim and a hotter centre (the 1999 fixed box ring is left to the classic mode, see\n\t\t\t\t * BuildingLightClass::Draw_It). The beam\'s edge lines are still drawn by the light itself.')

# 5. Draw the shaped lights after the ground glows.
rep('''			if (ground_count > 0) {
				unsigned short * ground_pixels = NULL;''', '''			if (ground_count > 0 || !_ShapedLights.empty()) {
				unsigned short * ground_pixels = NULL;''')
rep('''						Glow_Draw_Occluded(ground_pixels, ground_pitch, ground_clip, g, _GroundAtX[gi], _GroundAtY[gi]);
						CompositeDirty_Mark_Surface(composite, Intersect(ground_clip, Rect(g.X - g.Radius - 1, g.Y - g.Radius - 1, g.Radius * 2 + 3, g.Radius * 2 + 3)));
					}''', '''						Glow_Draw_Occluded(ground_pixels, ground_pitch, ground_clip, g, _GroundAtX[gi], _GroundAtY[gi]);
						CompositeDirty_Mark_Surface(composite, Intersect(ground_clip, Rect(g.X - g.Radius - 1, g.Y - g.Radius - 1, g.Radius * 2 + 3, g.Radius * 2 + 3)));
					}
					for (ShapedLight const & s : _ShapedLights) {
						Shaped_Draw(ground_pixels, ground_pitch, ground_clip, s);
						int const ext = s.Streak ? s.RX * 3 : s.RX;
						CompositeDirty_Mark_Surface(composite, Intersect(ground_clip, Rect(s.X - ext - 1, s.Y - s.RY - 1, ext * 2 + 3, s.RY * 2 + 3)));
					}''')

out = t.replace('\n', '\r\n') if crlf else t
open(path, 'wb').write(out.encode('utf-8'))
print('ok')
