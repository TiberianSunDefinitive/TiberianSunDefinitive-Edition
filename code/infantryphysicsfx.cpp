/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "infantryphysicsfx.h"

#include "_convert.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "anim.h"
#include "badlandsfloodruntime.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "creature3d.h"
#include "damagefx.h"
#include "draw.h"
#include "droppod.h"
#include "edgescenery.h"
#include "foot.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "infantry.h"
#include "infantry3d.h"
#include "infantryphysics.h"
#include "infatype.h"
#include "ion.h"
#include "knockback.h"
#include "lowbridge3d.h"
#include "observerzoom.h"
#include "overtype.h"
#include "ragdoll.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "tactical.h"
#include "tc32/tc_look.hpp"
#include "tc_engine_glue.h"
#include "techno.h"
#include "thrownbody.h"
#include "vehicle3d.h"
#include "voc.h"
#include "voxel.h"
#include "wildlight.h"
#include "win.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

namespace
{
	constexpr int MAX_CORPSES = 128;
	constexpr int FLUNG_LIFE_FRAMES = 36;
	constexpr int REST_CORPSE_LIFE_FRAMES = 600;
	constexpr int HAND_OVER_FRAMES = 6;
	constexpr int SWEEP_FRAMES = 64;
	constexpr int DISSOLVE_FRAMES = 45;
	constexpr int SPLASH_TICKS = 16;
	constexpr int DECK_REACH = 60;				// Leptons under a bridge's deck from which it still carries him.
	constexpr float UNIT = 256.0f / 33.9411255f;	// Leptons in a mesh unit.

	// Instant kills remove the object before Creature3D can play its death clip.
	struct FiendDeath
	{
		GpuMeshInstance Model;
		GpuMeshPose::Mat34 Facing;
		CreatureClip::Pose Pose;
	};

	/*
	 * A soldier with a model keeps his body: a Doll, from the hit until the body the simulation left is gone. That one is not drawn
	 * then. A soldier who is a picture tumbles as a picture along a Flight, and the body the simulation left takes over.
	 */
	struct Corpse
	{
		int Thrown = 0;				// The frame he was hit in.
		ThrownBody::Place Start;
		float Vx = 0.0f;
		float Vy = 0.0f;
		float Vz = 0.0f;
		ThrownBody::Flight Flight;	// Empty until it is first asked for (Flight_Of).
		bool UnderHull = false;
		bool Lay = false;			// He was dead on the ground already when he was let go.
		bool BledOnLand = false;
		int Life = REST_CORPSE_LIFE_FRAMES;		// Unless the simulation leaves a body.
		int StockID = -1;			// That body, and the frame it appeared in.
		int StockFrame = 0;
		int GoneFrame = -1;			// He dissolves from here on.
		int8_t SpinDir = 1;

		Ragdoll::Doll Doll;			// Where he is after DollTick ticks, from Start.
		int DollTick = 0;
		int WaterTick = -1;			// When he fell into water.
		bool Splashes = false;
		bool StartsInWater = false;	// The simulation makes that splash.
		bool HasSounded = false;

		std::unique_ptr<FiendDeath> Fiend;
		Infantry3D::BodyLook Look;
		ShapeSet const * Shape = nullptr;
		int ShapeNum = 0;
		int RestShapeNum = 0;
		ConvertClass * Converter = nullptr;
	};

	std::map<int, Corpse> _Corpses;		// By the soldier's ID.
	std::map<int, int> _Stock;			// The soldier's ID by that of the body the simulation left.
	int _SweptFrame = 0;

	void Build_Transform_Quad(float w, float h, float cx, float cy, float angle, float sx, float sy, float out_screen[8], float out_local[8])
	{
		float const cs = std::cos(angle);
		float const sn = std::sin(angle);
		float const corners_x[4] = { 0.0f, w, w, 0.0f };
		float const corners_y[4] = { 0.0f, 0.0f, h, h };
		for (int i = 0; i < 4; i++) {
			float const lx = (corners_x[i] - cx) * sx;
			float const ly = (corners_y[i] - cy) * sy;
			out_screen[i * 2 + 0] = cx + lx * cs - ly * sn;
			out_screen[i * 2 + 1] = cy + lx * sn + ly * cs;
			out_local[i * 2 + 0] = corners_x[i];
			out_local[i * 2 + 1] = corners_y[i];
		}
	}

	// As knockback.cpp has it for a living soldier.
	bool Is_Solid(CellClass const & cell)
	{
		if (BuildingClass const * bldg = cell.Cell_Building()) {
			if (!bldg->Class->IsInvisibleInGame && !(bldg->Class->IsGate && bldg->Is_Gate_Open())) {
				return(true);
			}
		}
		return((cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsWall) || cell.Flag.Occupy.Monolith);
	}

	ThrownBody::Ground Ground_At(float x, float y, bool on_bridge)
	{
		ThrownBody::Ground ground;
		Coord const at(static_cast<int>(x), static_cast<int>(y), 0);
		Cell const c = at.As_Cell();
		if (!Map.In_Radar(c)) {
			ground.Solid = true;
			return(ground);
		}
		CellClass const & cell = Map[c];
		ground.Z = static_cast<float>(Map.Get_Height_GL(at));
		if (on_bridge && cell.IsUnderBridge) {
			ground.Bridge = true;
			ground.Z += static_cast<float>(cell.Bridge_Height_Leptons(at));
			return(ground);
		}
		ground.Solid = Is_Solid(cell);
		// A shore cell is water in part.
		float const water = GpuTerrain_Water_Share_At(at.X, at.Y);
		ground.Water = BadlandsFlood::Is_Closed(c) || ((water >= 0.0f) ? (water > 0.5f) : (cell.Land_Type() == LAND_WATER));
		ground.Ice = cell.Land_Type() == LAND_ICE;
		ground.Wet = std::max(IonStormClass::Sim_Wetness(), IonStormClass::Sim_Snow_Cover()) > 256;
		return(ground);
	}

