import sys
path = sys.argv[1]
raw = open(path, 'rb').read().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')
def rep(old, new, count=1):
    global t
    assert t.count(old) == count, (t.count(old), old[:80])
    t = t.replace(old, new)

# G. occlusion-aware glow draw, after Glow_Draw.
anchor = '\n\n/*\n * Tiberium field haze (render only).'
func = r'''


/*
 * Ground light occlusion (render only). Structures are part of the cached ground picture the
 * ground lights are blended into, so without this a light behind a building would shine through
 * it. Each frame a quarter resolution mask records, per 4x4 pixels, which structure's art covers
 * that spot (the frontmost one); a light whose ground point lies behind that structure (inside
 * the quarter-plane behind its foundation's front corner) leaves those pixels alone, while a light
 * in front of it falls on the structure's face, a little dimmer, as light bouncing off the wall.
 */
struct GroundOccluder { int X1; int Y1; };
static std::vector<unsigned short> _GroundOcc;
static std::vector<GroundOccluder> _GroundOccluders;
static Rect _GroundOccRect;
static int _GroundOccW = 0;
static int _GroundOccH = 0;


static void Glow_Draw_Occluded(unsigned short * buffer, int pitch, Rect const & clip, TacticalGlow const & glow, int light_x, int light_y)
{
	int const rx = std::clamp(glow.Radius, 0, MAX_GLOW_RADIUS);
	if (rx < 2 || !clip.Is_Valid()) {
		return;
	}
	int const ry = std::max(1, rx / 2);
	int const top = std::max(glow.Y - ry, clip.Y);
	int const bottom = std::min(glow.Y + ry, clip.Y + clip.Height - 1);
	if (top > bottom) {
		return;
	}
	bool const masked = !_GroundOcc.empty();

	long long const one = 256LL << 16;
	long long const kx = one / (static_cast<long long>(rx) * rx);
	long long const ky = one / (static_cast<long long>(ry) * ry);

	for (int y = top; y <= bottom; y++) {
		int const abs_dy = std::abs(y - glow.Y);
		if (abs_dy > ry) continue;
		int const half = _EllipseSpan[rx][abs_dy];
		if (half <= 0) continue;
		long long const row = static_cast<long long>(abs_dy) * abs_dy * ky;
		int const left = std::max(glow.X - half, clip.X);
		int const right = std::min(glow.X + half, clip.X + clip.Width - 1);
		if (left > right) continue;

		int const qy = (y - _GroundOccRect.Y) >> 2;
		unsigned short const * occ_row = (masked && qy >= 0 && qy < _GroundOccH) ? &_GroundOcc[size_t(qy) * size_t(_GroundOccW)] : NULL;

		unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(y) * pitch);
		for (int x = left; x <= right; x++) {
			long long const dx = x - glow.X;
			long long const d2 = (row + dx * dx * kx) >> 16;
			if (d2 >= 256) continue;
			int w = _GlowFalloff[d2];

			if (occ_row != NULL) {
				int const qx = (x - _GroundOccRect.X) >> 2;
				if (qx >= 0 && qx < _GroundOccW && occ_row[qx] != 0) {
					GroundOccluder const & o = _GroundOccluders[occ_row[qx] - 1];
					if (light_x < o.X1 && light_y < o.Y1) {
						continue;		// Behind this structure: hidden by it.
					}
					w = (w * 180) >> 8;	// On the structure's face: lit, a little less than open ground.
				}
			}

			int const ar = (glow.Red * w) >> 8;
			int const ag = (glow.Green * w) >> 8;
			int const ab = (glow.Blue * w) >> 8;
			if ((ar | ag | ab) == 0) continue;
			unsigned int const p = line[x];
			int const r8 = (p >> 8) & 0xF8;
			int const g8 = (p >> 3) & 0xFC;
			int const b8 = (p << 3) & 0xF8;
			int const nr = r8 + ((ar * (255 - r8)) >> 8);
			int const ng = g8 + ((ag * (255 - g8)) >> 8);
			int const nb = b8 + ((ab * (255 - b8)) >> 8);
			line[x] = static_cast<unsigned short>(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
		}
	}
}'''
rep(anchor, func + anchor)

