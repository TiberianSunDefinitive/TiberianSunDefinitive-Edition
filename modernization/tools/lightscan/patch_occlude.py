import sys
path = sys.argv[1]
raw = open(path, 'rb').read().decode('utf-8')
crlf = '\r\n' in raw
t = raw.replace('\r\n', '\n')

# 1. add_unit_glow: no light into fog/shroud or onto a visible structure's footprint.
old = '''				auto add_unit_glow = [&](Coord const & at, bool on_bridge, float reach, float red, float green, float blue, float strength) {
					if (!on_bridge && Map[at].IsUnderBridge && !Map[at].IsBridgeDamaged) {
						return;
					}'''
new = '''				/*
				 * A structure the player can see stands in the way of a unit's light: a beam stops at it,
				 * and no unit light lands on its footprint (the building art would hide it anyway, and the
				 * glow would bleed out round its edges). Light never lands in fog or shroud, so it cannot
				 * outline anything hidden there.
				 */
				auto blocks_light = [&](Coord const & p) -> bool {
					BuildingClass const * occupier = Map[p].Cell_Building();
					return(occupier != NULL && !occupier->IsInLimbo && !occupier->Class->IsInvisibleInGame && !Map.Is_Fogged(p) && !Map.Is_Shrouded(p));
				};

				auto add_unit_glow = [&](Coord const & at, bool on_bridge, float reach, float red, float green, float blue, float strength) {
					if (!on_bridge && Map[at].IsUnderBridge && !Map[at].IsBridgeDamaged) {
						return;
					}
					if (Map.Is_Shrouded(at) || Map.Is_Fogged(at) || blocks_light(at)) {
						return;
					}'''
assert old in t; t = t.replace(old, new, 1)

# 2. beam march stops at a structure, just short of it.
old = '''								int const gz = light_ground_z(Move_Coord(center, forward, d), on_bridge);
								last_z = gz;'''
new = '''								Coord const sample = Move_Coord(center, forward, d);
								int const gz = light_ground_z(sample, on_bridge);
								last_z = gz;
								if (!on_bridge && blocks_light(sample)) {
									hit_dist = static_cast<float>(std::max(def->HeadFwd, d - step));
									hit_z = static_cast<float>(prev_z);
									break;
								}'''
assert old in t; t = t.replace(old, new, 1)

# 3. light tower spotlights, before the vehicle and infantry block.
anchor = '\t\t\t\t/*\n\t\t\t\t * Vehicle and infantry lights (vehiclelights_data.h).'
block = r'''				/*
				 * Light tower spotlights. The pool on the ground is drawn here as a soft glow (the 1999 fixed
				 * box ring is left to the classic mode, see BuildingLightClass::Draw_It), with a faint wash
				 * along the ground under the beam. The beam's edge lines are still drawn by the light itself.
				 * Visible by day, stronger at night; dark when the tower is unpowered or hidden in fog.
				 */
				for (int li = 0; li < BuildingLights.Count() && ground_count < MAX_GROUND_GLOWS - 8; li++) {
					BuildingLightClass const * bl = BuildingLights[li];
					if (bl == NULL || bl->Behavior == 0 || bl->Owner == NULL || bl->Owner->RTTI != RTTI_BUILDING) continue;
					BuildingClass const * tower = static_cast<BuildingClass const *>(bl->Owner);
					if (!tower->IsActive || tower->IsInLimbo || !tower->Is_Powered_On() || tower->IsFogged) continue;

					Coord spot = bl->Get_Coord();
					if (Map.Is_Shrouded(spot) || Map.Is_Fogged(spot)) continue;
					spot.Z = Map.Get_Height_GL(spot);

					float const s = 0.55f + 0.35f * night;
					add_glow(spot, 660.0f, 1.0f, 0.97f, 0.86f, 0.42f * s);
					add_glow(spot, 300.0f, 1.0f, 0.98f, 0.92f, 0.30f * s);

					Coord const base = tower->Center_Coord();
					static float const _along[3] = { 0.35f, 0.58f, 0.80f };
					for (int k = 0; k < 3; k++) {
						Coord p(base.X + static_cast<int>((spot.X - base.X) * _along[k]), base.Y + static_cast<int>((spot.Y - base.Y) * _along[k]), 0);
						if (Map.Is_Shrouded(p) || Map.Is_Fogged(p)) continue;
						p.Z = Map.Get_Height_GL(p);
						add_glow(p, 140.0f + 140.0f * _along[k], 1.0f, 0.97f, 0.88f, (0.05f + 0.06f * _along[k]) * (0.4f + 0.6f * night));
					}
				}

'''
assert t.count(anchor) == 1
t = t.replace(anchor, block + anchor, 1)
if '#include "blight.h"' not in t:
    t = t.replace('#include "structlights.h"\n', '#include "structlights.h"\n#include "blight.h"\n', 1)
out = t.replace('\n', '\r\n') if crlf else t
open(path, 'wb').write(out.encode('utf-8'))

# blight.cpp: classic-only box ring in Modern HD (unless the GPU world view is drawing the world).
bp = path.replace('tactical.cpp', 'blight.cpp')
braw = open(bp, 'rb').read().decode('utf-8')
bcr = '\r\n' in braw
b = braw.replace('\r\n', '\n')
old = '''	spotlight->Draw_It();
	delete spotlight;'''
new = '''	/*
	 * In Modern HD the pool is a soft glow drawn with the other ground lights (tactical.cpp); the
	 * 1999 box ring stays for the classic mode, and while the GPU world view skips the CPU lights.
	 */
	if (Backend_Get_Visual_Mode() != VISUAL_MODE_MODERN_HD || GpuSprite_Skip_Cpu) {
		spotlight->Draw_It();
	}
	delete spotlight;'''
assert old in b; b = b.replace(old, new, 1)
b = b.replace('#include "gpupost.h"\n', '#include "gpupost.h"\n#include "gpusprite.h"\n#include "bgfxbackend.h"\n', 1)
open(bp, 'wb').write((b.replace('\n', '\r\n') if bcr else b).encode('utf-8'))
print('ok')
