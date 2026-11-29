import sys
path = sys.argv[1]
raw = open(path, 'rb').read().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')

# 1. remove the old full-frame GPU light block
a = t.index('\t\t/*\n\t\t * Structure light glows, drawn by the GPU at present time')
endmark = '\t\t\tVideo_Set_Light_Overlay(_StructureLights, light_count, 0, 0);\n\t\t}\n\n'
b = t.index(endmark, a) + len(endmark)
t = t[:a] + t[b:]

# 2. includes
inc_old = '#include "ion.h"\n#include "unit.h"\n'
assert inc_old in t
t = t.replace(inc_old, '#include "ion.h"\n#include "unit.h"\n#include "vehiclelights_data.h"\n#include <unordered_map>\n', 1)

# 3. insert the ground lighting before the ground marks / objects
anchor = '\t\tGroundMarkSystem::Render_Ground_Marks(TacticalRect);\n'
assert t.count(anchor) == 1
block = r'''		/*
		 * Ground lighting, render-only: soft glows from powered structures and from vehicle head and
		 * taillights. They are blended into the composite here, after the terrain and before any object
		 * is drawn, so structures and vehicles (voxels included) always stand above the light. Strongest
		 * at night. Vehicle lights follow each model's own size (vehiclelights_data.h, generated from the
		 * body voxel bounds). Lights in shroud or fog and cloaked vehicles are never shown.
		 */
		{
			static const int MAX_GROUND_GLOWS = 1024;
			static TacticalGlow _GroundGlows[MAX_GROUND_GLOWS];
			static std::unordered_map<UnitTypeClass const *, VehicleLightDef const *> _VehicleLightCache;
			static VehicleLightDef const _DefaultVehicleLight = { "", 110, 55, 110, 55, 70, 300, 280, 560, 420, 1.0f, 0 };

			int ground_count = 0;
			Rect const ground_clip = Intersect(TacticalRect, composite->Get_Rect());
			if (Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD && ground_clip.Is_Valid() && composite->Bytes_Per_Pixel() == 2) {
				float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
				if (!_GlowFalloffReady) {
					Glow_Build_Falloff();
				}

				auto add_glow = [&](Coord const & at, float reach, float red, float green, float blue, float strength) {
					if (ground_count >= MAX_GROUND_GLOWS || strength < 0.02f) {
						return;
					}
					Point2D lpt;
					if (!Coord_To_Pixel(at, lpt)) {
						return;
					}
					lpt += Point2D(TacticalRect.X, TacticalRect.Y);
					int const radius = static_cast<int>(reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 0.5f);
					if (Glow_Make(_GroundGlows[ground_count], lpt, radius, red, green, blue, strength, ground_clip)) {
						ground_count++;
					}
				};

				/*
				 * Structures: one glow per powered, brightening light source; dimmed and flickering while the
				 * house runs short of power.
				 */
				float const day_factor = 0.35f + 0.65f * night;
				unsigned int const flicker_step = static_cast<unsigned int>(Frame) / 3;
				for (int bi = 0; bi < Buildings.Count() && ground_count < 256; bi++) {
					BuildingClass * b = Buildings[bi];
					if (b == NULL || b->IsInLimbo || !b->IsActive || b->Class == NULL) continue;
					if (b->Class->LightIntensity <= 0 || b->LightSource == NULL || !b->LightSource->Is_Enabled()) continue;

					int const tint_max = std::max({b->Class->LightRedTint, b->Class->LightGreenTint, b->Class->LightBlueTint});
					if (tint_max <= 0) continue;

					Coord const center = b->Center_Coord();
					if (Map.Is_Shrouded(center) || Map.Is_Fogged(center)) continue;

					float power = 1.0f;
					if (b->House != NULL) {
						power = std::clamp(static_cast<float>(b->House->Power_Fraction()), 0.0f, 1.0f);
					}
					float level = 1.0f;
					if (power < 1.0f) {
						float const flicker = 0.65f + 0.35f * static_cast<float>(Cell_Hash(bi, static_cast<int>(flicker_step)) & 255u) / 255.0f;
						level = (0.40f + 0.60f * power) * flicker;
					}

					float const reach = std::clamp(static_cast<float>(b->Class->LightVisibility) * 0.4f, 384.0f, 1400.0f);
					float const bright = std::clamp(static_cast<float>(b->Class->LightIntensity) / 200.0f, 0.0f, 1.0f);
					float const inv = 1.0f / static_cast<float>(tint_max);
					add_glow(center, reach,
						std::max(0, b->Class->LightRedTint) * inv, std::max(0, b->Class->LightGreenTint) * inv, std::max(0, b->Class->LightBlueTint) * inv,
						(0.32f + 0.18f * bright) * day_factor * level);
				}

				/*
				 * Vehicles: headlights are a warm pair with two soft pools ahead, taillights a red pair; a
				 * vehicle under way has them fully on, a parked one only dim parking lights, and one held up
				 * (waiting on a move order, or turning on the spot) shows bright brake lights.
				 */
				float const head_level = std::clamp((night - 0.20f) / 0.35f, 0.0f, 1.0f);
				float const tail_level = std::clamp((night - 0.10f) / 0.35f, 0.0f, 1.0f);
				if (head_level > 0.0f || tail_level > 0.0f) {
					for (int ui = 0; ui < Units.Count() && ground_count < MAX_GROUND_GLOWS - 8; ui++) {
						UnitClass * u = Units[ui];
						if (u == NULL || u->IsInLimbo || !u->IsActive || u->Class == NULL) continue;
						if (u->Cloak == CLOAKED || u->Visual_Character() == VISUAL_HIDDEN) continue;

						Coord const center = u->Center_Coord();
						if (Map.Is_Shrouded(center) || Map.Is_Fogged(center)) continue;

						VehicleLightDef const * def = NULL;
						auto cached = _VehicleLightCache.find(u->Class);
						if (cached != _VehicleLightCache.end()) {
							def = cached->second;
						} else {
							def = &_DefaultVehicleLight;
							for (size_t di = 0; di < sizeof(VehicleLightDefs) / sizeof(VehicleLightDefs[0]); di++) {
								if (stricmp(VehicleLightDefs[di].Name, u->Class->Name()) == 0) {
									def = &VehicleLightDefs[di];
									break;
								}
							}
							_VehicleLightCache[u->Class] = def;
						}
						if ((def->Flags & VLF_NONE) != 0) continue;

						bool const under_way = u->Current_Speed() > 0;
						bool const held_up = !under_way && (u->NavCom != NULL || u->PrimaryFacing.Is_Rotating());

						DirType const forward = u->PrimaryFacing.Current();
						DirType const left = forward.Left_90();
						DirType const right = forward.Right_90();
						DirType const back = forward.Right_180();

						if (head_level > 0.0f && (def->Flags & VLF_NO_HEAD) == 0) {
							float const on = (under_way || held_up) ? 1.0f : 0.22f;
							float const s = head_level * on * def->Strength;
							Coord const nose = Move_Coord(center, forward, def->HeadFwd);
							float const dot = static_cast<float>(def->DotReach);
							if ((def->Flags & VLF_ONE_HEAD) != 0) {
								add_glow(nose, dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
							} else {
								add_glow(Move_Coord(nose, left, def->HeadHalf), dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
								add_glow(Move_Coord(nose, right, def->HeadHalf), dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
							}
							if (on >= 1.0f) {
								add_glow(Move_Coord(center, forward, def->Pool1Dist), static_cast<float>(def->Pool1Reach), 1.0f, 0.90f, 0.62f, 0.22f * s);
								add_glow(Move_Coord(center, forward, def->Pool2Dist), static_cast<float>(def->Pool2Reach), 1.0f, 0.88f, 0.58f, 0.13f * s);
							}
						}

						if (tail_level > 0.0f && (def->Flags & VLF_NO_TAIL) == 0) {
							float const on = held_up ? 1.0f : (under_way ? 0.50f : 0.20f);
							float const s = tail_level * on * def->Strength;
							Coord const rear = Move_Coord(center, back, def->TailBack);
							float const dot = static_cast<float>(def->DotReach) * 0.9f;
							if ((def->Flags & VLF_ONE_TAIL) != 0) {
								add_glow(rear, dot, 1.0f, 0.07f, 0.04f, 0.65f * s);
							} else {
								add_glow(Move_Coord(rear, left, def->TailHalf), dot, 1.0f, 0.07f, 0.04f, 0.65f * s);
								add_glow(Move_Coord(rear, right, def->TailHalf), dot, 1.0f, 0.07f, 0.04f, 0.65f * s);
							}
						}
					}
				}
			}

			if (ground_count > 0) {
				unsigned short * ground_pixels = NULL;
				{
					CompositeDirtyKnownLockScope known_lock;
					ground_pixels = static_cast<unsigned short *>(composite->Lock());
				}
				if (ground_pixels != NULL) {
					int const ground_pitch = composite->Stride();
					for (int gi = ground_count - 1; gi >= 0; gi--) {
						TacticalGlow const & g = _GroundGlows[gi];
						Glow_Draw(ground_pixels, ground_pitch, ground_clip, g);
						CompositeDirty_Mark_Surface(composite, Intersect(ground_clip, Rect(g.X - g.Radius - 1, g.Y - g.Radius - 1, g.Radius * 2 + 3, g.Radius * 2 + 3)));
					}
					composite->Unlock();
				}
			}
		}

'''
t = t.replace(anchor, block + anchor, 1)
out = t.replace('\n', '\r\n') if crlf else t
open(path, 'wb').write(out.encode('utf-8'))
print('patched; crlf =', crlf)