	// Upward normal of the ground, in the mesh's axes.
	void Slope_At(ThrownBody::Place const & at, float up[3])
	{
		constexpr float PROBE = 40.0f;
		constexpr float CLIFF = 50.0f;		// A greater difference is an edge, not a slope.
		auto const height = [&at](float dx, float dy) {
			return(static_cast<float>(Map.Get_Height_GL(Coord(static_cast<int>(at.X + dx), static_cast<int>(at.Y + dy), 0))));
		};
		float const east = height(PROBE, 0.0f) - height(-PROBE, 0.0f);
		float const south = height(0.0f, PROBE) - height(0.0f, -PROBE);
		up[0] = up[1] = 0.0f;
		up[2] = 1.0f;
		if (!at.Bridge && std::fabs(east) <= CLIFF && std::fabs(south) <= CLIFF) {
			float const nx = -east / (2.0f * PROBE);
			float const ny = south / (2.0f * PROBE);
			float const length = std::sqrt(nx * nx + ny * ny + 1.0f);
			up[0] = nx / length;
			up[1] = ny / length;
			up[2] = 1.0f / length;
		}
	}

	// What the player may see at a point (as collapsefx.cpp): in the local radar, mapped, not fogged.
	bool Visible(Coord const & at)
	{
		Cell const cell = at.As_Cell();
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		if (Debug_Map || Debug_Unshroud) {
			return(true);
		}
		if (MainWindow && !EdgeScenery::Is_Uncovered(cell)) {
			return(false);
		}
		return(Scen == nullptr || !Scen->Special.IsFogOfWar || !Map.Is_Fogged_Apparent(at));
	}

	Coord Doll_Coord(Corpse const & corpse, Ragdoll::Vec const & at)
	{
		return(Coord(
			static_cast<int>(std::lround(corpse.Start.X + at.X * UNIT)),
			static_cast<int>(std::lround(corpse.Start.Y - at.Y * UNIT)),
			static_cast<int>(std::lround(corpse.Start.Z + at.Z * UNIT))));
	}

	bool On_Deck(Coord const & at)
	{
		if (!Map.In_Radar(at.As_Cell()) || !Map[at.As_Cell()].IsUnderBridge) {
			return(false);
		}
		return(at.Z >= Map.Get_Height_GL(at) + Map[at.As_Cell()].Bridge_Height_Leptons(at) - DECK_REACH);
	}

	Ragdoll::Ground Doll_Ground(Corpse const & corpse, Ragdoll::Vec const & at)
	{
		Coord const place = Doll_Coord(corpse, at);
		ThrownBody::Place point;
		point.X = static_cast<float>(place.X);
		point.Y = static_cast<float>(place.Y);
		point.Bridge = On_Deck(place);
		ThrownBody::Ground const under = Ground_At(point.X, point.Y, point.Bridge);

		Ragdoll::Ground ground;
		ground.Solid = under.Solid;
		if (!Map.In_Radar(place.As_Cell())) {
			return(ground);
		}
		ground.Z = (under.Z - corpse.Start.Z) / UNIT;
		ground.Water = under.Water;
		ground.Grip = under.Ice ? 0.12f : (under.Wet ? 0.5f : 0.85f);
		if (!under.Water) {
			float up[3];
			Slope_At(point, up);
			ground.Up = Ragdoll::Vec{up[0], up[1], up[2]};
		}
		return(ground);
	}

	// Worked out late: by then the blast has brought down what it brings down.
	ThrownBody::Flight const & Flight_Of(Corpse & corpse)
	{
		if (corpse.Flight.Path.empty()) {
			if (corpse.UnderHull) {
				ThrownBody::Place lies = corpse.Start;
				lies.Z = Ground_At(lies.X, lies.Y, lies.Bridge).Z;
				corpse.Flight.Path.push_back(lies);
			} else {
				corpse.Flight = ThrownBody::Fly(corpse.Start, corpse.Vx, corpse.Vy, corpse.Vz, Ground_At);
			}
		}
		return(corpse.Flight);
	}

	// Ticks since he was hit, at the moment the picture shows.
	float Ticks_Of(Corpse const & corpse)
	{
		return(std::max(0.0f, static_cast<float>(static_cast<double>(static_cast<int>(Frame) - corpse.Thrown) - RenderInterp::Behind())));
	}

	bool Has_Own_Body(Corpse const & corpse)
	{
		return(corpse.Doll.Is_Set() && Infantry3D::Has_Body(corpse.Look));
	}

	// Brings the doll to the tick after the picture's moment. Returns how far that moment is from the tick before to that one.
	float Move_Doll(Corpse & corpse)
	{
		float const tick = Ticks_Of(corpse);
		int const last = static_cast<int>(tick) + 1;
		auto const ground = [&corpse](Ragdoll::Vec const & at) {return(Doll_Ground(corpse, at));};
		if (corpse.DollTick < last) {
			corpse.Doll.Look_Down(ground);
		}
		while (corpse.DollTick < last) {
			corpse.Doll.Tick(ground);
			corpse.DollTick = (corpse.Doll.Is_Still() || corpse.Doll.Is_Sunk()) ? last : (corpse.DollTick + 1);
			if (corpse.WaterTick < 0 && corpse.Doll.Water_Tick() >= 0) {
				corpse.WaterTick = corpse.DollTick;
				corpse.Splashes = corpse.Doll.Fell_In() && !corpse.StartsInWater;
			}
		}
		return(std::clamp(tick - static_cast<float>(corpse.DollTick - 1), 0.0f, 1.0f));
	}