# GPU route now exists for ground glows: compute them in that mode too.
rep('if (Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD && !GpuSprite_Skip_Cpu && ground_clip.Is_Valid() && composite->Bytes_Per_Pixel() == 2) {',
    'if (Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD && ground_clip.Is_Valid() && (GpuSprite_Skip_Cpu || composite->Bytes_Per_Pixel() == 2)) {')

# A. record each glow's ground point.
rep('''			static TacticalGlow _GroundGlows[MAX_GROUND_GLOWS];
''', '''			static TacticalGlow _GroundGlows[MAX_GROUND_GLOWS];
			static int _GroundAtX[MAX_GROUND_GLOWS];	// World point each glow stands for (occlusion).
			static int _GroundAtY[MAX_GROUND_GLOWS];
''')
rep('''					if (Glow_Make(_GroundGlows[ground_count], lpt, radius, red, green, blue, strength, ground_clip)) {
						ground_count++;
					}
				};
''', '''					if (Glow_Make(_GroundGlows[ground_count], lpt, radius, red, green, blue, strength, ground_clip)) {
						_GroundAtX[ground_count] = at.X;
						_GroundAtY[ground_count] = at.Y;
						ground_count++;
					}
				};

				/*
				 * The structure mask for occluding these lights (see Glow_Draw_Occluded). Not needed while
				 * the GPU draws the world: its lights go down before the sprites, so they are covered there.
				 */
				_GroundOcc.clear();
				_GroundOccluders.clear();
				if (!GpuSprite_Skip_Cpu) {
					_GroundOccRect = ground_clip;
					_GroundOccW = (ground_clip.Width + 3) / 4;
					_GroundOccH = (ground_clip.Height + 3) / 4;
					_GroundOcc.assign(size_t(_GroundOccW) * size_t(_GroundOccH), 0);
					for (int bi = 0; bi < Buildings.Count() && _GroundOccluders.size() < 65000; bi++) {
						BuildingClass * b = Buildings[bi];
						if (b == NULL || b->IsInLimbo || !b->IsActive || b->Class == NULL || b->Class->IsInvisibleInGame) continue;
						StructureMask const * mask = Structure_Frame_Mask(static_cast<ShapeSet const *>(b->Get_Image_Data()), b->Shape_Number());
						if (mask == NULL) continue;
						Point2D bp;
						Coord_To_Pixel(b->Render_Coord(), bp);
						bp += Point2D(TacticalRect.X, TacticalRect.Y);
						int const left = bp.X + mask->X;
						int const top = bp.Y + mask->Y;
						if (left >= ground_clip.X + ground_clip.Width || left + mask->Width <= ground_clip.X ||
							top >= ground_clip.Y + ground_clip.Height || top + mask->Height <= ground_clip.Y) {
							continue;
						}
						Coord const corner = b->Render_Coord();
						GroundOccluder occluder = { corner.X + b->Class->Width() * CELL_LEPTON, corner.Y + b->Class->Height() * CELL_LEPTON };
						_GroundOccluders.push_back(occluder);
						unsigned short const id = static_cast<unsigned short>(_GroundOccluders.size());
						int const depth = occluder.X1 + occluder.Y1;

						int const qx0 = std::max(0, (left - ground_clip.X) / 4);
						int const qx1 = std::min(_GroundOccW - 1, (left + mask->Width - ground_clip.X) / 4);
						int const qy0 = std::max(0, (top - ground_clip.Y) / 4);
						int const qy1 = std::min(_GroundOccH - 1, (top + mask->Height - ground_clip.Y) / 4);
						for (int qy = qy0; qy <= qy1; qy++) {
							int const my = ground_clip.Y + qy * 4 + 2 - top;
							if (my < 0 || my >= mask->Height) continue;
							unsigned char const * mrow = &mask->Opaque[size_t(my) * size_t(mask->Width)];
							unsigned short * orow = &_GroundOcc[size_t(qy) * size_t(_GroundOccW)];
							for (int qx = qx0; qx <= qx1; qx++) {
								int const mx = ground_clip.X + qx * 4 + 2 - left;
								if (mx < 0 || mx >= mask->Width || !mrow[mx]) continue;
								unsigned short const cur = orow[qx];
								if (cur == 0 || _GroundOccluders[cur - 1].X1 + _GroundOccluders[cur - 1].Y1 < depth) {
									orow[qx] = id;
								}
							}
						}
					}
				}
''')

