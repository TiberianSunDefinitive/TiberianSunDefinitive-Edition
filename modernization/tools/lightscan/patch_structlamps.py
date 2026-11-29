import sys
path = sys.argv[1]
raw = open(path, 'rb').read().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')
a = t.index('\t\t\t\t/*\n\t\t\t\t * Structures: one glow per powered')
b = t.index('\t\t\t\t/*\n\t\t\t\t * Vehicle and infantry lights')
block = r'''				/*
				 * Structures. Two layers, both on the ground around the building and under its art:
				 *  - the rules light source (LightIntensity etc.) as one broad glow, as before;
				 *  - lamps found in the building's own art (windows, lamps, beacons; structlights.cpp), each
				 *    thrown onto the ground at the foundation's front edge below it, wider and softer the
				 *    higher it sits on the building. Lamps are a night feature.
				 * Unpowered, switched off or unbuilt structures are dark. A house short of power dims and
				 * flickers its lights; a damaged structure's lamps flicker and the worst hit go out.
				 */
				float const day_factor = 0.35f + 0.65f * night;
				float const lamp_night = std::clamp((night - 0.05f) / 0.40f, 0.0f, 1.0f);
				unsigned int const flicker_step = static_cast<unsigned int>(Frame) / 3;

				/*
				 * Screen pixels per cell along the world X and Y axes (iso projection), for placing lamps.
				 */
				float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
				{
					Point2D p0, px, py;
					Coord_To_Pixel(Coord(0, 0, 0), p0);
					Coord_To_Pixel(Coord(CELL_LEPTON * 8, 0, 0), px);
					Coord_To_Pixel(Coord(0, CELL_LEPTON * 8, 0), py);
					ax = static_cast<float>(px.X - p0.X) / 8.0f;
					ay = static_cast<float>(px.Y - p0.Y) / 8.0f;
					bx = static_cast<float>(py.X - p0.X) / 8.0f;
					by = static_cast<float>(py.Y - p0.Y) / 8.0f;
				}

				for (int bi = 0; bi < Buildings.Count() && ground_count < 512; bi++) {
					BuildingClass * b = Buildings[bi];
					if (b == NULL || b->IsInLimbo || !b->IsActive || b->Class == NULL) continue;
					if (b->Class->IsInvisibleInGame || b->Class->IsWall || b->BState == BSTATE_CONSTRUCTION) continue;
					if (!b->Is_Powered_On()) continue;

					Coord const center = b->Center_Coord();
					if (Map.Is_Shrouded(center) || Map.Is_Fogged(center)) continue;

					float level = 1.0f;
					if (b->Class->IsPowered && b->Class->Drain > 0 && b->House != NULL) {
						float const power = std::clamp(static_cast<float>(b->House->Power_Fraction()), 0.0f, 1.0f);
						if (power < 1.0f) {
							float const flicker = 0.65f + 0.35f * static_cast<float>(Cell_Hash(bi, static_cast<int>(flicker_step)) & 255u) / 255.0f;
							level = (0.40f + 0.60f * power) * flicker;
						}
					}

					if (b->Class->LightIntensity > 0 && b->LightSource != NULL && b->LightSource->Is_Enabled()) {
						int const tint_max = std::max({b->Class->LightRedTint, b->Class->LightGreenTint, b->Class->LightBlueTint});
						if (tint_max > 0) {
							float const reach = std::clamp(static_cast<float>(b->Class->LightVisibility) * 0.4f, 384.0f, 1400.0f);
							float const bright = std::clamp(static_cast<float>(b->Class->LightIntensity) / 200.0f, 0.0f, 1.0f);
							float const inv = 1.0f / static_cast<float>(tint_max);
							add_glow(center, reach,
								std::max(0, b->Class->LightRedTint) * inv, std::max(0, b->Class->LightGreenTint) * inv, std::max(0, b->Class->LightBlueTint) * inv,
								(0.32f + 0.18f * bright) * day_factor * level);
						}
					}

					if (lamp_night <= 0.0f || std::fabs(ax) < 1.0f || std::fabs(bx) < 1.0f) continue;
					std::vector<StructureLamp> const & lamps = Structure_Lamps(static_cast<ShapeSet const *>(b->Get_Image_Data()));
					if (lamps.empty()) continue;

					double const health = b->Get_Health_Ratio();
					bool const yellow = health <= Rule->ConditionYellow;
					bool const red = health <= Rule->ConditionRed;

					Coord const corner = b->Render_Coord();
					float const wl = static_cast<float>(b->Class->Width());		// Foundation, cells along X and Y.
					float const hl = static_cast<float>(b->Class->Height());

					for (size_t li = 0; li < lamps.size() && ground_count < MAX_GROUND_GLOWS - 64; li++) {
						StructureLamp const & lamp = lamps[li];
						unsigned int const lamp_hash = Cell_Hash(bi * 16 + static_cast<int>(li), static_cast<int>(flicker_step));
						if (red && (Cell_Hash(bi, static_cast<int>(li)) & 3u) == 0) continue;		// Some lamps of a wrecked building are out.
						float lamp_level = level;
						if (yellow) {
							lamp_level *= 0.55f + 0.45f * static_cast<float>(lamp_hash & 255u) / 255.0f;
						}

						/*
						 * Solve for the point on the foundation's front edges (X = wl or Y = hl, in cells from
						 * the north corner) that lies at the lamp's screen column, then step half a cell out.
						 */
						float const sx = static_cast<float>(lamp.DX);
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
						float const height_px = std::max(0.0f, ground_sy - static_cast<float>(lamp.DY));

						Coord at = corner + Coord(static_cast<int>((cx + out_x) * CELL_LEPTON), static_cast<int>((cy + out_y) * CELL_LEPTON), 0);
						at.Z = Map.Get_Height_GL(at);
						float const reach = std::clamp(150.0f + height_px * 5.0f, 150.0f, 560.0f);
						float const soften = 1.0f - 0.45f * std::clamp(height_px / 80.0f, 0.0f, 1.0f);
						add_glow(at, reach, lamp.Red, lamp.Green, lamp.Blue, 0.30f * lamp.Weight * lamp_night * lamp_level * soften);
					}
				}

'''
t = t[:a] + block + t[b:]
t = t.replace('#include "vehiclelights_data.h"\n', '#include "vehiclelights_data.h"\n#include "structlights.h"\n#include "shapeset.h"\n#include "rules.h"\n', 1)
old = 'if (Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD && ground_clip.Is_Valid() && composite->Bytes_Per_Pixel() == 2) {'
assert t.count(old) == 1
t = t.replace(old, 'if (Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD && !GpuSprite_Skip_Cpu && ground_clip.Is_Valid() && composite->Bytes_Per_Pixel() == 2) {', 1)
out = t.replace('\n', '\r\n') if crlf else t
open(path, 'wb').write(out.encode('utf-8'))
print('ok')