	// The tick in which the body the simulation left takes over.
	float Hand_Over_Tick(Corpse & corpse)
	{
		return(static_cast<float>(std::max(Flight_Of(corpse).Rest(), corpse.StockFrame - corpse.Thrown)));
	}

	Coord To_Coord(ThrownBody::Place const & place)
	{
		return(Coord(static_cast<int>(place.X), static_cast<int>(place.Y), static_cast<int>(place.Z)));
	}

	// The deck he lay on has gone, and he with it.
	bool Fell_With_Bridge(ThrownBody::Place const & place)
	{
		return(place.Bridge && !Map[To_Coord(place).As_Cell()].IsUnderBridge);
	}

	// As InfantryClass::Draw_It lights a living soldier.
	int Brightness_At(Coord const & at, bool on_bridge)
	{
		CellClass const & cell = Map[at.As_Cell()];
		int const over = at.Z - Map.Get_Height_GL(at);
		int brightness = cell.Display_Object_Brightness() + Rule->ExtraInfantryLight;
		if (on_bridge || (cell.IsOvershadowed && over > BRIDGE_LEPTON_HEIGHT / 2)) {
			brightness += (IonStormClass::Is_Ion_Storm_Active() ? Scen->IonLevelLight : Scen->LevelLight) * (over / (2 * LEVEL_LEPTON_H));
		} else if (cell.IsOvershadowed) {
			brightness -= 500;
		}
		return(IonStormClass::Night_Object_Brightness(brightness));
	}

	int Compute_Rest_Shape(InfantryClass const & inf, ShapeSet const * shape, int fallback_shape)
	{
		InfantryTypeClass const * cls = inf.Shown_Class() != nullptr ? inf.Shown_Class() : inf.Class;
		if (cls == nullptr || shape == nullptr) {
			return(fallback_shape);
		}
		int const half_count = std::max(1, shape->Get_Count() / 2);
		int const slot = InfantryClass::HumanShape[DirType(inf.PrimaryFacing.Current()).As_Dir32()];
		static DoType const candidates[3] = { DO_GUN_DEATH, DO_EXPLOSION_DEATH, DO_PRONE };
		for (DoType dt : candidates) {
			DoInfoStruct const & ctrl = cls->DoControls[dt];
			if (ctrl.Count > 0) {
				int const frame = ctrl.Frame + (ctrl.Count - 1) + (ctrl.Jump > 0 ? slot * ctrl.Jump : 0);
				if (frame >= 0 && frame < half_count) {
					return(frame);
				}
			}
		}
		return(fallback_shape);
	}

	// Forgets a body once the one the simulation left has gone too, or his time is up without one.
	void Sweep(void)
	{
		int const frame = static_cast<int>(Frame);
		if (frame >= _SweptFrame && frame - _SweptFrame < SWEEP_FRAMES) {
			return;
		}
		_SweptFrame = frame;
		std::erase_if(_Corpses, [frame](auto const & item) {
			Corpse const & corpse = item.second;
			bool const stock_left = corpse.StockID >= 0 && _Stock.contains(corpse.StockID);
			return(!stock_left && ((corpse.GoneFrame >= 0) ? (frame - corpse.GoneFrame > DISSOLVE_FRAMES) : (Ticks_Of(corpse) > static_cast<float>(corpse.Life))));
		});
	}

	Corpse * Add_Corpse(InfantryClass const & inf)
	{
		Sweep();			// No picture may have been drawn for a while.
		// The oldest gives way.
		auto oldest = _Corpses.end();
		int shown = 0;
		for (auto item = _Corpses.begin(); item != _Corpses.end(); ++item) {
			if (item->second.GoneFrame < 0) {
				shown++;
				if (oldest == _Corpses.end() || item->second.Thrown < oldest->second.Thrown) {
					oldest = item;
				}
			}
		}
		if (shown >= MAX_CORPSES) {
			oldest->second.GoneFrame = static_cast<int>(Frame);
		}

		int const id = inf.Fetch_ID();
		Corpse & corpse = _Corpses[id];
		corpse = Corpse{};
		corpse.Thrown = static_cast<int>(Frame);
		corpse.Start.X = static_cast<float>(inf.PositionCoord.X);
		corpse.Start.Y = static_cast<float>(inf.PositionCoord.Y);
		corpse.Start.Z = static_cast<float>(inf.PositionCoord.Z);
		corpse.Start.Bridge = inf.IsOnBridge;
		corpse.StartsInWater = !inf.IsOnBridge && inf.HeightAGL <= 10 && (Map[inf.PositionCoord.As_Cell()].Land_Type() == LAND_WATER || BadlandsFlood::Is_Closed(inf.PositionCoord.As_Cell()));
		corpse.SpinDir = ((id ^ inf.PositionCoord.X) & 1) ? 1 : -1;
		corpse.Look = Infantry3D::Look_Of(inf);
		return(&corpse);
	}

	bool Shows_Fiends(void)
	{
		return(GpuSprite_Skip_Cpu && Options.HdArtwork && Tc32_Is_Shown() && GpuTerrain_True_Colour_Frame()
			&& GpuTerrain_World_View_Active() && GpuMesh_Available());
	}