# B. structure lamps from the current body frame and the overlay animations.
a = t.index('\t\t\t\t\tif (lamp_night <= 0.0f || std::fabs(ax) < 1.0f || std::fabs(bx) < 1.0f) continue;')
b = t.index('\t\t\t\t/*\n\t\t\t\t * Light tower spotlights.')
new_lamps = r'''					if (lamp_night <= 0.0f || std::fabs(ax) < 1.0f || std::fabs(bx) < 1.0f) continue;

					double const health = b->Get_Health_Ratio();
					bool const yellow = health <= Rule->ConditionYellow;
					bool const red = health <= Rule->ConditionRed;

					Coord const corner = b->Render_Coord();
					float const wl = static_cast<float>(b->Class->Width());		// Foundation, cells along X and Y.
					float const hl = static_cast<float>(b->Class->Height());
					Point2D bpx;
					Coord_To_Pixel(corner, bpx);

					/*
					 * Throws one lamp onto the ground. sx/sy are its screen offset from the building's
					 * Render_Coord pixel. The point on the foundation's front edges (X = wl or Y = hl, in
					 * cells from the north corner) at the lamp's screen column is found, then stepped half a
					 * cell out; the higher the lamp sits above that point, the wider and softer its pool.
					 */
					int lamp_index = 0;
					auto throw_lamp = [&](StructureLamp const & lamp, float sx, float sy, float scale) {
						int const li = lamp_index++;
						if (ground_count >= MAX_GROUND_GLOWS - 64) return;
						if (red && (Cell_Hash(bi, li) & 3u) == 0) return;		// Some lamps of a wrecked building are out.
						float lamp_level = level;
						if (yellow) {
							unsigned int const lamp_hash = Cell_Hash(bi * 16 + li, static_cast<int>(flicker_step));
							lamp_level *= 0.55f + 0.45f * static_cast<float>(lamp_hash & 255u) / 255.0f;
						}
						float cx = wl, cy = 0.0f, out_x = 0.5f, out_y = 0.0f;
						float const y_on_x_edge = (sx - wl * ax) / bx;
						if (y_on_x_edge >= 0.0f && y_on_x_edge <= hl) {
							cy = y_on_x_edge;
						} else {
							cx = std::clamp((sx - hl * bx) / ax, 0.0f, wl);
							cy = hl;
							out_x = 0.0f;
							out_y = 0.5f;
							if (cx >= wl - 0.01f) {
								out_x = 0.35f;
								out_y = 0.35f;
							}
						}
						float const ground_sy = cx * ay + cy * by;
						float const height_px = std::max(0.0f, ground_sy - sy);
						Coord at = corner + Coord(static_cast<int>((cx + out_x) * CELL_LEPTON), static_cast<int>((cy + out_y) * CELL_LEPTON), 0);
						at.Z = Map.Get_Height_GL(at);
						float const reach = std::clamp(150.0f + height_px * 5.0f, 150.0f, 560.0f);
						float const soften = 1.0f - 0.45f * std::clamp(height_px / 80.0f, 0.0f, 1.0f);
						add_glow(at, reach, lamp.Red, lamp.Green, lamp.Blue, 0.30f * scale * lamp.Weight * lamp_night * lamp_level * soften);
					};

					/*
					 * The body's current frame (a damaged frame shows its own lamps, broken ones gone).
					 */
					for (StructureLamp const & lamp : Structure_Lamps(static_cast<ShapeSet const *>(b->Get_Image_Data()), b->Shape_Number(), false)) {
						throw_lamp(lamp, static_cast<float>(lamp.DX), static_cast<float>(lamp.DY), 1.0f);
					}

					/*
					 * The overlay animations (blinking lights, glowing panels): their current frame, so the
					 * light blinks with the art. An overlay is drawn centred half its height above its own
					 * coordinate's pixel, lowered by the type's YDrawOffset.
					 */
					for (int ai = 0; ai < BANIM_COUNT; ai++) {
						AnimClass const * anim = b->Anims[ai];
						if (anim == NULL || anim->IsInvisible || anim->IsInLimbo || anim->Class == NULL) continue;
						ShapeSet const * ashape = static_cast<ShapeSet const *>(anim->Get_Image_Data());
						if (ashape == NULL) continue;
						std::vector<StructureLamp> const & alamps = Structure_Lamps(ashape, anim->Class->Start + anim->Fetch_Stage(), true);
						if (alamps.empty()) continue;
						Point2D apx;
						Coord_To_Pixel(anim->Render_Coord(), apx);
						float const ox = static_cast<float>(apx.X - bpx.X);
						float const oy = static_cast<float>(apx.Y - bpx.Y + anim->Class->YDrawOffset - ashape->Get_Height() / 2);
						for (StructureLamp const & lamp : alamps) {
							throw_lamp(lamp, ox + static_cast<float>(lamp.DX), oy + static_cast<float>(lamp.DY), 0.85f);
						}
					}
				}

'''
t = t[:a] + new_lamps + t[b:]

