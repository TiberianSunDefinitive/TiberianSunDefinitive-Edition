import sys
path = sys.argv[1]
raw = open(path, 'rb').read().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')
start = t.index('\t\t\t\t/*\n\t\t\t\t * Vehicles: headlights are a warm pair')
end = t.index('\t\t\tif (ground_count > 0) {', start)
# back up to the closing brace of the "if (Modern HD ...)" block: keep the two closing lines before the anchor
tail_keep = '\t\t\t}\n\n'
seg = t[start:end]
assert seg.endswith(tail_keep), repr(seg[-40:])
block = r'''				/*
				 * Vehicle and infantry lights (vehiclelights_data.h). Headlights throw two soft pools ahead,
				 * taillights are a red pair; mechs carry one headlamp, light infantry a small helmet lamp.
				 * Full beams while under way or held up, then a few seconds' grace after stopping before they
				 * drop to dim parking lights, so a vehicle pausing between moves does not blink its lights.
				 * Held-up vehicles show bright brake lights.
				 *
				 * The beam follows the ground: it is marched forward from the lamp (a little above the body)
				 * and slopes down to meet level ground at the far pool. Rising ground (a ramp or cliff face)
				 * stops it where it strikes, gathering the light there; past a drop it carries on to fall on
				 * the lower ground, fainter with the extra distance. Pools are placed at the ground height
				 * where they land, so they sit on the terrain as drawn.
				 */
				float const head_level = std::clamp((night - 0.20f) / 0.35f, 0.0f, 1.0f);
				float const tail_level = std::clamp((night - 0.10f) / 0.35f, 0.0f, 1.0f);
				static std::unordered_map<void const *, long> _LightActiveFrame;
				static long _LightPruneFrame = 0;
				static const long LIGHT_GRACE = TICKS_PER_SECOND * 4;		// Full beams kept this long after stopping.
				static const long LIGHT_FADE = TICKS_PER_SECOND;			// ... then eased down to parking lights.
				long const now = static_cast<long>(Frame);
				if (now - _LightPruneFrame > TICKS_PER_SECOND * 30 || now < _LightPruneFrame || _LightActiveFrame.size() > 4096) {
					for (auto it = _LightActiveFrame.begin(); it != _LightActiveFrame.end(); ) {
						it = (now - it->second > LIGHT_GRACE + LIGHT_FADE || now < it->second) ? _LightActiveFrame.erase(it) : std::next(it);
					}
					_LightPruneFrame = now;
				}

				auto find_def = [&](void const * type_key, char const * name) -> VehicleLightDef const * {
					auto cached = _VehicleLightCache.find(type_key);
					if (cached != _VehicleLightCache.end()) {
						return cached->second;
					}
					VehicleLightDef const * found = NULL;
					for (size_t di = 0; di < sizeof(VehicleLightDefs) / sizeof(VehicleLightDefs[0]); di++) {
						if (_stricmp(VehicleLightDefs[di].Name, name) == 0) {
							found = &VehicleLightDefs[di];
							break;
						}
					}
					_VehicleLightCache[type_key] = found;
					return found;
				};

				auto light_object = [&](FootClass * obj, VehicleLightDef const * def, bool fallback_to_default, bool infantry) {
					if (def == NULL) {
						if (!fallback_to_default) return;
						def = &_DefaultVehicleLight;
					}
					if ((def->Flags & VLF_NONE) != 0) return;

					Coord const center = obj->Center_Coord();
					if (Map.Is_Shrouded(center) || Map.Is_Fogged(center)) return;

					bool const under_way = obj->Current_Speed() > 0;
					bool const held_up = !under_way && (obj->NavCom != NULL || obj->PrimaryFacing.Is_Rotating());

					/*
					 * Beam level: 1 while active, held for the grace period after, then eased to 0 (parking).
					 */
					float beam = 0.0f;
					if (under_way || held_up) {
						_LightActiveFrame[obj] = now;
						beam = 1.0f;
					} else {
						auto seen = _LightActiveFrame.find(obj);
						if (seen != _LightActiveFrame.end()) {
							long const idle = now - seen->second;
							if (idle >= 0 && idle < LIGHT_GRACE) {
								beam = 1.0f;
							} else if (idle >= 0 && idle < LIGHT_GRACE + LIGHT_FADE) {
								beam = 1.0f - static_cast<float>(idle - LIGHT_GRACE) / static_cast<float>(LIGHT_FADE);
							}
						}
					}

					DirType const forward = obj->PrimaryFacing.Current();
					DirType const left = forward.Left_90();
					DirType const right = forward.Right_90();
					DirType const back = forward.Right_180();

					if (head_level > 0.0f && (def->Flags & VLF_NO_HEAD) == 0) {
						float const on = 0.22f + 0.78f * beam;
						float const s = head_level * on * def->Strength;
						Coord const nose = Move_Coord(center, forward, def->HeadFwd);
						float const dot = static_cast<float>(def->DotReach);
						if ((def->Flags & VLF_ONE_HEAD) != 0) {
							add_glow(nose, dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
						} else {
							add_glow(Move_Coord(nose, left, def->HeadHalf), dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
							add_glow(Move_Coord(nose, right, def->HeadHalf), dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
						}

						if (beam > 0.0f && def->Pool1Reach > 0) {
							/*
							 * March the beam over the ground in quarter-cell steps.
							 */
							int const ground0 = Map.Get_Height_GL(center);
							int const lamp_z = ground0 + (infantry ? 70 : 90);
							int const far_dist = def->Pool2Reach > 0 ? def->Pool2Dist : def->Pool1Dist;
							float const slope = static_cast<float>(lamp_z - ground0) / static_cast<float>(std::max(1, far_dist));
							int const max_dist = far_dist + (far_dist / 2);
							int const step = CELL_LEPTON / 4;
							int hit_dist = -1;
							int hit_z = ground0;
							int last_z = ground0;
							for (int d = def->HeadFwd + step; d <= max_dist; d += step) {
								Coord const p = Move_Coord(center, forward, d);
								int const gz = Map.Get_Height_GL(p);
								last_z = gz;
								float const beam_z = static_cast<float>(lamp_z) - slope * static_cast<float>(d);
								if (static_cast<float>(gz) >= beam_z) {
									hit_dist = d;
									hit_z = gz;
									break;
								}
							}

							float const sb = s * beam;
							auto pool_at = [&](int dist, float reach, float str) {
								Coord p = Move_Coord(center, forward, dist);
								p.Z = Map.Get_Height_GL(p);
								add_glow(p, reach, 1.0f, 0.90f, 0.62f, str);
							};

							if (hit_dist >= 0 && hit_dist < def->Pool1Dist) {
								/*
								 * Struck rising ground before the near pool: one tight, brighter splash on the face.
								 */
								Coord p = Move_Coord(center, forward, hit_dist);
								p.Z = hit_z;
								add_glow(p, static_cast<float>(def->Pool1Reach) * 0.65f, 1.0f, 0.90f, 0.62f, 0.32f * sb);
							} else {
								pool_at(def->Pool1Dist, static_cast<float>(def->Pool1Reach), 0.22f * sb);
								if (def->Pool2Reach > 0) {
									if (hit_dist >= 0 && hit_dist < def->Pool2Dist) {
										Coord p = Move_Coord(center, forward, hit_dist);
										p.Z = hit_z;
										add_glow(p, static_cast<float>(def->Pool2Reach) * 0.7f, 1.0f, 0.88f, 0.58f, 0.18f * sb);
									} else if (hit_dist >= 0) {
										pool_at(def->Pool2Dist, static_cast<float>(def->Pool2Reach), 0.13f * sb);
									} else {
										/*
										 * No ground met (a drop ahead): the light lands further out on the low ground, fainter.
										 */
										float const fall = std::clamp(static_cast<float>(ground0 - last_z) / 416.0f, 0.0f, 1.0f);
										Coord p = Move_Coord(center, forward, max_dist);
										p.Z = last_z;
										add_glow(p, static_cast<float>(def->Pool2Reach) * (1.0f + 0.3f * fall), 1.0f, 0.88f, 0.58f, 0.13f * sb * (1.0f - 0.5f * fall));
									}
								}
							}
						}
					}

					if (tail_level > 0.0f && (def->Flags & VLF_NO_TAIL) == 0) {
						float const on = held_up ? 1.0f : (0.20f + 0.30f * beam);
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
				};

				if (head_level > 0.0f || tail_level > 0.0f) {
					for (int ui = 0; ui < Units.Count() && ground_count < MAX_GROUND_GLOWS - 8; ui++) {
						UnitClass * u = Units[ui];
						if (u == NULL || u->IsInLimbo || !u->IsActive || u->Class == NULL) continue;
						if (u->Cloak == CLOAKED || u->Visual_Character() == VISUAL_HIDDEN) continue;
						light_object(u, find_def(u->Class, u->Class->Name()), true, false);
					}
					for (int ii = 0; ii < Infantry.Count() && ground_count < MAX_GROUND_GLOWS - 4; ii++) {
						InfantryClass * inf = Infantry[ii];
						if (inf == NULL || inf->IsInLimbo || !inf->IsActive || inf->Class == NULL) continue;
						if (inf->Cloak == CLOAKED || inf->Visual_Character() == VISUAL_HIDDEN) continue;
						light_object(inf, find_def(inf->Class, inf->Class->Name()), false, true);
					}
				}
''' + tail_keep
t = t[:start] + block + t[end:]
t = t.replace('static std::unordered_map<UnitTypeClass const *, VehicleLightDef const *> _VehicleLightCache;',
              'static std::unordered_map<void const *, VehicleLightDef const *> _VehicleLightCache;', 1)
t = t.replace('#include "unittype.h"\n', '#include "unittype.h"\n#include "infantry.h"\n#include "infantrytype.h"\n', 1)
out = t.replace('\n', '\r\n') if crlf else t
open(path, 'wb').write(out.encode('utf-8'))
print('ok')