	void Start_Fiend_Death(InfantryClass const & inf, int anim_id)
	{
		if (!Shows_Fiends() || inf.IsInLimbo || inf.CurrentTube >= 0 || inf.Shown_Class() != inf.Class
			|| !Visible(inf.PositionCoord) || inf.Visual_Character() == VISUAL_HIDDEN) {
			return;
		}
		int const look = tc32::LookOf(uint32_t(inf.Fetch_ID()), 3);
		std::string stem = inf.Class->Graphic_Name();
		if (look > 0) stem += "_" + std::to_string(look + 1);
		bool const far_view = Camera_Zoom() < 1.68f;
		for (bool const distant : {far_view, !far_view}) {
			std::string const name = distant ? stem + "_LO" : stem;
			if (!GpuMesh_Has_Animal(name.c_str())) continue;
			auto const * clips = GpuMesh_Animal_Clips(name.c_str());
			auto const * death = clips ? clips->Find("death") : nullptr;
			if (!death) continue;

			Corpse & corpse = *Add_Corpse(inf);
			corpse.Fiend = std::make_unique<FiendDeath>();
			corpse.Life = int(std::ceil(death->Seconds * TICKS_PER_SECOND)) + 4;
			corpse.StockID = anim_id;
			if (anim_id >= 0) _Stock[anim_id] = inf.Fetch_ID();
			corpse.Fiend->Facing = GpuMeshPose::Mat34::RotZ(float(VoxelFacing::Exact_Radian(inf.PrimaryFacing.Current())));
			GpuMeshInstance & model = corpse.Fiend->Model;
			std::snprintf(model.Name, sizeof(model.Name), "ANI_%s", name.c_str());
			Vehicle3D::Set_Light(inf, IonStormClass::Night_Object_Brightness(Brightness_At(inf.PositionCoord, inf.IsOnBridge)), model);
			WildLight::Glow glow;
			if (WildLight::Glow_Of(inf, glow)) {
				model.FixtureScale = glow.Factor;
				model.NightWindow = glow.Factor * glow.Darkness;
			}
			if (clips->FleshAt) std::copy_n(clips->Head.Flesh, 3, model.HouseRamp[0]);
			return;
		}
	}


	void Throw(InfantryClass const & inf, float vx, float vy, float vz, bool under_hull, int life)
	{
		if ((inf.Class->IsDoggie && Shows_Fiends())
			|| (inf.Class->HabitatTerms.IsLocked && (Creature3D::Has_Resident_Model(inf) || Creature3D::Is_Coming(inf)))) {
			return;
		}
		ShapeSet const * const shape = static_cast<ShapeSet const *>(inf.Get_Image_Data());
		ConvertClass * const conv = inf.Object_Converter();
		bool const has_3d_body = Infantry3D::Has_Body(Infantry3D::Look_Of(inf));
		if ((shape == nullptr && !has_3d_body) || (conv == nullptr && !has_3d_body)) {
			return;
		}
		Corpse & corpse = *Add_Corpse(inf);
		corpse.Vx = vx;
		corpse.Vy = vy;
		corpse.Vz = vz;
		corpse.UnderHull = under_hull;
		corpse.BledOnLand = under_hull || inf.Class->IsCyborg;
		corpse.Life = life;
		corpse.Shape = shape;
		corpse.ShapeNum = (shape != nullptr) ? inf.Render_Shape_Number() : 0;
		corpse.RestShapeNum = (shape != nullptr) ? Compute_Rest_Shape(inf, shape, corpse.ShapeNum) : 0;
		corpse.Converter = conv;

		// The Flight's path, but slower: his limbs need the time. He turns over his middle, mostly forward, no two of them alike.
		static float const slower = std::sqrt(Ragdoll::GRAVITY * UNIT / ThrownBody::GRAVITY);
		Ragdoll::Vec const speed = Ragdoll::Vec{vx, -vy, vz} * (slower / UNIT);
		unsigned const chance = static_cast<unsigned>(corpse.Look.ID) * 2654435761u;
		auto const any = [chance](int shift) {return(static_cast<float>((chance >> shift) & 0xFFu) / 255.0f);};
		float const fast = std::hypot(speed.X, speed.Y);
		Ragdoll::Vec spin;
		if (!under_hull && fast > 0.01f) {
			float const over = (0.08f + 0.05f * fast) * (0.7f + 0.6f * any(8)) * ((any(16) < 0.25f) ? -1.0f : 1.0f);
			spin = Ragdoll::Vec{-speed.Y / fast * over, speed.X / fast * over, 0.16f * (any(24) - 0.5f)};
		}
		if (!Infantry3D::Let_Go(corpse.Look, speed, spin, corpse.Doll) && shape == nullptr) {
			_Corpses.erase(inf.Fetch_ID());
		}
	}

	// He has died on his feet, or is run over, and the simulation has left its body: this one is drawn in its place, if he has a model.
	void Lay_Down(InfantryClass const & inf, int anim_id, Ragdoll::Vec const & speed, int death)
	{
		if (!InfantryPhysicsFX::Enabled() || !Infantry3D::Has_Body(Infantry3D::Look_Of(inf))) {
			return;
		}
		int const id = inf.Fetch_ID();
		Corpse & corpse = *Add_Corpse(inf);
		corpse.Look.Death = death;
		if (!Infantry3D::Let_Go(corpse.Look, speed, Ragdoll::Vec{}, corpse.Doll)) {
			_Corpses.erase(id);
			return;
		}
		corpse.Lay = true;
		corpse.BledOnLand = true;
		corpse.StockID = anim_id;
		corpse.StockFrame = static_cast<int>(Frame);
		_Stock[anim_id] = id;
	}

