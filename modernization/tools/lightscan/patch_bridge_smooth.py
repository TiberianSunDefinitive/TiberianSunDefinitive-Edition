import sys
path = sys.argv[1]
raw = open(path, 'rb').read().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')
a = t.index('\t\t\t\tstatic std::unordered_map<void const *, long> _LightActiveFrame;')
b = t.index('\t\t\t\tif (head_level > 0.0f || tail_level > 0.0f) {\n\t\t\t\t\tfor (int ui')
block = r'''				/*
				 * Per object render state: when its beams were last needed, and the smoothed placement of its
				 * two headlight pools, which glide toward where the beam lands rather than stepping with it.
				 */
				struct LightTrack {
					long Active = -1000000;
					long Seen = 0;
					bool Init = false;
					float X[2] = { 0, 0 }, Y[2] = { 0, 0 }, Z[2] = { 0, 0 };
					float Reach[2] = { 0, 0 }, Str[2] = { 0, 0 };
				};
				static std::unordered_map<void const *, LightTrack> _LightTracks;
				static long _LightPruneFrame = 0;
				static const long LIGHT_GRACE = TICKS_PER_SECOND * 4;		// Full beams kept this long after stopping.
				static const long LIGHT_FADE = TICKS_PER_SECOND;			// ... then eased down to parking lights.
				static const float POOL_EASE = 0.18f;						// Fraction of the way to the target per drawn frame.
				long const now = static_cast<long>(Frame);
				if (now - _LightPruneFrame > TICKS_PER_SECOND * 30 || now < _LightPruneFrame || _LightTracks.size() > 4096) {
					for (auto it = _LightTracks.begin(); it != _LightTracks.end(); ) {
						it = (now - it->second.Seen > TICKS_PER_SECOND * 10 || now < it->second.Seen) ? _LightTracks.erase(it) : std::next(it);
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

				/*
				 * Ground (or deck) height the light meets at a point. A unit on a bridge lights the deck, so
				 * cells under the deck read at deck height for it.
				 */
				auto light_ground_z = [&](Coord const & p, bool on_bridge) -> int {
					int z = Map.Get_Height_GL(p);
					if (on_bridge && Map[p].IsUnderBridge && !Map[p].IsBridgeDamaged) {
						z += BRIDGE_LEPTON_HEIGHT;
					}
					return z;
				};

				/*
				 * A unit below a bridge cannot light anything the deck covers: the deck is part of the terrain
				 * drawn before these glows, so the glow would land on top of it.
				 */
				auto add_unit_glow = [&](Coord const & at, bool on_bridge, float reach, float red, float green, float blue, float strength) {
					if (!on_bridge && Map[at].IsUnderBridge && !Map[at].IsBridgeDamaged) {
						return;
					}
					add_glow(at, reach, red, green, blue, strength);
				};

				auto light_object = [&](FootClass * obj, VehicleLightDef const * def, bool fallback_to_default, bool infantry) {
					if (def == NULL) {
						if (!fallback_to_default) return;
						def = &_DefaultVehicleLight;
					}
					if ((def->Flags & VLF_NONE) != 0) return;

					Coord const center = obj->Center_Coord();
					if (Map.Is_Shrouded(center) || Map.Is_Fogged(center)) return;

					bool const on_bridge = obj->IsOnBridge;
					bool const under_way = obj->Current_Speed() > 0;
					bool const held_up = !under_way && (obj->NavCom != NULL || obj->PrimaryFacing.Is_Rotating());

					LightTrack & track = _LightTracks[obj];
					track.Seen = now;

					/*
					 * Beam level: 1 while active, held for the grace period after, then eased to 0 (parking).
					 */
					float beam = 0.0f;
					if (under_way || held_up) {
						track.Active = now;
						beam = 1.0f;
					} else {
						long const idle = now - track.Active;
						if (idle >= 0 && idle < LIGHT_GRACE) {
							beam = 1.0f;
						} else if (idle >= 0 && idle < LIGHT_GRACE + LIGHT_FADE) {
							beam = 1.0f - static_cast<float>(idle - LIGHT_GRACE) / static_cast<float>(LIGHT_FADE);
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
							add_unit_glow(nose, on_bridge, dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
						} else {
							add_unit_glow(Move_Coord(nose, left, def->HeadHalf), on_bridge, dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
							add_unit_glow(Move_Coord(nose, right, def->HeadHalf), on_bridge, dot, 1.0f, 0.93f, 0.72f, 0.60f * s);
						}

						/*
						 * Where the two pools should be this frame (slot 0 near, slot 1 far).
						 */
						float tx[2] = { 0, 0 }, ty[2] = { 0, 0 }, tz[2] = { 0, 0 }, tr[2] = { 0, 0 }, ts[2] = { 0, 0 };
						if (def->Pool1Reach > 0) {
							int const ground0 = light_ground_z(center, on_bridge);
							int const lamp_z = ground0 + (infantry ? 70 : 90);
							int const far_dist = def->Pool2Reach > 0 ? def->Pool2Dist : def->Pool1Dist;
							float const slope = static_cast<float>(lamp_z - ground0) / static_cast<float>(std::max(1, far_dist));
							int const max_dist = far_dist + (far_dist / 2);
							int const step = CELL_LEPTON / 8;

							/*
							 * March the beam over the ground. The strike point is interpolated between the last
							 * sample above ground and the first at or below it, so it moves smoothly.
							 */
							float hit_dist = -1.0f;
							float hit_z = static_cast<float>(ground0);
							int last_z = ground0;
							float prev_gap = static_cast<float>(lamp_z - ground0);
							int prev_z = ground0;
							int d = def->HeadFwd;
							for (d = def->HeadFwd + step; d <= max_dist; d += step) {
								int const gz = light_ground_z(Move_Coord(center, forward, d), on_bridge);
								last_z = gz;
								float const gap = (static_cast<float>(lamp_z) - slope * static_cast<float>(d)) - static_cast<float>(gz);
								if (gap <= 0.0f) {
									float const f = prev_gap / std::max(0.001f, prev_gap - gap);
									hit_dist = static_cast<float>(d - step) + f * static_cast<float>(step);
									hit_z = static_cast<float>(prev_z) + f * static_cast<float>(gz - prev_z);
									break;
								}
								prev_gap = gap;
								prev_z = gz;
							}

							auto set_slot = [&](int slot, float dist, float z, float reach, float str) {
								Coord const p = Move_Coord(center, forward, static_cast<int>(dist + 0.5f));
								tx[slot] = static_cast<float>(p.X);
								ty[slot] = static_cast<float>(p.Y);
								tz[slot] = z;
								tr[slot] = reach;
								ts[slot] = str;
							};
							auto ground_at = [&](float dist) -> float {
								return static_cast<float>(light_ground_z(Move_Coord(center, forward, static_cast<int>(dist + 0.5f)), on_bridge));
							};

							float const p1 = static_cast<float>(def->Pool1Dist);
							float const p2 = static_cast<float>(def->Pool2Dist);
							if (hit_dist >= 0.0f && hit_dist < p1) {
								/*
								 * Struck rising ground before the near pool: one tight, brighter splash on the face.
								 */
								set_slot(0, hit_dist, hit_z, static_cast<float>(def->Pool1Reach) * 0.65f, 0.32f);
							} else {
								set_slot(0, p1, ground_at(p1), static_cast<float>(def->Pool1Reach), 0.22f);
								if (def->Pool2Reach > 0) {
									if (hit_dist >= 0.0f && hit_dist < p2) {
										set_slot(1, hit_dist, hit_z, static_cast<float>(def->Pool2Reach) * 0.7f, 0.18f);
									} else if (hit_dist >= 0.0f) {
										set_slot(1, p2, ground_at(p2), static_cast<float>(def->Pool2Reach), 0.13f);
									} else {
										/*
										 * No ground met (a drop ahead): the light lands further out on the low ground, fainter.
										 */
										float const fall = std::clamp(static_cast<float>(ground0 - last_z) / 416.0f, 0.0f, 1.0f);
										set_slot(1, static_cast<float>(max_dist), static_cast<float>(last_z),
											static_cast<float>(def->Pool2Reach) * (1.0f + 0.3f * fall), 0.13f * (1.0f - 0.5f * fall));
									}
								}
							}
						}

						/*
						 * Ease each pool toward its target. A pool appearing from nothing takes its place at once
						 * (only its strength fades in); a jump of more than two cells (a teleport, a new unit at a
						 * recycled address) snaps.
						 */
						for (int slot = 0; slot < 2; slot++) {
							float const dx = tx[slot] - track.X[slot];
							float const dy = ty[slot] - track.Y[slot];
							bool const snap = !track.Init || track.Str[slot] < 0.005f || (dx * dx + dy * dy) > static_cast<float>(CELL_LEPTON * CELL_LEPTON * 4);
							float const k = snap ? 1.0f : POOL_EASE;
							if (ts[slot] > 0.0f || !snap) {
								track.X[slot] += (tx[slot] - track.X[slot]) * (ts[slot] > 0.0f ? k : 0.0f);
								track.Y[slot] += (ty[slot] - track.Y[slot]) * (ts[slot] > 0.0f ? k : 0.0f);
								track.Z[slot] += (tz[slot] - track.Z[slot]) * (ts[slot] > 0.0f ? k : 0.0f);
								track.Reach[slot] += (tr[slot] - track.Reach[slot]) * (ts[slot] > 0.0f ? k : 0.0f);
							}
							float const want = ts[slot] * beam;
							track.Str[slot] += (want - track.Str[slot]) * POOL_EASE;
							if (snap && want > 0.0f && track.Str[slot] < 0.005f) {
								track.Str[slot] = want * POOL_EASE;
							}

							if (track.Str[slot] > 0.005f) {
								Coord p(static_cast<int>(track.X[slot] + 0.5f), static_cast<int>(track.Y[slot] + 0.5f), static_cast<int>(track.Z[slot] + 0.5f));
								add_unit_glow(p, on_bridge, track.Reach[slot], 1.0f, slot == 0 ? 0.90f : 0.88f, slot == 0 ? 0.62f : 0.58f, track.Str[slot] * s);
							}
						}
						track.Init = true;
					}

					if (tail_level > 0.0f && (def->Flags & VLF_NO_TAIL) == 0) {
						float const on = held_up ? 1.0f : (0.20f + 0.30f * beam);
						float const s = tail_level * on * def->Strength;
						Coord const rear = Move_Coord(center, back, def->TailBack);
						float const dot = static_cast<float>(def->DotReach) * 0.9f;
						if ((def->Flags & VLF_ONE_TAIL) != 0) {
							add_unit_glow(rear, on_bridge, dot, 1.0f, 0.07f, 0.04f, 0.65f * s);
						} else {
							add_unit_glow(Move_Coord(rear, left, def->TailHalf), on_bridge, dot, 1.0f, 0.07f, 0.04f, 0.65f * s);
							add_unit_glow(Move_Coord(rear, right, def->TailHalf), on_bridge, dot, 1.0f, 0.07f, 0.04f, 0.65f * s);
						}
					}
				};

'''
t = t[:a] + block + t[b:]
out = t.replace('\n', '\r\n') if crlf else t
open(path, 'wb').write(out.encode('utf-8'))
print('ok')