# C. spotlights: a tighter, more focused pool.
rep('''					add_glow(spot, 660.0f, 1.0f, 0.97f, 0.86f, 0.42f * s);
					add_glow(spot, 300.0f, 1.0f, 0.98f, 0.92f, 0.30f * s);''',
'''					add_glow(spot, 360.0f, 1.0f, 0.97f, 0.88f, 0.40f * s);	// Two near-equal radii stack into a
					add_glow(spot, 290.0f, 1.0f, 0.98f, 0.92f, 0.36f * s);	// flatter, brighter disc with a firmer edge.''')
rep('add_glow(p, 140.0f + 140.0f * _along[k], 1.0f, 0.97f, 0.88f, (0.05f + 0.06f * _along[k]) * (0.4f + 0.6f * night));',
    'add_glow(p, 90.0f + 90.0f * _along[k], 1.0f, 0.97f, 0.88f, (0.03f + 0.04f * _along[k]) * (0.4f + 0.6f * night));')

# D. harvesters keep their lights on while working.
rep('auto light_object = [&](FootClass * obj, VehicleLightDef const * def, bool fallback_to_default, bool infantry) {',
    'auto light_object = [&](FootClass * obj, VehicleLightDef const * def, bool fallback_to_default, bool infantry, bool harvester) {')
rep('''					bool const under_way = obj->Current_Speed() > 0;
					bool const held_up = !under_way && (obj->NavCom != NULL || obj->PrimaryFacing.Is_Rotating());

					LightTrack & track''', '''					bool const under_way = obj->Current_Speed() > 0;
					bool const held_up = !under_way && (obj->NavCom != NULL || obj->PrimaryFacing.Is_Rotating());
					bool const working = harvester && (obj->Mission == MISSION_HARVEST || obj->Mission == MISSION_UNLOAD);	// Harvesting or unloading: lights stay on.

					LightTrack & track''')
rep('''					if (under_way || held_up) {
						track.Active = now;''', '''					if (under_way || held_up || working) {
						track.Active = now;''')
rep('light_object(u, find_def(u->Class, u->Class->Name()), true, false);',
    'light_object(u, find_def(u->Class, u->Class->Name()), true, false, u->Class->IsToHarvest || u->Class->IsToVeinHarvest);')
rep('light_object(inf, find_def(inf->Class, inf->Class->Name()), false, true);',
    'light_object(inf, find_def(inf->Class, inf->Class->Name()), false, true, false);')

# F. CPU draw through the occlusion mask.
rep('''						TacticalGlow const & g = _GroundGlows[gi];
						Glow_Draw(ground_pixels, ground_pitch, ground_clip, g);''', '''						TacticalGlow const & g = _GroundGlows[gi];
						Glow_Draw_Occluded(ground_pixels, ground_pitch, ground_clip, g, _GroundAtX[gi], _GroundAtY[gi]);''')

if '#include "anim.h"' not in t:
    t = t.replace('#include "structlights.h"\n', '#include "structlights.h"\n#include "anim.h"\n#include "animtype.h"\n', 1)
out = t.replace('\n', '\r\n') if crlf else t
open(path, 'wb').write(out.encode('utf-8'))
print('ok')