	// The flat picture of a soldier without a model, turned about its middle.
	void Draw_Sprite(Corpse const & corpse, float tick, Coord const & at, int ground_z, int brightness, float gone)
	{
		bool const rests = tick >= static_cast<float>(corpse.Flight.Rest());
		int const draw_shape = rests ? corpse.RestShapeNum : corpse.ShapeNum;
		Rect const image = corpse.Shape->Get_Rect(draw_shape);
		if (image.Width <= 0 || image.Height <= 0) {
			return;
		}
		gone = std::max(gone, static_cast<float>(ground_z - at.Z) / ThrownBody::SINK_DEPTH);
		ShapeFlags_Type const fade_flag = (gone <= 0.0f) ? SHAPE_NORMAL
			: ((gone < 0.34f) ? SHAPE_TRANSLUCENT25 : ((gone < 0.67f) ? SHAPE_TRANSLUCENT50 : SHAPE_TRANSLUCENT75));

		// Draw shadow at ground plane underneath the tumbling/resting corpse.
		Point2D point;
		if (at.Z >= ground_z && TacticalMap->Coord_To_Pixel(Coord(at.X, at.Y, ground_z), point)) {
			int const half = corpse.Shape->Get_Count() / 2;
			int const shadow_shape = (half > 0 && draw_shape + half < corpse.Shape->Get_Count()) ? (draw_shape + half) : draw_shape;
			ShapeFlags_Type const sflags = ShapeFlags_Type(SHAPE_DARKEN | SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ZGRAD);
			Draw_Shape(*LogicalSurface, *NormalDrawer, corpse.Shape, shadow_shape, point, TacticalRect, sflags, nullptr, -4 - Tactical::Z_Lepton_To_Pixel(ground_z));
		}

		float const angle = rests ? 0.0f : ((tick < static_cast<float>(corpse.Flight.Touch)) ? (0.25f + tick * 0.26f) : 1.48f);
		float const sx = corpse.UnderHull ? 1.08f : 1.0f;
		float const sy = corpse.UnderHull ? 0.86f : (rests ? 1.0f : 0.90f);
		float const w = static_cast<float>(image.Width);
		float const h = static_cast<float>(image.Height);
		float screen[8];
		float local[8];
		Build_Transform_Quad(w, h, w * 0.5f, h * 0.5f, static_cast<float>(corpse.SpinDir) * angle, sx, sy, screen, local);

		TacticalMap->Coord_To_Pixel(at, point);
		GpuSprite_Set_Warp(screen, local);
		ShapeFlags_Type const bflags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | fade_flag);
		Draw_Shape(*LogicalSurface, *corpse.Converter, corpse.Shape, draw_shape, point, TacticalRect, bflags, nullptr, -10 - Tactical::Z_Lepton_To_Pixel(at.Z), ZGRAD_90DEG, brightness);
		GpuSprite_Clear_Warp();
	}

	// The picture is taken on the planks of a low bridge and on the softened ground, as that of a soldier on foot (Tactical::Draw_Objects).
	void Set_On_Ground(Coord const & at)
	{
		int const lift = LowBridge3D::Lift_Leptons(Map[at.As_Cell()], at.X & 0xFF, at.Y & 0xFF);
		int const soft = static_cast<int>(std::lround(GpuTerrain_Soft_Delta_Levels(at.X, at.Y) * static_cast<float>(LEVEL_PIXEL_H_1)));
		RenderInterp::DrawOffset.Y = -Tactical::Z_Lepton_To_Pixel(std::max(lift, 0)) - soft;
		RenderInterp::DrawZAdjust = -soft;
	}

	// How far he has dissolved since his place was needed or the body the simulation left has gone.
	float Given_Up(Corpse const & corpse)
	{
		return((corpse.GoneFrame < 0) ? 0.0f
			: (static_cast<float>(static_cast<int>(Frame) - corpse.GoneFrame) - static_cast<float>(RenderInterp::Behind())) / static_cast<float>(DISSOLVE_FRAMES));
	}

	float Fade_Of(Corpse const & corpse)
	{
		return(static_cast<float>((corpse.Life >= REST_CORPSE_LIFE_FRAMES) ? DISSOLVE_FRAMES : 14));
	}

	void Draw_Fiend(Corpse & corpse)
	{
		float const tick = Ticks_Of(corpse);
		Coord const at = To_Coord(corpse.Start);
		Point2D point;
		if (tick >= corpse.Life || !Shows_Fiends() || !GpuMesh_Has_Room() || !Visible(at)
			|| Fell_With_Bridge(corpse.Start) || !TacticalMap->Coord_To_Pixel(at, point)) {
			return;
		}
		FiendDeath & fiend = *corpse.Fiend;
		GpuMeshInstance inst = fiend.Model;
		auto const * clips = GpuMesh_Animal_Clips(inst.Name + sizeof("ANI_") - 1);
		auto const * death = clips ? clips->Find("death") : nullptr;
		if (!death) return;
		float const duration = std::max(1.0f, death->Seconds * TICKS_PER_SECOND);
		CreatureClip::Sample(*clips, *death, std::min(tick / duration, 1.0f), fiend.Pose);
		float const gone = std::max(Given_Up(corpse), 1.0f - fiend.Pose.Shows * std::min(1.0f, (corpse.Life - tick) * 0.25f));
		if (gone >= 0.996f) {
			return;
		}
		if (!corpse.Start.Bridge) Set_On_Ground(at);
		int const ground_z = static_cast<int>(Ground_At(corpse.Start.X, corpse.Start.Y, corpse.Start.Bridge).Z);
		int const agl = std::max(0, at.Z - ground_z);
		inst.DrawX = float(point.X);
		inst.DrawY = float(point.Y + RenderInterp::DrawOffset.Y) + clips->Head.Down;
		inst.ClipX1 = TacticalRect.Width;
		inst.ClipY1 = TacticalRect.Height;
		inst.ZAdjust = -Tactical::Z_Lepton_To_Pixel(at.Z) - 2 + RenderInterp::DrawZAdjust;
		inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust) - inst.DrawY;
		if (agl > 0) {
			inst.ShadowDrop = float(Tactical::Z_Lepton_To_Pixel(agl));
		}
		Vehicle3D::Stand_On(at, corpse.Start.Bridge, inst);
		for (int c = 0; c < 3; ++c) inst.Light[c] *= fiend.Pose.Tint[c];
		inst.FixtureScale *= fiend.Pose.Glow;
		inst.NightWindow *= fiend.Pose.Glow;
		inst.Gone = std::max(gone, 0.0f);
		float stretch = 1.0f, snow_day = 0.0f;
		GpuSprite_Get_Painted_Shadow(inst.ShadowDark, stretch, snow_day);
		inst.ShadowDark *= std::max(1.0f - 2.0f * inst.Gone, 0.0f);
		inst.Parts = &fiend.Facing;
		inst.PartCount = 1;
		inst.Body = &fiend.Pose;
		bool const sun_shade = Gpu_Sun_Shade_Begin(at, static_cast<float>(at.Z - Map.Get_Height_GL(at)));
		GpuMesh_Add_Instance(inst);
		if (sun_shade) {
			GpuSprite_Set_Sun_Shade(0.0f);
		}
		RenderInterp::DrawOffset = Point2D(0, 0);
		RenderInterp::DrawZAdjust = 0;
	}


	void Draw_Doll(int id, Corpse & corpse)
	{
		float const share = Move_Doll(corpse);
		float const tick = Ticks_Of(corpse);
		Ragdoll::Vec const hips = corpse.Doll.Middle(share);
		Coord const at = Doll_Coord(corpse, hips);

		if (corpse.Splashes) {
			Ragdoll::Vec const & touched = corpse.Doll.Water_Place();
			Coord const splash = Doll_Coord(corpse, touched);
			float const since = tick - static_cast<float>(corpse.WaterTick);
			if (since >= 0.0f && !corpse.HasSounded) {
				corpse.HasSounded = true;
				static VocType const vocs[3] = {VOC_SSPLASH1, VOC_SSPLASH2, VOC_SSPLASH3};
				if (since < 3.0f && Visible(splash)) {
					Sound_Effect(vocs[static_cast<unsigned>(id) % 3u], splash);
				}
			}
			if (since >= 0.0f && since < static_cast<float>(SPLASH_TICKS)) {
				ShaderFX::Water_Splash(static_cast<unsigned>(id), splash, since / static_cast<float>(SPLASH_TICKS));
			}
		}
		if (!corpse.BledOnLand && corpse.Doll.Has_Landed()) {
			corpse.BledOnLand = true;
			if (corpse.WaterTick < 0) {
				Ragdoll::Vec const speed = corpse.Doll.Speed();
				DamageFX::Corpse_Landed(at, static_cast<unsigned>(std::max(0, id)), speed.X * UNIT, -speed.Y * UNIT);
			}
		}

		float gone = Given_Up(corpse);
		if (corpse.GoneFrame < 0 && corpse.StockID < 0) {
			gone = 1.0f - (static_cast<float>(corpse.Life) - tick) / Fade_Of(corpse);
		}
		if (corpse.Doll.Under_Tick() >= 0) {
			gone = std::max(gone, static_cast<float>(corpse.Doll.Age() - corpse.Doll.Under_Tick()) / static_cast<float>(Ragdoll::GUN_TICKS));
		}
		if (gone >= 1.0f || corpse.Doll.Is_Sunk() || !Visible(at)) {
			return;
		}

		bool const on_deck = On_Deck(at);
		if (!on_deck) {
			Set_On_Ground(at);
		}
		Point2D from;
		Point2D point;
		TacticalMap->Coord_To_Pixel(To_Coord(corpse.Start), from);
		if (TacticalMap->Coord_To_Pixel(at, point)) {
			Ragdoll::Ground const ground = Doll_Ground(corpse, hips);
			Infantry3D::BodyPlace body;
			body.At = at;
			// From where he started, whole pixels would make him shake.
			body.DrawX = static_cast<float>(from.X) + GpuMeshPose::INV_SQRT2 * (hips.X + hips.Y);
			body.DrawY = static_cast<float>(from.Y) + 0.5f * GpuMeshPose::INV_SQRT2 * (hips.X - hips.Y) - GpuMeshPose::SIN_60 * hips.Z;
			body.Over = hips.Z - ground.Z;
			body.GroundZ = static_cast<int>(std::lround(corpse.Start.Z + ground.Z * UNIT));
			body.Up[0] = ground.Up.X;
			body.Up[1] = ground.Up.Y;
			body.Up[2] = ground.Up.Z;
			body.InWater = corpse.Doll.Is_Wet();
			body.OverWater = hips.Z - corpse.Doll.Water_Level();
			body.Brightness = Brightness_At(at, on_deck);
			body.Gone = std::max(gone, 0.0f);

			InfantryAnim3D::Pose pose;
			corpse.Doll.Shown(share, hips, pose);
			bool const sun_shade = Gpu_Sun_Shade_Begin(at, static_cast<float>(at.Z - Map.Get_Height_GL(at)));
			Infantry3D::Draw_Body(corpse.Look, body, pose);
			if (sun_shade) {
				GpuSprite_Set_Sun_Shade(0.0f);
			}
		}
		RenderInterp::DrawOffset = Point2D(0, 0);
		RenderInterp::DrawZAdjust = 0;
	}

	void Draw_Picture(int id, Corpse & corpse)
	{
		if (corpse.Shape == nullptr) {
			return;
		}
		ThrownBody::Flight const & flight = Flight_Of(corpse);
		float const tick = Ticks_Of(corpse);
		if (!corpse.BledOnLand && !flight.Sunk && tick >= static_cast<float>(flight.Touch)) {
			corpse.BledOnLand = true;
			ThrownBody::Place const & down = flight.Path[flight.Touch];
			ThrownBody::Place const & before = flight.Path[std::max(0, flight.Touch - 1)];
			DamageFX::Corpse_Landed(To_Coord(down), static_cast<unsigned>(std::max(0, id)), down.X - before.X, down.Y - before.Y);
		}

		float gone = 0.0f;
		if (flight.Sunk && tick >= static_cast<float>(flight.Rest())) {
			return;
		} else if (corpse.StockID >= 0 && !Map.Is_Fogged_Apparent(To_Coord(corpse.Start))) {	// Fog there hides that body (Tactical::Draw_Objects).
			gone = (tick - Hand_Over_Tick(corpse)) / static_cast<float>(HAND_OVER_FRAMES);
		} else {
			gone = 1.0f - (static_cast<float>(corpse.Life) - tick) / Fade_Of(corpse);
		}
		gone = std::max(gone, Given_Up(corpse));
		ThrownBody::Place place = flight.At(tick);
		Coord at = To_Coord(place);
		Point2D point;
		bool const no_deck = Fell_With_Bridge(place);
		if (gone >= 1.0f || (no_deck && tick >= static_cast<float>(flight.Rest())) || !Visible(at) || !TacticalMap->Coord_To_Pixel(at, point)) {
			return;
		}
		place.Bridge = place.Bridge && !no_deck;		// Between two ticks he may fly over the deck's edge.

		int const ground_z = static_cast<int>(Ground_At(place.X, place.Y, place.Bridge).Z);
		if (!flight.Sunk || tick < static_cast<float>(flight.Touch)) {
			at.Z = std::max(at.Z, ground_z);		// Between two ticks he may cut a rising edge; under the ground is under water.
		}
		if (!place.Bridge) {
			Set_On_Ground(at);
		}
		bool const sun_shade = Gpu_Sun_Shade_Begin(at, static_cast<float>(at.Z - Map.Get_Height_GL(at)));
		Draw_Sprite(corpse, tick, at, ground_z, Brightness_At(at, place.Bridge), std::max(gone, 0.0f));
		if (sun_shade) {
			GpuSprite_Set_Sun_Shade(0.0f);
		}
		RenderInterp::DrawOffset = Point2D(0, 0);
		RenderInterp::DrawZAdjust = 0;
	}
}

namespace InfantryPhysicsFX
{
	bool Enabled(void)
	{
		return(GpuSprite_Skip_Cpu && Options.InfantryRagdolls);
	}

	bool Apply_Live_Warp(TechnoClass const * techno, ShapeSet const * shapefile, int shapenum)
	{
		if (!GpuSprite_Skip_Cpu || !Options.InfantryRagdolls || LogicalSurface != CompositeSurface) {
			return(false);
		}
		if (techno == nullptr || techno->RTTI != RTTI_INFANTRY || shapefile == nullptr) {
			return(false);
		}
		FootClass const * foot = static_cast<FootClass const *>(techno);
		if (foot->Locomotion == nullptr) {
			return(false);
		}
		KnockbackLocomotionClass const * kb = dynamic_cast<KnockbackLocomotionClass const *>(foot->Locomotion.GetInterfacePtr());
		if (kb == nullptr) {
			return(false);
		}
		InfantryPhysics::KnockbackState const & s = kb->Get_State();
		if (s.Phase == InfantryPhysics::PHASE_DONE) {
			return(false);
		}
		Rect const image = shapefile->Get_Rect(shapenum);
		if (image.Width <= 0 || image.Height <= 0) {
			return(false);
		}

		float const w = static_cast<float>(image.Width);
		float const h = static_cast<float>(image.Height);
		float cx = w * 0.5f;
		float cy = h * 0.5f;
		float angle = 0.0f;
		float sx = 1.0f;
		float sy = 1.0f;

		if (s.Mode == InfantryPhysics::MODE_NUDGE) {
			float const t = std::clamp(static_cast<float>(s.Tick) / static_cast<float>(std::max(1, s.MaxTicks)), 0.0f, 1.0f);
			angle = static_cast<float>(s.SpinDir) * 0.12f * std::sin(t * 3.14159265f);
			cy = h;
		} else if (s.Phase == InfantryPhysics::PHASE_AIR) {
			angle = static_cast<float>(s.SpinDir) * (0.40f + std::min(s.Tick, 24) * 0.16f);
		} else {
			angle = static_cast<float>(s.SpinDir) * 1.18f;
			sy = 0.85f;
			cy = h * 0.72f;
		}

		float screen[8];
		float local[8];
		Build_Transform_Quad(w, h, cx, cy, angle, sx, sy, screen, local);
		GpuSprite_Set_Warp(screen, local);
		return(true);
	}

	void Throw_Killed(InfantryClass const & soldier, int infantry_death, InfantryPhysics::KnockbackState const & blast)
	{
		ThrownBody::Death death;
		death.InfantryDeath = infantry_death;
		death.Tumbles = soldier.Doing == DO_TUMBLE;
		death.Webbed = soldier.Doing == DO_STRUGGLE || soldier.ProneStruggleTimer > 0;
		death.InPod = dynamic_cast<DropPodLocomotionClass const *>(soldier.Locomotion.GetInterfacePtr()) != nullptr;
		if (!Enabled() || !ThrownBody::Is_Thrown(death)) {
			return;
		}
		float const q8 = static_cast<float>(InfantryPhysics::Q8);
		float const vx = static_cast<float>(blast.VxQ8) / q8;
		float const vy = static_cast<float>(blast.VyQ8) / q8;
		Throw(soldier, vx, vy, ThrownBody::Rise(vx, vy, static_cast<float>(blast.VzQ8) / q8), false, REST_CORPSE_LIFE_FRAMES);
	}

	void Spawn_Corpse(InfantryClass const & inf, int vx_q8, int vy_q8, int vz_q8, bool under_hull, bool leave_body)
	{
		if (inf.Class->IsDoggie && Shows_Fiends()) {
			// A ram or crush removes the animal directly. Damage from a slam already chose its death.
			if (inf.Strength > 0) Start_Fiend_Death(inf, -1);
			return;
		}
		if (!Enabled() || Has_Active_Corpse_For(inf.Fetch_ID())) {
			return;
		}
		float const q8 = static_cast<float>(InfantryPhysics::Q8);
		Throw(inf, static_cast<float>(vx_q8) / q8, static_cast<float>(vy_q8) / q8, std::max(4.0f, static_cast<float>(vz_q8) / q8),
			under_hull, (leave_body && !inf.Class->IsCyborg) ? REST_CORPSE_LIFE_FRAMES : FLUNG_LIFE_FRAMES);
	}

	bool Has_Active_Corpse_For(int object_id)
	{
		return(_Corpses.contains(object_id));
	}

	void Forget(int object_id)
	{
		auto const found = _Corpses.find(object_id);
		if (found != _Corpses.end()) {
			_Stock.erase(found->second.StockID);
			_Corpses.erase(found);
		}
	}

	void Note_Stock_Body(InfantryClass const & soldier, int anim_id)
	{
		if (soldier.Class->IsDoggie) {
			Start_Fiend_Death(soldier, anim_id);
			return;
		}
		auto const found = _Corpses.find(soldier.Fetch_ID());
		if (found != _Corpses.end()) {
			found->second.StockID = anim_id;
			found->second.StockFrame = static_cast<int>(Frame);
			_Stock[anim_id] = soldier.Fetch_ID();
		} else {
			Lay_Down(soldier, anim_id, Ragdoll::Vec{}, soldier.Doing);
		}
	}

	void Note_Crushed(InfantryClass const & soldier, int vx_q8, int vy_q8, int anim_id)
	{
		constexpr float DOWN = -1.5f;		// The hull is on him.
		float const share = 0.5f / (static_cast<float>(InfantryPhysics::Q8) * UNIT);
		Lay_Down(soldier, anim_id, Ragdoll::Vec{static_cast<float>(vx_q8) * share, -static_cast<float>(vy_q8) * share, DOWN}, -1);
	}

	void Stock_Body_Gone(int anim_id)
	{
		auto const stock = _Stock.find(anim_id);
		if (stock != _Stock.end()) {
			auto const found = _Corpses.find(stock->second);
			if (found != _Corpses.end() && found->second.GoneFrame < 0) {
				found->second.GoneFrame = static_cast<int>(Frame);
			}
			_Stock.erase(stock);
		}
	}

	StockBody Stock_Body(int anim_id, Coord & lies)
	{
		auto const stock = _Stock.find(anim_id);
		if (stock == _Stock.end()) {
			return(StockBody::InPlace);
		}
		auto const found = _Corpses.find(stock->second);
		if (found == _Corpses.end()) {
			return(StockBody::InPlace);
		}
		if (found->second.Fiend) {
			return(Shows_Fiends() ? StockBody::Hidden : StockBody::InPlace);
		}
		if (Has_Own_Body(found->second)) {
			return(StockBody::Hidden);
		}
		if (found->second.Lay) {
			return(StockBody::InPlace);
		}
		ThrownBody::Flight const & flight = Flight_Of(found->second);
		ThrownBody::Place const & end = flight.Path.back();
		if (flight.Sunk || Fell_With_Bridge(end) || !Visible(To_Coord(end)) || Ticks_Of(found->second) < Hand_Over_Tick(found->second)) {
			return(StockBody::Hidden);
		}
		lies = To_Coord(end);
		return(StockBody::Moved);
	}

	void Draw(void)
	{
		if (!GpuSprite_Skip_Cpu || TacticalMap == nullptr || LogicalSurface == nullptr || _Corpses.empty()) {
			return;
		}
		Sweep();
		for (auto & [id, corpse] : _Corpses) {
			if (corpse.Fiend) {
				Draw_Fiend(corpse);
			} else if (Has_Own_Body(corpse)) {
				Draw_Doll(id, corpse);
			} else {
				Draw_Picture(id, corpse);
			}
		}
	}

	void Clear(void)
	{
		_Corpses.clear();
		_Stock.clear();
		_SweptFrame = 0;
	}
}
