/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/ANIM.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Dune                                                         *
 *                                                                                             *
 *                    File Name : ANIM.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : June 3, 1991                                                 *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   AnimClass::AI -- This is the low level anim processor.                                    *
 *   AnimClass::AnimClass -- The constructor for animation objects.                            *
 *   AnimClass::Attach_To -- Attaches animation to object specified.                           *
 *   AnimClass::Sort_Above -- Sorts the animation above the target specified.                  *
 *   AnimClass::Center_Coord -- Determine center of animation.                                 *
 *   AnimClass::Detach -- Remove animation if attached to target.                              *
 *   AnimClass::Do_Atom_Damage -- Do atom bomb damage centered around the cell specified.      *
 *   AnimClass::Draw_It -- Draws the animation at the location specified.                      *
 *   AnimClass::In_Which_Layer -- Determines what render layer the anim should be in.          *
 *   AnimClass::Init -- Performs pre-scenario initialization.                                  *
 *   AnimClass::Mark -- Signals to map that redrawing is necessary.                            *
 *   AnimClass::Middle -- Processes any middle events.                                         *
 *   AnimClass::Occupy_List -- Determines the occupy list for the animation.                   *
 *   AnimClass::Overlap_List -- Determines the overlap list for the animation.                 *
 *   AnimClass::Render -- Draws an animation object.                                           *
 *   AnimClass::Sort_Y -- Returns with the sorting coordinate for the animation.               *
 *   AnimClass::Start -- Processes initial animation side effects.                             *
 *   AnimClass::delete -- Returns an anim object back to the free pool.                        *
 *   AnimClass::new -- Allocates an anim object from the pool.                                 *
 *   AnimClass::~AnimClass -- Destructor for anim objects.                                     *
 *   Anim_From_Name -- Given a name, this finds the corresponding anim type.                   *
 *   Shorten_Attached_Anims -- Reduces attached animation durations.                           *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"
#include "animcreate.h"

#include "anim.h"
#include "animext.h"
#include "animstyle.h"
#include "barracksflaglogic.h"
#include "techflaglogic.h"
#include "garrisonlook.h"
#include "maprules.h"
#include "building3d.h"
#include "buildingcover.h"
#include "vehicle3d.h"
#include "veinslope.h"
#include "aiopportunity.h"
#include "framesmooth.h"

#include "_bench.h"
#include "_convert.h"
#include "_map.h"
#include "_palette.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "animtype.h"
#include "building.h"
#include "foundryart.h"
#include "structlights.h"
#include "bench.h"
#include "ccrand.h"
#include "cell.h"
#include "cliffcollapse.h"
#include "combat.h"
#include "conquer.h"
#include "crc.h"
#include "draw.h"
#include "globals.h"
#include "goptions.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "hdpictures.h"
#include "shpmeta.h"
#include "house.h"
#include "houstype.h"
#include "incdec.h"
#include "infantry.h"
#include "infantryphysicsfx.h"
#include "inline.h"
#include "ion.h"
#include "weatherforecast.h"
#include "weatherword.h"
#include "isotype.h"
#include "lightcon.h"
#include "meshbuilding.h"
#include "overlay.h"
#include "overtype.h"
#include "partsys.h"
#include "ptype.h"
#include "raindouse.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "damagefx.h"
#include "devoptions.h"
#include "renderinterp.h"
#include "shaderfx.h"
#include "session.h"
#include "shapeset.h"
#include "smudtype.h"
#include "sun.h"
#include "syncrechook.h"
#include "accessoptions.h"
#include "sign3d.h"
#include "signinterference.h"
#include "signpicture.h"
#include "signsheet.h"
#include "spritefx.h"
#include "structfx.h"
#include "structfxmath.h"
#include "upgradesellorder.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "tc32/tc_registry.hpp"
#include "abuffer.h"
#include "zbuffer.h"
#define TC_WRAP_Z(p) Blit_Wrap_Z_Buffer(p)
#define TC_WRAP_A(p) Blit_Wrap_A_Buffer(p)
#include "tc32/tc_blit.hpp"
#undef TC_WRAP_A
#undef TC_WRAP_Z
#include "techno.h"
#include "gamemode.h"
#include "tiberium.h"
#include "tiberium3d.h"
#include "tracker.h"
#include "warhead.h"

#include "bench.hh"
#include "cloak.h"
#include "spawner.h"
#include "tibmix.h"
#include "tunnelroof.h"
#include "tunnelroofgpu.h"
#include "turretsinklogic.h"

#include <algorithm>
#include <climits>
#include <intrin.h>
#include <map>
#include <tuple>
#include <unordered_map>


/*
 * The depth offset a cell-attached flat animation is drawn with (tunnelroof.h): a front tunnel roof takes the ZAdjust
 * of the theatre's tile set that attaches it; everything else its own. Render only: the saved value is not changed.
 */
static int Tunnel_Roof_Draw_ZAdjust(AnimTypeClass const * type, int zadjust)
{
	int const kind = (type != NULL) ? TunnelRoof::Kind_Of(type->Name()) : 0;
	if (kind != 2) {
		return zadjust;
	}
	// A handful of roofs a frame against one theatre's tile sets: cheap enough to look up every draw.
	int value = TunnelRoof::NO_THEATRE_ZADJUST;
	int const id = type->Fetch_Heap_ID();
	for (int i = 0; i < IsometricTileTypes.Count(); ++i) {
		IsometricTileTypeClass const * const itype = IsometricTileTypes[i];
		if (itype != NULL && int(itype->Anim) == id) {
			value = itype->ZAdjust;
			break;
		}
	}
	return TunnelRoof::Draw_ZAdjust(kind, zadjust, value);
}


// A fire rain can weaken (raindouse.h): an animation that burns what it stands on, with a fire warhead or the stock flame damage.
static bool Is_Rain_Dousable(AnimTypeClass const * type)
{
	return type->Damage > 0 && !type->IsMeteor && !type->IsFlamingGuy && (type->Warhead == NULL || type->Warhead->IsFire)
		&& strcmp(type->IniName, "INVISO") != 0;
}


struct SiloLookState
{
	float Share = 0.0f;
	float Level = 0.0f;
	int Blue = 0;
	float DisplayedFill = 0.0f;
	float DisplayedBlue = 0.0f;
	double Time = -1.0;
};

static SiloLookState const & Silo_Look(BuildingClass const & owner)
{
	static std::unordered_map<unsigned, SiloLookState> states;
	static unsigned session = 0;
	unsigned const serial = ShaderFX::Session_Serial();
	if (session != serial) {
		states.clear();
		session = serial;
	}
	double const now = RenderInterp::Game_Seconds();
	SiloLookState & state = states[unsigned(owner.Fetch_ID())];
	if (state.Time == now && state.Time >= 0.0) return state;

	using namespace GpuMeshBuilding::SiloFillMath;
	int const total = owner.Storage.Get_Total_Amount();
	int blue = 0;
	for (int i = 0; i < Tiberiums.Count(); ++i) {
		if (Is_Blue_Tiberium_Type(Tiberiums[i])) blue += owner.Storage.Get_Amount(i);
	}
	float const share = Fraction(blue, total);
	float const target = Fraction(total, owner.Class->Capacity);
	bool const reset = state.Time < 0.0 || now < state.Time;
	float const dt = reset ? 0.0f : float(now - state.Time);
	state.Time = now;
	state.DisplayedFill = Smooth(state.DisplayedFill, target, dt, reset);
	state.DisplayedBlue = Smooth(state.DisplayedBlue, share, dt, reset);
	state.Share = reset ? share : TibMix::Hold_Share(state.Share, share);
	state.Blue = TibMix::Target_Blue(state.Share, reset ? 0 : state.Blue);
	state.Level = reset ? float(state.Blue) : TibMix::Fade_Level(state.Level, state.Blue, dt * 1000.0f);
	return state;
}

namespace Building3D {

// Sample even when the simulation has no fill animation at low storage.
void Silo_Levels(BuildingClass const & owner, float & fill, float & blue)
{
	auto const & state = Silo_Look(owner);
	fill = state.DisplayedFill;
	blue = state.DisplayedBlue;
}


// Lets the silo be seen empty now, and fill from there.
void Silo_Empty(BuildingClass const & owner)
{
	const_cast<SiloLookState &>(Silo_Look(owner)).DisplayedFill = 0.0f;
}

} // namespace Building3D

static unsigned char const * Silo_Fill_Remap(BuildingClass const & owner, float & fill, int & remap_count)
{
	static unsigned char tables[TibMix::FILL_COUNT + 1][256];
	static bool built = false;
	if (!built) {
		for (int count = 0; count <= TibMix::FILL_COUNT; count++) {
			TibMix::Build_Fill_Remap_Count(count, tables[count]);
		}
		built = true;
	}

	auto const & state = Silo_Look(owner);
	fill = state.DisplayedFill;
	remap_count = owner.Class->IsRemappable ? std::clamp(int(state.Level + 0.5f), 0, TibMix::FILL_COUNT) : 0;
	return remap_count > 0 ? tables[remap_count] : nullptr;
}


// The GPU samples both frames with the same texture coordinates.
static void Normalize_Silo_Crops(tc32::Tc32File & file)
{
	int left = INT_MAX, top = INT_MAX, right = INT_MIN, bottom = INT_MIN;
	for (auto const & frame : file.frames) {
		if (frame.rgba.empty()) continue;
		left = std::min(left, int(frame.x));
		top = std::min(top, int(frame.y));
		right = std::max(right, frame.x + frame.w);
		bottom = std::max(bottom, frame.y + frame.h);
	}
	if (left >= right || top >= bottom) return;
	int const w = right - left, h = bottom - top;
	if (w > file.canvas_w * file.scale || h > file.canvas_h * file.scale || w > UINT16_MAX || h > UINT16_MAX) return;
	for (auto & frame : file.frames) {
		if (frame.rgba.empty() || (frame.w == w && frame.h == h)) continue;
		auto pad = [&](std::vector<uint8_t> & plane, int channels) {
			if (plane.empty()) return;
			std::vector<uint8_t> pixels(size_t(w) * h * channels);
			for (int y = 0; y < frame.h; ++y) {
				size_t const dst = size_t(frame.y - top + y) * w + (frame.x - left);
				std::copy_n(plane.data() + size_t(y) * frame.w * channels, frame.w * channels, pixels.data() + dst * channels);
			}
			plane.swap(pixels);
		};
		pad(frame.rgba, 4);
		pad(frame.accent, 1);
		pad(frame.emissive, 1);
		pad(frame.legacy, 1);
		frame.x = int16_t(left);
		frame.y = int16_t(top);
		frame.w = uint16_t(w);
		frame.h = uint16_t(h);
	}
}


// GPU draws keep the sprite and its scaled frames until submission, so every mix needs a stable address.
static tc32::TcSprite const * Silo_Fill_Sprite(ShapeSet const * shape, unsigned char const * remap, int remap_count)
{
	if (!Tc32_Is_Shown()) return nullptr;
	tc32::TcSprite const * source = Tc32_Sprite(shape);
	if (source == nullptr) return nullptr;

	using Key = std::tuple<std::string, int, int, unsigned, int, int>;
	static std::map<Key, tc32::TcSprite> variants;
	auto [it, fresh] = variants.try_emplace(Key(source->name, source->look, source->form, source->file.src_shp_crc32, source->file.scale, remap_count));
	tc32::TcSprite & variant = it->second;
	if (!fresh) return &variant;
	variant.name = source->name;
	variant.look = source->look;
	variant.form = source->form;
	variant.file = source->file;
	int const scale = variant.file.scale;
	for (int i = 0; i < int(variant.file.frames.size()); ++i) {
		auto & frame = variant.file.frames[i];
		if (frame.rgba.empty() || !remap) continue;
		std::vector<unsigned char> indices;
		int width = 0, height = 0, ox = 0, oy = 0;
		bool has_indices = false;
		if (i < shape->Get_Count() && Structure_Frame_Indices(shape, i, indices, width, height, ox, oy)) {
			ox += shape->Get_Width() / 2;
			oy += shape->Get_Height() / 2;
			has_indices = true;
		}
		for (int y = 0; y < frame.h; ++y) {
			for (int x = 0; x < frame.w; ++x) {
				size_t const pixel = size_t(y) * frame.w + x;
				unsigned char * rgba = frame.rgba.data() + 4 * pixel;
				int const green = rgba[1];
				if (!rgba[3]) continue;
				// GASILO_A's emissive plane separates crystals from green paint on the damaged roof.
				bool const crystal = !frame.emissive.empty() ? frame.emissive[pixel] != 0 : green > std::max(rgba[0], rgba[2]);
				if (!crystal || !has_indices || green <= std::max(rgba[0], rgba[2])) continue;
				int const sx = (frame.x + x) / scale - ox;
				int const sy = (frame.y + y) / scale - oy;
				int index = (sx >= 0 && sx < width && sy >= 0 && sy < height) ? indices[sy * width + sx] : 0;
				// HD crystal edges can extend past the indexed silhouette.
				if (index < TibMix::FILL_FIRST || index > TibMix::FILL_LAST) {
					index = TibMix::FILL_LAST - green * TibMix::FILL_COUNT / 256;
				}
				if (remap[index] != index) {
					rgba[1] = static_cast<unsigned char>((green + 2 * rgba[2]) / 3);
					rgba[2] = static_cast<unsigned char>(green);
				}
			}
		}
	}
	Normalize_Silo_Crops(variant.file);
	return &variant;
}


/***********************************************************************************************
 * AnimClass::AnimClass -- The constructor for animation objects.                              *
 *                                                                                             *
 *    This routine is used as the constructor of animation objects. It initializes and adds    *
 *    the animation object to the display and logic systems.                                   *
 *                                                                                             *
 * INPUT:   animnum  -- The animation number to start.                                         *
 *                                                                                             *
 *          coord    -- The location of the animation.                                         *
 *                                                                                             *
 *          timedelay-- The delay before the animation starts.                                 *
 *                                                                                             *
 *          loop     -- The number of times to loop this animation.                            *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *   08/03/1994 JLB : Added a delayed affect parameter.                                        *
 *=============================================================================================*/
AnimClass::AnimClass(AnimTypeClass const * type, Coord const & coord, int timedelay, int loop, ShapeFlags_Type flags, int zadjust) :
	BASECLASS(),
	StageClass(),
	Class((AnimTypeClass *)type),
	xObject(NULL),
	BuildingOwner(NULL),
	OwnerHouse(HOUSE_NONE),
	AlternativeDrawer(NULL),
	AlternativeBrightness(NORMAL_LIGHT),
	ZAdjust(AnimStyle::Resolve_ZAdjust(zadjust, (type != NULL) ? type->ZAdjust : 0)),
	YSortAdjust(0),
	FlamingGuyCoords(COORD_NONE),
	FlamingGuyRetries(0),
	IsBuildingAnim(false),
	Bounce(),
	Loops(1),
	IsBouncing(false),
	IsAttachedToCell(false),
	IsToDeleteOnOverpass(false),
	IsInert(false),
	IsFogged(false),
	IsFlamingGuyEnd(false),
	IsToDelete(false),
	IsBrandNew(true),
	IsInvisible(false),
	IsDisabled(false),
	Delay(timedelay),
	Accum(1),
	TranslucencyLevel(0),
	ShapeFlags(flags),
	DamageStage(),
	MiddleFrameZeroFired(false),
	LastMiddleEventFrame(-1)
{
	if (!AnimCreate::Has_Valid_Type(Class)) {
		IsActive = false;
		IsToDelete = true;
		return;
	}

	Create_ID();
	Sync_Record_Anim(*this, coord, _ReturnAddress());
	Anims.Add(this);
	IsActive = true;

	YSortAdjust = Class->YSortAdjust;

	// A demand loaded type takes its lengths from its picture, so the picture is fetched here and not at the first drawing.
	Class->Get_Image_Data();

	if (Class->Stages == -1) {
		ShapeSet const * shape = (ShapeSet const *)Class->Get_Image_Data();
		Class->Stages = (shape != NULL) ? AnimStyle::Usable_Frame_Count(shape->Get_Count(), Class->IsShadow) : 0;
	}
	if (Class->LoopEnd == -1) {
		Class->LoopEnd = Class->Stages;
	}
	int delay = Class->Delay;
	if (Class->RandomRateMin != 0 || Class->RandomRateMax != 0) {
		if (Class->RandomRateMin <= Class->RandomRateMax) {
			delay = Random_Pick(Class->RandomRateMin, Class->RandomRateMax);
		}
	}
	if (Class->IsNormalized) {
		Set_Rate(Options.Normalize_Delay(delay));
	} else {
		Set_Rate(delay);
	}

	Set_Stage(0);

	if (AnimStyle::Uses_Flight_Level(Class->IsGroundLayer, Class->Layer)) {
		Height = Rule->FlightLevel;
	} else {
		HeightAGL = 0;
	}

	if (Class->IsReverse) {
		Set_Stage(Class->LoopEnd);
		Set_Step(-Fetch_Step());
	}

	if (!Class->IsBouncer && !Class->IsMeteor) {
		BASECLASS::Unlimbo(coord);
	} else {
		IsBouncing = true;
		if (Class->IsMeteor) {
			Vector3 velocity((abs(Scen->RandomNumber) % MapRules::Divisor(int(Class->MaxXYVel * 2))) - Class->MaxXYVel,
							(abs(Scen->RandomNumber) % MapRules::Divisor(int(Class->MaxXYVel * 2))) - Class->MaxXYVel, Class->MinZVel);

			if (velocity.X < -velocity.Y) {
				velocity.X = -velocity.X;
				velocity.Y = -velocity.Y;
			}

			int time = 70 - abs(Scen->RandomNumber() % 20);
			int x = coord.X - time * velocity.X;
			int y = coord.Y - time * velocity.Y;
			int z = coord.Z - time * velocity.Z;
			Coord ucoord(x, y, z);
			BASECLASS::Unlimbo(ucoord);
			Bounce.Init(Center_Coord(), Class->Elasticity, 1.4f, 0.0, velocity, 0.0);
		} else {
			BASECLASS::Unlimbo(coord);
			Coord center = Center_Coord() + Coord(0, 0, 10);
			int r1 = Scen->RandomNumber, r2 = Scen->RandomNumber, r3 = Scen->RandomNumber;
			float x = (abs(r3) % MapRules::Divisor(int(Class->MaxXYVel * 2))) - Class->MaxXYVel;
			float y = (abs(r2) % MapRules::Divisor(int(Class->MaxXYVel * 2))) - Class->MaxXYVel;
			float z = (abs(r1) % MapRules::Divisor(int(Class->MaxZVel - Class->MinZVel + 1.0))) + Class->MinZVel;

			Vector3 velocity(x, y, z);
			Bounce.Init(center, Class->Elasticity, 1.4f, 0.0, velocity, 0.0);
		}
	}

	/*
	**	Drop zone smoke always reveals the map around itself.
	*/
	if (Class == Rule->FlareAnim) {
		Map.Sight_From(coord, Rule->DropZoneRadius / CELL_LEPTON_W, PlayerPtr, false);
	}

	loop = std::max(loop, 1) * Class->Loops;
	Loops = loop;
	Loops = std::max<int>(Loops, 1);
	DamageStage.Set_Stage(0);
	DamageStage.Set_Rate(AnimExt::Effective_Damage_Delay(Class->DamageRate, Fetch_Rate()));

	/*
	**	If the animation starts immediately, then play the associated sound effect now.
	*/
	if (!Delay) {
		Start();
	}
}


/// <summary>
/// Constructs a blank animation object.
/// This constructor serves the load system, which creates an empty animation through the
/// class factory and then fills it in from the save game. The animation joins the master
/// animation list but has no type and is nowhere on the map.
/// </summary>
AnimClass::AnimClass(void) :
	BASECLASS(),
	Class(NULL),
	xObject(NULL),
	BuildingOwner(NULL),
	OwnerHouse(HOUSE_NONE),
	Loops(1),
	IsToDelete(false),
	IsBrandNew(true),
	IsInvisible(false),
	IsDisabled(false),
	Delay(0),
	Accum(0),
	AlternativeDrawer(NULL),
	AlternativeBrightness(NORMAL_LIGHT),
	ZAdjust(0),
	YSortAdjust(0),
	IsBuildingAnim(false),
	IsBouncing(false),
	IsAttachedToCell(false),
	IsToDeleteOnOverpass(false),
	DamageStage(),
	MiddleFrameZeroFired(false),
	LastMiddleEventFrame(-1)
{
	Anims.Add(this);
	IsActive = true;
}


/***********************************************************************************************
 * AnimClass::~AnimClass -- Destructor for anim objects.                                       *
 *                                                                                             *
 *    This destructor handles removing the animation object from the system. It might require  *
 *    informing any object this animation is attached to that it is no longer attached.        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/29/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
AnimClass::~AnimClass(void)
{
	Detach_This_From_All(this, true);
	InfantryPhysicsFX::Stock_Body_Gone(Fetch_ID());
	if (GameActive) {

		/*
		**	If this anim is attached to another object
		**	then check to see if this is the last anim attached to it. If this
		**	is the case, then inform the object that it is no longer attached to
		**	an animation.
		*/
		if (xObject != NULL) {
			ObjectClass * to = xObject;

			/*
			**	Scan for any other animations that are attached to the object that
			**	this animation is attached to. If there are no others, then inform the
			**	attached object of this fact.
			*/
			int index;
			for (index = 0; index < Anims.Count(); index++) {
				if (Anims[index] != this && Anims[index]->xObject == xObject) break;
			}

			/*
			**	Tell the object that it is no longer being damaged.
			*/
			if (index == Anims.Count()) {
				to->Fire_Out();
				to->IsAnimAttached = false;
			}
			xObject = NULL;
		}
		BuildingOwner = NULL;
		Limbo();
	}

	AbstractTypePtrTracker.Delete(this);

	if (AnimCreate::Has_Valid_Type(Class)) {
		Class->Free_Image();
	}

	xObject = NULL;
	BuildingOwner = NULL;
	Class = 0;

	if (Fetch_ID() == -2) {
		MoveFlashes.Delete(this);
	} else {
		Anims.Delete(this);
	}
}


/***********************************************************************************************
 * Anim_From_Name -- Given a name, this finds the corresponding anim type.                     *
 *                                                                                             *
 *    This routine will convert the supplied ASCII name into the animation type that it        *
 *    represents.                                                                              *
 *                                                                                             *
 * INPUT:   name  -- Pointer to the ASCII name to convert.                                     *
 *                                                                                             *
 * OUTPUT:  Returns with the animation type that matches the name specified. If no match could *
 *          be found, then ANIM_NONE is returned.                                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/06/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
AnimType Anim_From_Name(char const * name)
{
	if (name == NULL) return(ANIM_NONE);

	if (strcmpi(name, "<none>") == 0 || strcmpi(name, "none") == 0) return(ANIM_NONE);

	for (AnimType anim = ANIM_FIRST; anim < AnimTypes.Count(); anim++) {
		if (stricmp(AnimTypes[anim]->IniName, name) == 0) {
			return(anim);
		}
	}
	return(ANIM_NONE);
}


/***********************************************************************************************
 * Shorten_Attached_Anims -- Reduces attached animation durations.                             *
 *                                                                                             *
 *    This routine is used to reduce the amount of time any attached animations will process.  *
 *    Typical use of this is when an object is on fire and the object should now be destroyed  *
 *    but the attached animations are to run until completion before destruction can follow.   *
 *    This routine will make the animation appear to run its course, but in as short of time   *
 *    as possible. The shortening effect is achieved by reducing the number of times the       *
 *    animation will loop.                                                                     *
 *                                                                                             *
 * INPUT:   obj   -- Pointer to the object that all attached animations will be processed.     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/11/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void Shorten_Attached_Anims(ObjectClass * obj)
{
	if (obj != NULL) {
		for (int index = 0; index < Anims.Count(); index++) {
			AnimClass * anim = Anims[index];

			if (anim->xObject == obj) {
				anim->Loops = 0;
			}
		}
	}
}


/***********************************************************************************************
 * AnimClass::Sort_Y -- Returns with the sorting coordinate for the animation.                 *
 *                                                                                             *
 *    This routine is used by the sorting system. Animations that are located in the ground    *
 *    layer will be sorted by this the value returned from this function.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the sort coordinate to use for this animation.                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *   12/15/1994 JLB : Handles flat anims (infantry decay anims).                               *
 *=============================================================================================*/
int AnimClass::Sort_Y(void) const
{
	return(BASECLASS::Sort_Y() + YSortAdjust);
}


/***********************************************************************************************
 * AnimClass::Center_Coord -- Determine center of animation.                                   *
 *                                                                                             *
 *    This support function will return the "center" of the animation. The actual coordinate   *
 *    of the animation may be dependant on if the the animation is attached to an object.      *
 *    In such a case, it must factor in the object's location.                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the coordinate of the center of the animation. The coordinate is in real   *
 *          game coordinates -- taking into consideration if the animation is attached.        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/19/1994 JLB : Created.                                                                 *
 *   02/02/1996 JLB : Coordinate based on visual center of object.                             *
 *=============================================================================================*/
Coord AnimClass::Center_Coord(void) const
{
	if (xObject != NULL) {
		return(xObject->Center_Coord() + BASECLASS::Center_Coord());
	}
	return(BASECLASS::Center_Coord());
}


/***********************************************************************************************
 * AnimClass::Render -- Draws an animation object.                                             *
 *                                                                                             *
 *    This is the working routine that renders the animation shape. It gets called once        *
 *    per animation per frame. It needs to be fast.                                            *
 *                                                                                             *
 * INPUT:   bool; Should the animation be rendered in spite of render flag?                    *
 *                                                                                             *
 * OUTPUT:  bool; Was the animation rendered?                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool AnimClass::Render(Rect & rect, bool forced, bool extras_only) const
{
	if (Delay) return(false);
	return(BASECLASS::Render(rect, forced, extras_only));
}


/***********************************************************************************************
 * AnimClass::Draw_It -- Draws the animation at the location specified.                        *
 *                                                                                             *
 *    This routine is used to render the animation object at the location specified. This is   *
 *    how the map imagery gets updated.                                                        *
 *                                                                                             *
 * INPUT:   x,y      -- The pixel coordinates to draw the animation at.                        *
 *                                                                                             *
 *          window   -- The to base the draw coordinates upon.                                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/24/1994 JLB : Created.                                                                 *
 *   05/19/1995 JLB : Added white translucent effect.                                          *
 *=============================================================================================*/
BuildingClass * AnimClass::Building_Owner(void) const
{
	if (BuildingOwner != NULL) {
		return(BuildingOwner);
	}
	if (IsBuildingAnim && xObject != NULL && xObject->RTTI == RTTI_BUILDING) {
		return(static_cast<BuildingClass *>(xObject));
	}
	return(NULL);
}


static ShapeSet const * Load_Nod_Barracks_Flag(bool white_ink)
{
	static ShapeSet const * _shapes[2] = { NULL, NULL };
	static bool _loaded[2] = { false, false };

	int const slot = white_ink ? 1 : 0;
	if (!_loaded[slot]) {
		_loaded[slot] = true;
		char const * const file = BarracksFlagLogic::Nod_Flag_File(white_ink);
		ShapeSet const * const shape = HdPictures::Kept(file, [](ShapeSet const * read, size_t size) {
			return TurretSinkLogic::Shape_File_Fits(read, size,
				BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::FLAG_FRAMES);
		});
		if (shape != NULL) {
			Tc32_On_Shp_Loaded(file, shape);
		}
		_shapes[slot] = shape;
	}
	return(_shapes[slot]);
}


// Presentation only: swaps the GDI Barracks flag (GAPILE_C / GAPILE_CD) to Nod art when a Nod house owns it.
static ShapeSet const * Barracks_Flag_Shape(AnimClass const & anim, BuildingClass const * building_owner)
{
	if (anim.Class == NULL || !BarracksFlagLogic::Is_Barracks_Flag_Anim(anim.Class->IniName, anim.Class->Graphic_Name())) {
		return(NULL);
	}
	HouseClass const * house = (building_owner != NULL) ? building_owner->House : NULL;
	if (house == NULL && anim.OwnerHouse != HOUSE_NONE && static_cast<unsigned>(anim.OwnerHouse) < static_cast<unsigned>(Houses.Count())) {
		house = Houses[anim.OwnerHouse];
	}
	if (house == NULL || house->Class == NULL) {
		return(NULL);
	}
	bool const neutral_or_special = house->Class->House == HOUSE_NEUTRAL || house->Class->Side == SIDE_CIVILIAN
		|| (house->Class->IniName[0] != '\0'
			&& (stricmp(house->Class->IniName, "Neutral") == 0 || stricmp(house->Class->IniName, "Special") == 0));
	bool const mutant = house->Class->House == HOUSE_MUTANT || house->Class->Side == SIDE_MUTANT;
	bool const nod = house->ActLike == HOUSE_BAD || house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD;
	if (!BarracksFlagLogic::Use_Nod_Flag(neutral_or_special, mutant, nod)) {
		return(NULL);
	}

	bool white_ink = false;
	if (house->Scheme >= 0 && house->Scheme < ColorSchemes.Count() && ColorSchemes[house->Scheme] != NULL) {
		RGBClass const colour = ColorSchemes[house->Scheme]->HSV;
		white_ink = GarrisonLook::Art_White_Ink(colour.Get_Red(), colour.Get_Green(), colour.Get_Blue());
	}
	ShapeSet const * shape = Load_Nod_Barracks_Flag(white_ink);
	if (shape == NULL && white_ink) {
		shape = Load_Nod_Barracks_Flag(false);
	}
	return(shape);
}


void AnimClass::Draw_It(Point2D const & anim_point, Rect const & cliprect) const
{
	// The dirt shader draws the dig effect on GPU frames; the animation object itself still runs.
	if (Class != NULL && Rule != NULL && Class == Rule->Dig && ShaderFX::Replaces_Dig_Anim()) {
		return;
	}

	// The shader wake of a hull, hover or levitating craft (and orphan WAKE1/WAKE2 ripples) replaces the classic sprite on GPU frames; the animation still runs.
	if (ShaderFX::Replaces_Wake_Anim(*this)) {
		return;
	}

	// A dead soldier's own body is drawn in its place (infantryphysicsfx.h), or it shows where a blast has thrown him.
	Coord lies;
	InfantryPhysicsFX::StockBody const body = InfantryPhysicsFX::Stock_Body(Fetch_ID(), lies);
	if (body == InfantryPhysicsFX::StockBody::Hidden) {
		return;
	}
	bool const thrown = body == InfantryPhysicsFX::StockBody::Moved;

	// An explosion or a fire at a machine or a structure comes as far forward as its near side, or that would hide it.
	bool const needs_cover = Class != NULL && !Class->IsFlat && !IsBuildingAnim;
	Coord const covered_at = thrown ? lies : Center_Coord();
	int const veh_nearer = needs_cover ? Vehicle3D::Cover(covered_at) : 0;
	int const bldg_nearer = needs_cover ? Building3D::Cover(covered_at, xObject) : 0;
	int const eff_zadjust = BuildingCover::Effective_ZAdjust(ZAdjust, veh_nearer, bldg_nearer);
	int const nearer = ZAdjust - eff_zadjust;

	// GPU world view: the sign over a crate that has been picked up is a model that moves as the picture does (sign3d.h).
	if (Sign3D::Draw(*this, anim_point, cliprect, nearer)) {
		return;
	}

	// GPU world view: a fire is a shader flame sized and timed from the frame it replaces (shaderfx.cpp); the animation still runs.
	if (Class != NULL && !IsBuildingAnim && Class->DetailLevel <= Options.DetailLevel && (!IsFogged || !Class->IsShouldFogRemove)
		&& ShaderFX::Flame_Anim(*this, eff_zadjust)) {
		return;
	}

	// A small-arms hit on the ground is a shader puff and pock mark on GPU frames; the animation still runs.
	if (DamageFX::Replaces_Hit_Anim(*this)) {
		return;
	}

	// A flat firing flash is the shader's directional muzzle flash and barrel smoke on GPU frames; the animation still runs.
	if (ShaderFX::Replaces_Muzzle_Anim(*this)) {
		return;
	}

	// A Hover MLRS rocket's smoke trailer is replaced by the shader's ribbon plume on GPU frames; the animation still runs.
	if (ShaderFX::Replaces_Trailer_Anim(*this)) {
		return;
	}

	BuildingClass * building_owner = Building_Owner();
	bool const nod_dish = Building3D::Enabled() && Building3D::Is_Radar_Dish(*this);
	if (nod_dish && building_owner == NULL) {
		Cell const cell = Center_Coord().As_Cell();
		if (Map.Is_Valid(cell)) {
			BuildingClass * candidate = Map[cell].Cell_Building();
			if (candidate != NULL && candidate->Class != NULL && stricmp(candidate->Class->Graphic_Name(), "NARADR") == 0) {
				building_owner = candidate;
			}
		}
	}
	if (IsBuildingAnim && Class != nullptr && FoundryArt::Replaces(building_owner, Class->IniName)) {
		return;
	}
	if (IsBuildingAnim && building_owner != NULL && MainWindow && !Debug_Map && building_owner->Visual_Character() == VISUAL_HIDDEN) {
		return;
	}
	if (Class != NULL && TechFlagLogic::Is_Armory_Flag_Anim(Class->IniName, Class->Graphic_Name())
		&& Tech_Flag_Replaces_Armory_Anim(building_owner)) {
		return;
	}

	// GPU world view: an upgrade just installed comes down onto its place, fading in (structfx.h).
	int drop_px = 0;
	float drop_opacity = 1.0f;
	bool dropping = IsBuildingAnim && building_owner != NULL && StructFX::Upgrade_Pose(*this, *building_owner, drop_px, drop_opacity);
	// Sell mode: the upgrade a click would sell alone rises a little and dims in a slow pulse (upgradesell.h; render only).
	if (IsBuildingAnim && building_owner != NULL && UpgradeSell::Mark(*this, *building_owner, drop_px, drop_opacity)) {
		dropping = true;
	}
	if (dropping && drop_opacity <= 0.0f) {
		return;
	}
	// GPU world view: the refinery's flame is a shader flame that follows this animation's frames (structfx.h).
	if (IsBuildingAnim && building_owner != NULL && StructFX::Replaces_Anim(*this, *building_owner)) {
		return;
	}
	// Deployed 3D vehicle models draw their own active overlay (LPST dish lamp, MSTL drum glow, DLIMP lens, GAICBM missile/ladder).
	if (IsBuildingAnim && building_owner != NULL && Vehicle3D::Hides_Building_Anim(*this, *building_owner)) {
		return;
	}
	bool const generator_charge = Class != nullptr && stricmp(Class->IniName, "GAFIRE_C") == 0;
	bool const mesh_overlay = (IsBuildingAnim || nod_dish || generator_charge) && building_owner != NULL && Building3D::Hides_Building_Anim(*this, *building_owner);
	if (mesh_overlay) {
		return;
	}
	// The firing flash of a machine drawn as a 3D model sits on the model's muzzle, at the depth it had (vehicle3d.h).
	Point2D const to_muzzle = Vehicle3D::Flash_Shift(*this);
	Point2D point(anim_point.X + to_muzzle.X, anim_point.Y - drop_px + to_muzzle.Y);
	int drop_depth = StructFxMath::Drop_Depth_Px(drop_px) + to_muzzle.Y - ((to_muzzle.X == 0 && to_muzzle.Y == 0) ? nearer : 0);
	if (thrown) {
		Coord const at = Center_Coord();
		point += TacticalMap->Coord_To_Pixel_Absolute(lies) - TacticalMap->Coord_To_Pixel_Absolute(at);
		drop_depth += TacticalMap->Z_Lepton_To_Pixel(at.Z) - TacticalMap->Z_Lepton_To_Pixel(lies.Z);
	}
	// A dead body is drawn level, so on a slope it comes a height level forward, or the ground would cover most of it.
	if (GpuSprite_Skip_Cpu && !IsBuildingAnim && Class != NULL && Rule != NULL && Rule->DeadBodies.Is_In_List(Class)
		&& Map[thrown ? lies : Center_Coord()].Ramp > 0) {
		drop_depth -= LEVEL_PIXEL_H;
	}

	// Drop Pod opened on the ground: draw the 3D pod while still letting ShaderFX render crater scorch/dust.
	bool const pod_open = Rule != NULL && Class != NULL && Rule->DropPod.Is_In_List(Class)
		&& Vehicle3D::Draw_Drop_Pod_Open(*this, anim_point, cliprect);

	// GPU world view: smoke/steam, water splash, orphan wake, Firestorm wall/air, Ion, EMP, shock ring,
	// drop-pod landing, Tiberium twinkle, blossom spore, vein attack, and explosion/impact sprites are replaced by shaders.
	if (ShaderFX::Replaced_Anim(*this, ZAdjust - nearer)) {
		return;
	}
	if (pod_open) {
		return;
	}

	// Render only: what a building's animation is drawn with, which the HD artwork may have a picture of its own for (hdpictures.h).
	HdPictures::Shown shown;
	SignInterference::Playback sign_playback{};
	if (IsBuildingAnim && building_owner != NULL && Class != NULL) {
		shown = SignPicture::Shown_Now(*this, building_owner, sign_playback);
	} else if (Class != NULL && (Class->IsNeonFlicker || Class->IsScreenNoise) && !Class->IsWeatherForecast && !IsDisabled) {
		if (ShapeSet const * const raw_shape = static_cast<ShapeSet const *>(Get_Image_Data())) {
			int const usable = AnimStyle::Usable_Frame_Count(raw_shape->Get_Count(), Class->IsShadow);
			SignInterference::LoopBounds const loop_bounds = SignInterference::Resolve_Loop_Bounds(
				Class->Start, Class->Stages, Class->LoopStart, Class->LoopEnd, usable);
			bool const reduce_flashes = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
			Coord const ac = Render_Coord();
			uint32_t const inst_hash = SignInterference::Instance_Hash(static_cast<int>(Class->HeapID), static_cast<int>(Class->HeapID), ac.X, ac.Y, ac.Z);
			sign_playback = SignInterference::Evaluate_Playback(
				Class->IsNeonFlicker, Class->IsScreenNoise, true, loop_bounds.First, loop_bounds.Last,
				RenderInterp::Game_Seconds(), inst_hash, reduce_flashes);
		}
	}

	// A pure lamp/blinker ambient overlay goes dark with its structure on low power or EMP (render only).
	if (IsBuildingAnim && building_owner != NULL && Class != NULL) {
		bool hide_light = true;
		for (int slot = 0; slot < BANIM_COUNT; slot++) {
			if (building_owner->Anims[slot] == this && (!BuildingClass::Is_Ambient_Anim_Slot(slot)
				|| slot == BANIM_UPGRADE_ONE || slot == BANIM_UPGRADE_TWO || slot == BANIM_UPGRADE_THREE)) {
				hide_light = false;
				break;
			}
		}
		if (hide_light && Gpu_Building_Is_Quarantined(building_owner)) {
			// Blue-Zone quarantine blackout shuts off all civilian ambient neon/sign ActiveAnims.
			return;
		}
		bool const emp_sign_active = (Class->IsScreenNoise || Class->IsNeonFlicker) && building_owner->StunDuration > 0;
		if (hide_light && !emp_sign_active && building_owner->Lights_Dark()) {
			if (Structure_Overlay_Is_Light(shown.Shape, shown.First, shown.Last)
				&& Structure_Frame_Is_Lamp_Sprite(shown.Shape, shown.Frame)) {
				return;
			}
		}
	}

	/*
	 * GPU world view: a cloaked or fading building's animations are part of its one stealth
	 * silhouette (cloak.h Gpu_Building_Group_Begin; nothing on any other frame).
	 */
	struct CloakGroupScope {
		int Token;
		~CloakGroupScope() { StealthEngineClass::Gpu_Building_Group_End(Token); }
	} const cloak_scope{ (IsBuildingAnim && building_owner != NULL) ? StealthEngineClass::Gpu_Building_Group_Begin((TechnoClass const *)building_owner) : 0 };
	(void)cloak_scope;

	// GPU world view: the material pass places a building's animation on its building, as it writes no depth (gpusprite.h).
	// A piece still coming down (or lifted by the sell mark) is outside its building and is lit as an untagged animation.
	struct BldAnimScope {
		bool Set;
		~BldAnimScope() {
			if (Set) {
				GpuSprite_Set_Building_Anim(false);
			}
		}
	} const bld_anim_scope{ (GpuSprite_Skip_Cpu && IsBuildingAnim && building_owner != NULL && !dropping) ? (GpuSprite_Set_Building_Anim(true), true) : false };
	(void)bld_anim_scope;

	struct SignDeferScope {
		bool Defer = false;
		bool Paced = false;
		bool Glow = false;
		SignDeferScope(AnimClass const & anim, BuildingClass const * owner, HdPictures::Shown const & shown, SignInterference::Playback const & play)
		{
			if (!(GpuSprite_Skip_Cpu && !Debug_Map && anim.IsBuildingAnim && owner != NULL && anim.Class != NULL
				&& SignPicture::Is_Panel(*anim.Class) && Building3D::Stands_In(*owner))) {
				return;
			}
			bool in_sign_slot = false;
			for (int const s : { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR }) {
				if (owner->Anims[s] == &anim) {
					in_sign_slot = true;
					break;
				}
			}
			if (!in_sign_slot) {
				return;
			}
			if (SignSheet::Takes(shown.Shape, shown.First, shown.Last)) {
				int next_frame = -1;
				if (play.Active && play.NextFrame >= 0 && play.NextFrame != shown.Frame) {
					next_frame = play.NextFrame;
				} else if (shown.Last > shown.First) {
					next_frame = (shown.Frame + 1 <= shown.Last) ? (shown.Frame + 1) : shown.First;
				}
				GpuSprite_Set_Sign_Defer(true, next_frame);
				Defer = true;
			} else if (SignSheet::Room_Held()) {
				GpuSprite_Set_Sign_Paced(true);
				Paced = true;
			}
			// Match the sign sheet's self-lit brightness at night (gpumesh_sign.sh) via the sprite path's glow channel
			// so a waiting stand-in does not jump from blue wall lighting to glowing neon when the sheet arrives.
			bool const dark_lamps = (owner->Lights_Dark() || Gpu_Building_Is_Quarantined(owner)) && owner->StunDuration <= 0;
			if (!dark_lamps) {
				float const night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
				float const storm = std::clamp(IonStormClass::Render_Storm_Darkness(), 0.0f, 1.0f);
				float const level = GpuMeshBuilding::Night_Window_Weight(night, storm, false, true, Options.BuildingNightLights)
					* (owner->StunDuration > 0 ? 1.0f : std::clamp(Gpu_Building_Glow_Level(owner), 0.0f, 1.0f));
				float const zero_lift[3] = { 0.0f, 0.0f, 0.0f };
				GpuSprite_Set_Glow(zero_lift, 1.28f * level, level, false);
				Glow = true;
			}
		}
		~SignDeferScope() {
			if (Defer) {
				GpuSprite_Set_Sign_Defer(false);
			}
			if (Paced) {
				GpuSprite_Set_Sign_Paced(false);
			}
			if (Glow) {
				GpuSprite_Set_Glow(nullptr, 0.0f, 0.0f);
			}
		}
		SignDeferScope(SignDeferScope const &) = delete;
		SignDeferScope & operator=(SignDeferScope const &) = delete;
	} const sign_defer_scope(*this, building_owner, shown, sign_playback);
	(void)sign_defer_scope;

	// GPU world view: the GDI Tech Center's dome animation is glass (spritefx.cpp).
	struct DomeFxScope {
		bool Tagged;
		~DomeFxScope() { SpriteFx_Clear(Tagged); }
	} const dome_scope{ IsBuildingAnim && building_owner != NULL
		&& SpriteFx_Tag_Dome_Anim(*building_owner, static_cast<ShapeSet const *>(Get_Image_Data())) };
	(void)dome_scope;

	// GPU world view: an explosion fireball burns brighter from its own art and cools toward smoke (shaderfx.cpp).
	struct ExplosionFxScope {
		bool Tagged;
		~ExplosionFxScope() { SpriteFx_Clear(Tagged); }
	} const explosion_scope{ !IsBuildingAnim && (ShaderFX::Tag_Fire_Anim(*this) || ShaderFX::Tag_Explosion_Anim(*this) || ShaderFX::Tag_Energy_Death_Anim(*this)) };
	(void)explosion_scope;

	// GPU world view: city broadcast screens (CRT static/glitch) & neon signage (ballast flicker + calm night micro-life).
	struct SignFxScope {
		bool Tagged;
		~SignFxScope() { SpriteFx_Clear(Tagged); }
	} const sign_fx_scope{ [&]() {
		if (dome_scope.Tagged || explosion_scope.Tagged) {
			return false;
		}
		float mode = 0.0f, packed = 0.0f, seed = 0.0f;
		if (!SignPicture::Unrest(*this, building_owner, mode, packed, seed)) {
			return false;
		}
		SpriteFx_Ensure_Frame();
		GpuSprite_Set_Fx(GPU_FX_SIGN_FX, mode, packed, seed);
		return true;
	}() };
	(void)sign_fx_scope;

	// GPU world view: a building's animation holds its baked glowing pixels at its owner's glow level (tactical.cpp).
	struct GlowScope {
		bool Set;
		~GlowScope() {
			if (Set) {
				GpuSprite_Set_Emissive(0.0f);
				GpuSprite_Set_Dark_Lamps(false);
			}
		}
	} const glow_scope{ [&]() {
		if (!(GpuSprite_Skip_Cpu && IsBuildingAnim && building_owner != NULL)) return false;
		bool dark_lamps = false;
		if (building_owner->IsActive && !building_owner->IsInLimbo && building_owner->IsDown && building_owner->Class != NULL
			&& !building_owner->Class->IsInvisibleInGame && !building_owner->Class->IsWall && (building_owner->Lights_Dark() || Gpu_Building_Is_Quarantined(building_owner))) {
			dark_lamps = true;
			GpuSprite_Set_Dark_Lamps(true);
		}
		float const level = Gpu_Building_Glow_Level(building_owner);
		if (level <= 0.0f) return dark_lamps;
		// Only a lamp-sized frame glows by day; a larger one's emissive pixels are lit windows and highlights.
		GpuSprite_Set_Emissive(level, Structure_Frame_Is_Lamp_Sprite(shown.Shape, shown.Frame));
		return true;
	}() };
	(void)glow_scope;

	// GPU world view: building animations (excluding fire/smoke/damage) inherit parent building weathering, heat, damage and cliff sun-shade.
	bool const building_part_anim = GpuSprite_Skip_Cpu && IsBuildingAnim && Class != NULL && !IsAttachedToCell
		&& !Class->IsTranslucent && Class->Translucency == 0 && TranslucencyLevel == 0
		&& !Class->IsFlameThrower && !Class->IsScorcher && !Class->IsCraterForming && !Class->IsFlamingGuy && Class->Damage <= 0.0
		&& (Rule == NULL || (Class != Rule->SmallFire && Class != Rule->LargeFire
			&& Class != Rule->OnFire.Pick(0) && Class != Rule->OnFire.Pick(1) && Class != Rule->OnFire.Pick(2)))
		&& (ShapeFlags & (SHAPE_DARKEN | SHAPE_TRANSLUCENT25 | SHAPE_TRANSLUCENT50 | SHAPE_TRANSLUCENT75)) == 0;
	WeatheringState anim_wx;
	bool apply_anim_wx = false;
	if (building_part_anim) {
		if (building_owner != NULL) {
			anim_wx = Gpu_Weathering_For(building_owner);
			if (anim_wx.active) {
				// Upright gantry/turret/dish anims (e.g. GADEPT_C1..C3 on a Flat=yes pad) use upright snow unless the anim itself is Flat=yes.
				anim_wx.flat_pad = Class->IsFlat;
				// A settling upgrade keeps the rows of its place, not the roof's, while it is drawn above it.
				anim_wx.top -= drop_px;
			}
		} else {
			anim_wx = Gpu_Weathering_For_Overlay(Class->IsFlat);
		}
		apply_anim_wx = anim_wx.active;
	}
	WeatheringScope const anim_weather_scope(anim_wx, apply_anim_wx);
	(void)anim_weather_scope;

	struct AnimDamageScope {
		bool Applied;
		~AnimDamageScope() { DamageFX::End(Applied); }
	} const anim_damage_scope{ building_part_anim && building_owner != NULL && DamageFX::Begin(building_owner) };
	(void)anim_damage_scope;

	struct AnimSunShadeScope {
		bool Applied;
		~AnimSunShadeScope() {
			if (Applied) {
				GpuSprite_Set_Sun_Shade(0.0f);
			}
		}
	} const anim_sun_scope{ building_part_anim && building_owner != NULL && Gpu_Sun_Shade_Begin(building_owner->Center_Coord()) };
	(void)anim_sun_scope;

	/*
	**	Stock TS culls an animation whose art DetailLevel exceeds the player's visual detail
	**	setting. That hides about half of the building animations (power plant turbines,
	**	factory/refinery/silo lights, helipad beacons...) at Low detail, leaving the bare body
	**	frame so the structure looks frozen. A building's own animations are a handful of
	**	sprites per structure and cost nothing on modern hardware, so they are always shown;
	**	detail culling still applies to effects such as explosions and smoke.
	*/
	bool detail_ok = IsBuildingAnim || Class->DetailLevel <= Options.DetailLevel;

	if (!IsInvisible && detail_ok && (!IsFogged || !Class->IsShouldFogRemove)) {
		// The crystals of a large blue Tiberium overlay are the model of the blue Tiberium tree.
		if (Tiberium3D::Is_Large_Crystal(Class) && !IsBuildingAnim
			&& Tiberium3D::Draw_Monolith(Map[Render_Coord().As_Cell()], point, cliprect, ZAdjust - TacticalMap->Z_Lepton_To_Pixel(Height) - 1)) {
			return;
		}

		BStart(BENCH_ANIMS);
		ShapeSet const * shapefile = (shown.Shape != NULL) ? shown.Shape : (ShapeSet const *)Get_Image_Data();
		ShapeSet const * const man_sheet = Class->IsFlamingGuy ? Infantry_Anim_Sheet(*Class) : Infantry_Corpse_Sheet(*this);
		if (man_sheet != NULL) shapefile = man_sheet;
		if (ShapeSet const * const flag_sheet = Barracks_Flag_Shape(*this, building_owner)) {
			shapefile = flag_sheet;
		}

		if (shapefile != NULL) {
			ShapeFlags_Type flags = ShapeFlags;
			int shapenum = (shown.Shape != NULL) ? shown.Frame : (sign_playback.Active ? sign_playback.Frame : Class->Start + Fetch_Stage());
			if (Class->IsWeatherForecast && shown.Shape == NULL) {
				WeatherWord::Readout sky;
				if (IonStormClass::Weather_Readout(sky, true) && sky.Now != WeatherWord::WORD_NONE) {
					int const usable = AnimStyle::Usable_Frame_Count(shapefile->Get_Count(), Class->IsShadow);
					shapenum = WeatherForecast::Select_Frame(sky, Fetch_Stage(), usable);
				}
			}

			/*
			**	If the translucent table hasn't been determined yet, then check to see if it
			**	should use the white or normal translucent tables.
			*/
			if (Class->TranslucencyDetailLevel <= Options.DetailLevel) {
				if (Class->IsTranslucent) {
					if (TranslucencyLevel >= 15) return;
					if (Fetch_Stage() > Class->Stages * 0.6) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT75);
					} else if (Fetch_Stage() > Class->Stages * 0.4) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT50);
					} else if (Fetch_Stage() > Class->Stages * 0.2) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT25);
					}
				} else if (Class->Translucency > 0) {
					if (TranslucencyLevel >= 15) return;
					if (Class->Translucency == 25) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT25);
					} else if (Class->Translucency == 50) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT50);
					} else if (Class->Translucency == 75) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT75);
					}
				} else if (TranslucencyLevel != 0) {
					if (TranslucencyLevel > 15) return;
					if (TranslucencyLevel > 10) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT50);
					} else if (TranslucencyLevel > 5) {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT50);
					} else {
						flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT25);
					}
				}
			}

			if ((flags & SHAPE_DARKEN) == 0) {
				flags = ShapeFlags_Type(flags|SHAPE_ALPHA);
			}

			int height = HeightAGL;
			int brightness = NORMAL_LIGHT;
			ConvertClass * convert;
			TunnelRoofGpuScope roof_scope;

			if (Class->IsVeins) {
				convert = ColorSchemes[PlayerPtr->Scheme]->Converter;
				if (!Class->IsUseNormalLight) {
					brightness = Map[Render_Coord()].Display_Tile_Brightness();
				}
			} else if (IsAttachedToCell) {
				CellClass * cellptr = &Map[Render_Coord().As_Cell()];
				if (cellptr->Drawer == NULL) {
					cellptr->Init_Drawer();
				}
				LightConvertClass * base_drawer = NULL;
				int base_b, base_tb, base_ab, base_r, base_g, base_bl;
				cellptr->Pick_Gpu_Base_Drawer(base_drawer, base_b, base_tb, base_ab, base_r, base_g, base_bl);
				convert = (base_drawer != NULL) ? base_drawer : cellptr->Drawer;
				if (!Class->IsUseNormalLight) {
					brightness = base_tb;
				}
				// A tunnel roof takes its light, sun shadow and ground per pixel from the terrain's fields (tunnelroofgpu.h).
				roof_scope.Begin(*this, point, shapefile, shapenum, convert);
				convert = Class->Ground_Drawer(static_cast<LightConvertClass *>(convert));
			} else if (AlternativeDrawer != NULL) {
				convert = AlternativeDrawer;
				if (GpuSprite_Light_Frame() && IsBuildingAnim && building_owner != NULL) {
					BuildingClass const * bld = building_owner;
					if (ConvertClass * bld_conv = bld->Object_Converter()) {
						convert = bld_conv;
					}
					if (!Class->IsUseNormalLight) {
						brightness = bld->Apparent_Brightness(bld->Get_Cell_Ptr()->Display_Object_Brightness());
					}
				} else if (!Class->IsUseNormalLight) {
					brightness = AlternativeBrightness;
				}
			} else {
				convert = AnimDrawer;
				if (Class->IsAltPalette) {
					convert = ColorSchemes[0]->Converter;
					HousesType owner = OwnerHouse;
					if (owner == HOUSE_NONE && Class == Rule->Parachute && xObject != NULL && xObject->Is_Techno()) {
						if (HouseClass const * house = xObject->Owner_HouseClass()) {
							owner = house->HeapID;
						}
					}
					if (owner != HOUSE_NONE && (unsigned)owner < (unsigned)Houses.Count() && Houses[owner] != NULL) {
						int const scheme = Houses[owner]->Scheme;
						if (scheme >= 0 && scheme < ColorSchemes.Count() && ColorSchemes[scheme] != NULL && ColorSchemes[scheme]->Converter != NULL) {
							convert = ColorSchemes[scheme]->Converter;
						}
					}
				}
				if (!Class->IsUseNormalLight) {
					brightness = Map[(thrown ? lies : Render_Coord()).As_Cell()].Display_Object_Brightness();
				}
				// AnimDrawer has no light tables, which a true-colour picture needs: a soldier's sheet takes what a living one is drawn with.
				if (man_sheet != NULL) {
					bool const owned = OwnerHouse != HOUSE_NONE && (unsigned)OwnerHouse < (unsigned)Houses.Count() && Houses[OwnerHouse] != NULL;
					int const scheme = owned ? Houses[OwnerHouse]->Scheme : 0;
					ConvertClass * const lit = scheme >= 0 && scheme < ColorSchemes.Count() && ColorSchemes[scheme] != NULL ? ColorSchemes[scheme]->Converter : NULL;
					if (Tc32_Will_Draw(lit, man_sheet, shapenum, false)) {
						convert = lit;
						if (!Class->IsUseNormalLight) {
							brightness += Rule->ExtraInfantryLight;
						}
					}
				}
			}

			unsigned char const * fill_remap = nullptr;
			tc32::TcSprite const * fill_sprite = nullptr;
			bool const silo_fill = IsBuildingAnim && building_owner && building_owner->Class && building_owner->Class->IsSiloDamage
				&& building_owner->Anims[BANIM_SPECIAL_ONE] == this && !IsAttachedToCell && !Class->IsVeins;
			int fill_next = -1;
			float fill_mix = 0.0f;
			if (silo_fill) {
				float fill = 0.0f;
				int remap_count = 0;
				fill_remap = Silo_Fill_Remap(*building_owner, fill, remap_count);
				if (!AlternativeDrawer || (flags & (SHAPE_DARKEN|SHAPE_TRANSLUCENT75)) != 0) {
					fill_remap = nullptr;
					remap_count = 0;
				}
				// Each health variant has its own four stages, followed by unused shadow slots.
				int const usable = AnimStyle::Usable_Frame_Count(shapefile->Get_Count(), Class->IsShadow);
				int const first = std::clamp(Class->Start, 0, std::max(0, usable - 1));
				int const count = std::min({ 4, Class->Stages, usable - first });
				if (count > 0) {
					auto const blend = GpuMeshBuilding::SiloFillMath::Frames(fill, count);
					shapenum = first + blend.FrameA;
					fill_sprite = Silo_Fill_Sprite(shapefile, fill_remap, remap_count);
					if (GpuSprite_Skip_Cpu && fill_sprite && Tc32_Will_Draw(convert, shapefile, shapenum, false)) {
						fill_next = first + blend.FrameB;
						fill_mix = blend.Mix;
					} else if (blend.Mix >= 0.5f) {
						shapenum = first + blend.FrameB;
					}
				}
			}

			/*
			**	Draw the animation shape.
			*/
			if (IsBouncing) {
				Point2D drawpoint(point.X, point.Y + Class->YDrawOffset + TacticalMap->Z_Lepton_To_Pixel(height));
				Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum, drawpoint, cliprect, ShapeFlags_Type(SHAPE_DARKEN|SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), NULL, Class->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height));
			}

			/*
			**	GPU world view: a radar dish turns smoothly (spritefx.h SpriteFx_Anim_Blends_Frames). Its current frame fades
			**	out where the next one does not cover and the next frame is laid over at the share of the stage already run,
			**	which cross-fades the two. Stage, timer, rate and step are only read. A disabled (unpowered) dish coasts to
			**	its next frame within the step and stands there; the power's return then advances the stage to that same
			**	frame at share 0.
			*/
			int dish_frame_b = -1;
			float dish_share = 0.0f;
			int const soft_from = (!IsBuildingAnim && Delay == 0 && SpriteFx_Active()) ? FrameSmooth::Soft_Anim_From(Class->IniName) : -1;
			bool const soft_anim = soft_from >= 0;
			if (!silo_fill && !sign_playback.Active && Options.SmoothStructureAnims && !Class->IsWeatherForecast && TranslucencyLevel == 0 && !Class->IsTiled && (!Class->IsFlat || soft_anim) && Fetch_Rate() > 0 && Fetch_Step() != 0
				&& ((IsBuildingAnim && (!nod_dish || building_owner != NULL) && SpriteFx_Anim_Blends_Frames(*Class)) || soft_anim)) {
				int const loop_start = Class->LoopStart - Class->Start;
				int const loop_end = Class->LoopEnd - Class->Start;
				/*
				 * The drawn timer runs from Rate - 1 down to 0; a disabled one stops at 0 and takes no render phase. The
				 * frame shows the simulation RenderInterp::Behind() ticks before the latest one, like every smoothed
				 * position in it; at fast game speeds that can lie in an earlier stage, so step back to it.
				 */
				FrameSmooth::FadePhase phase = FrameSmooth::Fade_Phase(Fetch_Rate(), Fetch_Timer(), RenderInterp::Behind(), IsDisabled, Dev_Look(DEVLOOK_STRUCTURE_FX));
				int stage = Fetch_Stage();
				bool const plain_frame = shapenum == Class->Start + stage;
				for (int k = 0; k < phase.Back; ++k) {
					int const prev = plain_frame ? FrameSmooth::Prev_Stage(stage, Fetch_Step(), Class->Stages, loop_start, loop_end, Class->IsPingPong) : -1;
					if (prev < 0) {
						phase.Share = 0.0f;
						break;
					}
					stage = prev;
				}
				shapenum = plain_frame ? Class->Start + stage : shapenum;
				// An explosion fades only in its tail (FrameSmooth::Soft_Anim_From): the flash keeps its hard frames.
				float const share = (soft_anim && stage < soft_from) ? 0.0f : phase.Share;
				int const next = FrameSmooth::Next_Stage(stage, Fetch_Step(), Class->Stages, loop_start, loop_end,
					Class->IsPingPong, IsBuildingAnim || Loops > 1);
				int const frame_b = Class->Start + next;
				// The damaged GDI dish has no Start, so its sweep runs through the healthy frames: never blend across that cut.
				bool const cut = (Class->Start + stage >= Class->LoopStart) != (frame_b >= Class->LoopStart);
				int const extra = FrameSmooth::Extra_Frame(Class->IniName, stage, share);
				if (extra >= 0 && extra < shapefile->Get_Count()) {
					shapenum = extra;
				} else if (!cut && next >= 0 && next != stage && frame_b < shapefile->Get_Count() && share > 0.0f) {
					dish_frame_b = frame_b;
					dish_share = share;
				}
			}

			/*
			**	GPU world view: a waterfall tile's attached animation gets falling streaks (spritefx.cpp).
			*/
			bool fall_fx = false;
			int fall_cx = 0, fall_cy = 0;
			int fall_frame_b = -1;
			float fall_blend = 0.0f;
			if (IsAttachedToCell) {
				Cell const fall_cell = Render_Coord().As_Cell();
				fall_cx = int(fall_cell.X);
				fall_cy = int(fall_cell.Y);
				// The spray of a waterfall held back by a dam would show over the wall's foot.
				if (SpriteFx_Anim_Is_Waterfall(*Class) && GpuTerrain_Fall_Is_Dammed(fall_cx, fall_cy)) {
					return;
				}
				int frame_a = shapenum, frame_b = shapenum;
				float blend = 0.0f;
				if (Class->LoopEnd - Class->LoopStart > 1 && SpriteFx_Active() && SpriteFx_Anim_Is_Waterfall(*Class)
					&& SpriteFx_Waterfall_Frames(*shapefile, Class->LoopStart, Class->LoopEnd, frame_a, frame_b, blend)) {
					shapenum = frame_a;
					if (frame_b != frame_a && blend > 0.0f) {
						fall_frame_b = frame_b;
						fall_blend = blend;
					}
				}
				fall_fx = SpriteFx_Tag_Waterfall(*Class, fall_cx, fall_cy, (fall_frame_b >= 0) ? 1.0f - fall_blend : 1.0f);
			}

			auto const draw_body = [&](int z, ZGradientType gradient) {
				tc32::TcRemapScope const fill_scope(shapefile, fill_sprite);
				bool const mix_sign = GpuSprite_Skip_Cpu && sign_playback.Active && sign_playback.NextFrame >= 0 && sign_playback.Mix > 0.001f;
				if (fill_mix > 0.0f) {
					GpuSprite_Set_Frame_Mix(fill_next, fill_mix);
				} else if (mix_sign) {
					GpuSprite_Set_Frame_Mix(sign_playback.NextFrame, sign_playback.Mix);
				}
				Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum, Point2D(point.X, point.Y + Class->YDrawOffset), cliprect,
					ShapeFlags_Type(flags|SHAPE_ZGRAD), fill_remap, z + Class->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 2 + drop_depth, gradient, brightness);
				if (mix_sign || fill_mix > 0.0f) {
					GpuSprite_Set_Frame_Mix(-1, 0.0f);
				}
			};
			auto const draw_man_shadow = [&]() {
				Draw_Shape(*LogicalSurface, *convert, shapefile, shapenum + shapefile->Get_Count() / 2, Point2D(point.X, point.Y + Class->YDrawOffset), cliprect, ShapeFlags_Type(SHAPE_DARKEN|SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), NULL, ZAdjust + Class->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 3, ZGRAD_GROUND, brightness);
			};
			// The HD sheet's shadow runs on under the body.
			if (man_sheet != NULL && Class->IsFlamingGuy && !IsFalling) {
				draw_man_shadow();
			}

			// The spray is two frames cross-faded: the second pass draws the frame being taken over to.
			for (int pass = 0; pass < ((fall_frame_b >= 0) ? 2 : 1); ++pass) {
				if (pass == 1) {
					shapenum = fall_frame_b;
					SpriteFx_Tag_Waterfall(*Class, fall_cx, fall_cy, fall_blend);
				}

				if (Class->IsTiled) {
					int frameheight = shapefile->Get_Rect(0).Height;
					Point2D origin = point;
					Point2D drawpoint = origin - Point2D(0, frameheight / 2);
					bool done = false;
					int height_offset = ZAdjust + Class->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 2;
					while (!done) {
						Draw_Shape(*LogicalSurface, *AnimDrawer, shapefile, shapenum, Point2D(origin.X, drawpoint.Y + Class->YDrawOffset), TacticalRect, flags, NULL, height_offset, ZGRAD_90DEG, brightness);
						if (drawpoint.Y < 0) done = true;
						height_offset -= frameheight;
						drawpoint.Y -= frameheight;
					}
				} else if (Class->IsFlat) {
					// Flat dust rings fade like the upright soft effects (FrameSmooth::Soft_Anim_From).
					bool const flat_fade = dish_frame_b >= 0 && SpriteFx_Tag_Frame_Fade(dish_share, *shapefile, dish_frame_b);
					// A front tunnel roof is drawn at its theatre's depth, whatever value it was attached or saved with (tunnelroof.h).
					int const flat_zadjust = (IsAttachedToCell ? Tunnel_Roof_Draw_ZAdjust(Class, ZAdjust) : ZAdjust) - (fall_fx ? SpriteFx_Waterfall_Nearer(*shapefile) : 0);
					bool const flat_drop = dropping && !flat_fade && drop_opacity < 1.0f && SpriteFx_Tag_Frame_Blend(drop_opacity);
					draw_body(flat_zadjust, ZGRAD_GROUND);
					SpriteFx_Clear(flat_fade || flat_drop);
					if (!IsBouncing) {
						int const shadow_frame = AnimStyle::Shadow_Frame_Index(shapenum, shapefile->Get_Count(), Class->IsShadow, Class->IsTiled, Class->IsFlamingGuy);
						if (shadow_frame >= 0) {
							Draw_Shape(*LogicalSurface, *convert, shapefile, shadow_frame, Point2D(point.X, point.Y + Class->YDrawOffset), cliprect, ShapeFlags_Type(SHAPE_DARKEN|SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), NULL, ZAdjust + Class->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 2 + drop_depth, ZGRAD_90DEG, brightness);
						}
					}
				} else {
					bool const dish_fade = dish_frame_b >= 0 && SpriteFx_Tag_Frame_Fade(dish_share, *shapefile, dish_frame_b);
					// GPU world view: the Tiberium a silo holds glows as Tiberium on the ground does (spritefx.cpp).
					Cell const fill_cell = Center_Coord().As_Cell();
					bool const fill_fx = silo_fill && !dish_fade && SpriteFx_Tag_Silo_Fill(int(fill_cell.X), int(fill_cell.Y));
					bool const drop_fx = dropping && !dish_fade && !fill_fx && drop_opacity < 1.0f && SpriteFx_Tag_Frame_Blend(drop_opacity);
					draw_body(ZAdjust, ZGRAD_90DEG);
					SpriteFx_Clear(dish_fade || fill_fx || drop_fx);
					if (!IsBouncing) {
						int const shadow_frame = AnimStyle::Shadow_Frame_Index(shapenum, shapefile->Get_Count(), Class->IsShadow, Class->IsTiled, Class->IsFlamingGuy);
						if (shadow_frame >= 0) {
							Draw_Shape(*LogicalSurface, *convert, shapefile, shadow_frame, Point2D(point.X, point.Y + Class->YDrawOffset), cliprect, ShapeFlags_Type(SHAPE_DARKEN|SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), NULL, ZAdjust + Class->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 2 + drop_depth, ZGRAD_90DEG, brightness);
						}
					}
				}
				SpriteFx_Clear(fall_fx);
			}

			// The dish's next frame over the faded current one, one depth step nearer so it is not lost in a tie.
			if (dish_frame_b >= 0 && SpriteFx_Tag_Frame_Blend(dish_share * drop_opacity)) {
				Draw_Shape(*LogicalSurface, *convert, shapefile, dish_frame_b, Point2D(point.X, point.Y + Class->YDrawOffset), cliprect, ShapeFlags_Type(flags|SHAPE_ZGRAD), NULL, ZAdjust + Class->YDrawOffset - TacticalMap->Z_Lepton_To_Pixel(Height) - 3 + drop_depth, Class->IsFlat ? ZGRAD_GROUND : ZGRAD_90DEG, brightness);
				SpriteFx_Clear(true);
			}

			if (Class->IsFlamingGuy && !IsFalling && man_sheet == NULL) {
				draw_man_shadow();
			}
		}
		BEnd(BENCH_ANIMS);
	}
}


/***********************************************************************************************
 * AnimClass::Mark -- Signals to map that redrawing is necessary.                              *
 *                                                                                             *
 *    This routine is used by the animation logic system to inform the map that the cells      *
 *    under the animation must be rerendered.                                                  *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool AnimClass::Mark(MarkType mark)
{
	if (BASECLASS::Mark(mark)) {
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * AnimClass::Occupy_List -- Determines the occupy list for the animation.                     *
 *                                                                                             *
 *    Animations always occupy only the cell that their center is located over. As such, this  *
 *    routine always returns a simple (center cell) occupation list.                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the occupation list for the animation.                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
Cell const * AnimClass::Occupy_List(bool) const
{
	static Cell _simple[] = {REFRESH_EOL};

	return(_simple);
}


/// <summary>
/// Handles a frame of bounce physics for the animation.
/// Meteors and other tumbling animations travel by this routine. When the animation
/// strikes the ground it spawns its impact animation, plays its impact sound, and damages
/// anything standing close enough to the point of impact.
/// </summary>
/// <returns>Returns with the state of the bounce: BOUNCE_IMPACT when the animation has just
/// struck the ground and BOUNCE_SETTLED when it has finished bouncing and deleted itself.</returns>
BounceResultType AnimClass::Bounce_AI(void)
{
	BounceClass & bounce = Bounce;
	BounceResultType bounce_result = bounce.AI();

	if (Class->IsMeteor) {
		bounce.Velocity.Z += bounce.Gravity;
	}

	switch (bounce_result) {
		case BOUNCE_IMPACT: {
			if (Class->BounceAnim != NULL) {
				new AnimClass(Class->BounceAnim, Center_Coord());
			}
			if ((unsigned char)Class->BounceSound != UCHAR_MAX) {
				Sound_Effect(Class->BounceSound, Center_Coord(), WORLD_EXPLOSION);
			}
			ObjectClass * optr = Map[bounce.Get_Bounce_Coord()].Cell_Occupier();
			while (optr != NULL) {
				Coord cdiff = bounce.Get_Bounce_Coord() - optr->Center_Coord();
				int rad = abs(cdiff.X) + abs(cdiff.Y);
				if (rad <= Class->DamageRadius) {
					int damage = (int)Class->Damage;
					optr->Take_Damage(damage, TacticalMap->Z_Lepton_To_Pixel(rad), Class->Warhead);
				}
				optr = optr->Next;
			}
			break;
		}
		case BOUNCE_SETTLED:
			PositionCoord = bounce.Get_Bounce_Coord();
			Delete_Me();
			break;
	}

	PositionCoord = bounce.Get_Bounce_Coord();

	return(bounce_result);
}


/***********************************************************************************************
 * AnimClass::AI -- This is the low level anim processor.                                      *
 *                                                                                             *
 *    This routine is called once per frame per animation. It handles transition between       *
 *    animation frames and marks the map for redraw as necessary.                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Speed is of upmost importance.                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void AnimClass::AI(void)
{
	if (Class->IsFlamingGuy) {
		Flaming_Guy_AI();
		BASECLASS::AI();
	}

	if (IsActive && Class != NULL && Class->IsHideIfNoTiberium) {
		Cell const cell = Center_Coord().As_Cell();
		CellClass const * const cptr = Map.In_Local_Radar(cell) ? &Map[cell] : NULL;
		if (AnimExt::Should_Hide_For_Tiberium(true, cptr != NULL, cptr != NULL ? cptr->Tiberium_Value() : 0)) {
			IsInvisible = true;
		}
	}

	if (IsBouncing) {
		BounceResultType bounce_result = Bounce_AI();
		if (bounce_result == BOUNCE_SETTLED || bounce_result == BOUNCE_IMPACT) {
			bool water = Map[(Coord const &)PositionCoord].Land_Type() == LAND_WATER;
			bool bridge = PositionCoord.Z >= Map.Get_Height_GL(PositionCoord) + BRIDGE_LEPTON_HEIGHT;

			if (water && !bridge) {
				if (Class->IsMeteor) {
					new AnimClass(Rule->SplashList.Pick(Rule->SplashList.Count()-1), PositionCoord + Coord(0, 0, 3));
				} else {
					new AnimClass(Rule->Wake, PositionCoord);
					new AnimClass(Rule->SplashList.Pick(0), PositionCoord + Coord(0, 0, 3));
				}
			} else {
				if (Class->ExpireAnim != NULL) {
					bool blue_shard = false;
					if (Class->IsTiberium && AlternativeDrawer != NULL) {
						for (int t = 0; t < Tiberiums.Count(); ++t) {
							TiberiumClass const * tptr = Tiberiums[t];
							if (Is_Blue_Tiberium_Type(tptr)
								&& tptr->Color >= 0 && tptr->Color < ColorSchemes.Count()
								&& ColorSchemes[tptr->Color] != NULL
								&& ColorSchemes[tptr->Color]->Converter == AlternativeDrawer) {
								blue_shard = true;
								break;
							}
						}
					}
					Coord const impact_coord = Bounce.Get_Bounce_Coord();
					if (blue_shard) {
						Blue_Tiberium_Lighting(impact_coord, std::max(static_cast<int>(Class->Damage), 40), 0.90f, false);
					}
					Vector3 bouncecoord = Bounce.MyCoord;
					new AnimClass(Class->ExpireAnim, Coord(bouncecoord.X, bouncecoord.Y, bouncecoord.Z), 0, 1, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), -30);
					Explosion_Damage(impact_coord, Class->Damage, NULL, Class->Warhead);
					if (!blue_shard) {
						Combat_Lighting(impact_coord, Class->Damage, Class->Warhead);
					}
				}
				if (Class->ExpireSound != VOC_NONE) {
					Sound_Effect(Class->ExpireSound, Center_Coord(), WORLD_EXPLOSION);
				}
			}

			if (!water || bridge) {
				Coord coord = Bounce.Get_Bounce_Coord();
				if (Class->Spawns != NULL && Class->SpawnCount > 0) {
					int count = Random_Pick(0, Class->SpawnCount) + Random_Pick(0, Class->SpawnCount);
					for (int i = 0; i < count; i++) {
						new AnimClass(Class->Spawns, coord);
					}
				}

				if (Rule->CraterLevel != 0 && Class->IsMeteor && !bridge) {
					CliffFX::SoilCause const cause(SoilMath::CAUSE_METEOR);	// Render only.
					Map.Deform_Terrain(coord.As_Cell(), false);
					if (Rule->CraterLevel > 1) {
						for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
							if (dir % 2 != 0 || Rule->CraterLevel > 2) {
								Map.Deform_Terrain(Adjacent_Cell(Cell(coord), (FacingType)dir), false);
							}
						}
						if (Rule->CraterLevel > 3) {
							Map.Deform_Terrain(coord.As_Cell(), false);
						}
					}
				}

				Rect updaterect(0, 0, 0, 0);
				if (Class->IsTiberium && !bridge) {
					for (int x = -Class->TiberiumSpreadRadius; x <= Class->TiberiumSpreadRadius; x++) {
						for (int y = -Class->TiberiumSpreadRadius; y <= Class->TiberiumSpreadRadius; y++) {
							if ((int)std::sqrt((double)x * (double)x + (double)y * (double)y) <= Class->TiberiumSpreadRadius) {
								CellClass * cellptr = &Map[Adjacent_Cell(Cell(coord), FacingType(x))];
								TiberiumClass const * spawn_tib = NULL;
								if (Class->TiberiumSpawnType != NULL) {
									TiberiumType const tib_id = Which_Tiberium_Type(Class->TiberiumSpawnType->HeapID);
									if (tib_id != TIBERIUM_NONE && tib_id >= 0 && tib_id < Tiberiums.Count()) {
										spawn_tib = Tiberiums[tib_id];
									}
								}
								if (Class->TiberiumSpawnType != NULL && cellptr->Can_Tiberium_Germinate(spawn_tib)) {
									new OverlayClass(OverlayTypes[Class->TiberiumSpawnType->HeapID + Random_Pick(0, 3)], cellptr->Fetch_CellID());
									cellptr->OverlayData = Random_Pick(0, 2);
									if (cellptr->Tiberium_Type_Here() != TIBERIUM_NONE) {
										Tiberiums[cellptr->Tiberium_Type_Here()]->Queue_Growth(cellptr->Fetch_CellID());
									}
									Rect overlayrect = cellptr->Overlay_Render_Rect();
									overlayrect.Y -= TacticalRect.Y;
									updaterect = Union(updaterect, overlayrect);
								}
							}
						}
					}
					TacticalMap->Register_Dirty_Area(updaterect);
				}
			}

			Delete_Me();
			return;
		}
	}

	if (IsActive && !IsToDelete) {
		if (Class->TrailerAnim != NULL && (Class->TrailerSeperation == 1 || (Frame % MapRules::Divisor(Class->TrailerSeperation) == 0))) {
			new AnimClass(Class->TrailerAnim, Center_Coord(), 1);
		}
	}

	/*
	**	Special case check to make sure that building on top of a smoke marker
	**	causes the smoke marker to vanish.
	*/
	if (Class == Rule->FlareAnim && Map[Center_Coord()].Cell_Building()) {
		IsToDelete = true;
	}

	/*
	**	Delete this animation and bail early if the animation is flagged to be deleted
	**	immediately.
	*/
	if (IsToDelete) {
		Delete_Me();
		return;
	}

	/*
	**	If this is a brand new animation, then don't process it the first logic pass
	**	since it might end up skipping the first animation frame before it has had a
	**	chance to draw it.
	*/
	if (IsBrandNew) {
		IsBrandNew = false;
		return;
	}

	if (Delay) {
		Delay--;
		if (!Delay) {
			Start();
		}
	} else if (IsActive) {
		if (Class->IsVeins) {
			Vein_Attack_AI();
		}

		if (Class->IsAnimatedTiberium) {
			OverlayType overlay = Map[Center_Coord() - Coord(CELL_LEPTON * 1.5, CELL_LEPTON * 1.5, 0)].Overlay;
			if (overlay == OVERLAY_NONE || OverlayTypes[overlay]->CellAnim != Class) {
				IsToDelete = true;
			}
		}

		if (Class->Stages == -1) {
			ShapeSet const * shape = (ShapeSet const *)Class->Get_Image_Data();
			Class->Stages = (shape != NULL) ? AnimStyle::Usable_Frame_Count(shape->Get_Count(), Class->IsShadow) : 0;
		}
		if (Class->LoopEnd == -1) {
			Class->LoopEnd = Class->Stages;
		}

		/*
		**	This is necessary because there is no recording of animations on the map
		**	and thus the animation cannot be intelligently flagged for redraw. Most
		**	animations move fast enough that they would need to be redrawn every
		**	game frame anyway so this isn't TOO bad.
		*/
		Mark(MARK_CHANGE);

		if (!IsDisabled && Class->DamageRate >= 0 && DamageStage.Graphic_Logic()) {
			Apply_Periodic_Damage();
			if (!IsActive) {
				return;
			}
		}

		if (!IsDisabled && StageClass::Graphic_Logic()) {
			int stage = Fetch_Stage();

			if (Class->DamageRate < 0) {
				Apply_Periodic_Damage();
				if (!IsActive) {
					return;
				}
			}

			/*
			**	During the biggest stage (covers the most ground), perform any ground altering
			**	action required. This masks craters and scorch marks, so that they appear
			**	naturally rather than "popping" into existence while in plain sight.
			*/
			if (!Class->HasExplicitMiddleFrames) {
				if (Class->Biggest && Class->Start + stage == Class->Biggest && !IsBouncing) {
					Middle(Class->Biggest);
				}
			} else {
				int const current_frame = Class->Start + stage;
				ShapeSet const * const shape = (ShapeSet const *)Get_Image_Data();
				int const usable = (shape != NULL) ? AnimStyle::Usable_Frame_Count(shape->Get_Count(), Class->IsShadow) : 0;
				std::vector<int> raw;
				raw.reserve(Class->MiddleFrames.Count());
				for (int i = 0; i < Class->MiddleFrames.Count(); i++) {
					raw.push_back(Class->MiddleFrames[i]);
				}
				std::vector<int> const resolved = AnimExt::Resolve_Middle_Frames(raw, usable);
				bool const fire = AnimExt::Should_Fire_Step_Middle(true, resolved, Class->Biggest, current_frame, LastMiddleEventFrame, IsBouncing);
				LastMiddleEventFrame = AnimExt::Updated_Last_Middle_Frame(current_frame, LastMiddleEventFrame, fire);
				if (fire) {
					Middle(current_frame);
					if (!IsActive) {
						return;
					}
				}
			}

			if (Class->IsPingPong) {
				if ((Loops <= 1 && (stage >= Class->Stages || stage == 0)) || (Loops > 1 && (stage >= Class->LoopEnd-Class->Start || stage == Class->Start))) {
					Set_Step(-Fetch_Step());
					return;
				}
			}

			/*
			**	Check to see if the last frame has been displayed. If so, then the
			**	animation either ends or loops.
			*/
			if ((Loops <= 1 && stage >= Class->Stages) || (Loops > 1 && stage >= Class->LoopEnd-Class->Start) || (Class->IsReverse && stage <= Class->Start)) {

				/*
				**	Determine if this animation should loop another time. If so, then start the loop
				**	but if not, then proceed into the animation termination handler.
				*/
				if (Loops && Loops != UCHAR_MAX) Loops--;
				if (Loops && Loops != UCHAR_MAX && Is_Rain_Dousable(Class)) {
					int const rain = IonStormClass::Sim_Rain_Level();
					if (rain > 0) {
						Loops = static_cast<unsigned char>(std::max(0, int(Loops) - RainDouse::Extra_Loops(rain, unsigned(ID), unsigned(Frame))));
					}
				}
				if (Loops) {
					if (Class->IsReverse) {
						Set_Stage(Class->LoopEnd);
					} else {
						Set_Stage(Class->LoopStart-Class->Start);
					}
					if (Class->RandomLoopDelayMin != 0 || Class->RandomLoopDelayMax != 0) {
						Delay = Random_Pick(Class->RandomLoopDelayMin, Class->RandomLoopDelayMax);
					}
				} else {

					/*
					**	The animation should end now, but first check to see if
					**	it needs to chain into another animation. If so, then the
					**	animation isn't technically over. It metamorphoses into the
					**	new form.
					*/
					Spawn_Configured_Anims(Class->EndAnims, Class->EndAnimsCount, Class->EndAnimsMinimum, Class->EndAnimsMaximum, Class->EndAnimsDelay);
					if (!IsActive) {
						return;
					}

					if (Class->ChainTo != NULL) {

						Class = (AnimTypeClass *)Class->ChainTo;

						if (Class->Stages == -1) {
							ShapeSet const * shape = (ShapeSet const *)Class->Get_Image_Data();
							Class->Stages = (shape != NULL) ? AnimStyle::Usable_Frame_Count(shape->Get_Count(), Class->IsShadow) : 0;
						}
						if (Class->LoopEnd == -1) {
							Class->LoopEnd = Class->Stages;
						}

						IsToDelete = false;
						Loops = Class->Loops;
						Accum = 0;
						int delay = Class->Delay;
						if (Class->RandomRateMin != 0 || Class->RandomRateMax != 0) {
							delay = Random_Pick(Class->RandomRateMin, Class->RandomRateMax);
						}
						if (Class->IsNormalized) {
							Set_Rate(Options.Normalize_Delay(delay));
						} else {
							Set_Rate(delay);
						}
						Set_Stage(Class->Start);
						DamageStage.Set_Stage(0);
						DamageStage.Set_Rate(AnimExt::Effective_Damage_Delay(Class->DamageRate, Fetch_Rate()));
						Start();
					} else {
						Delete_Me();
					}
				}
			}
		}
	}
}


/***********************************************************************************************
 * AnimClass::Attach_To -- Attaches animation to object specified.                             *
 *                                                                                             *
 *    An animation can be "attached" to an object. In such cases, the animation is rendered    *
 *    as an offset from the center of the object it is attached to. This allows affects such   *
 *    as fire or smoke to be consistently placed on the vehicle it is associated with.         *
 *                                                                                             *
 * INPUT:   obj   -- Pointer to the object to attach the animation to.                         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/19/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void AnimClass::Attach_To(ObjectClass * obj)
{
	/*
	**	If this anim is attached to another object
	**	then check to see if this is the last anim attached to it. If this
	**	is the case, then inform the object that it is no longer attached to
	**	an animation.
	*/
	if (xObject != NULL) {
		ObjectClass * to = xObject;

		bool down = IsDown;
		if (down) {
			Map.Remove(this);
		}

		/*
		**	Scan for any other animations that are attached to the object that
		**	this animation is attached to. If there are no others, then inform the
		**	attached object of this fact.
		*/
		int index;
		for (index = 0; index < Anims.Count(); index++) {
			if (Anims[index] != this && Anims[index]->xObject == xObject) break;
		}

		/*
		**	Tell the object that it is no longer being damaged.
		*/
		if (index == Anims.Count()) {
			to->Fire_Out();
			to->IsAnimAttached = false;
		}

		Coord center = Center_Coord();
		xObject = NULL;

		PositionCoord = center;

		if (down) {
			Map.Submit(this);
		}
	}

	if (obj == NULL || Class == NULL) return;		// Without a type there is nothing to attach.
	assert(obj->IsActive);

	Coord center = Center_Coord();
	Map.Remove(this);
	obj->IsAnimAttached = true;
	xObject = obj;
	PositionCoord = center - obj->Center_Coord();
	Map.Submit(this);
}


/***********************************************************************************************
 * AnimClass::In_Which_Layer -- Determines what render layer the anim should be in.            *
 *                                                                                             *
 *    Use this routine to find out which display layer (ground or air) that the animation      *
 *    should be in. This information is used to place the animation into the correct display   *
 *    list.                                                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the layer that the animation should exist in.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/25/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
LayerType AnimClass::In_Which_Layer(void) const
{
	return(AnimStyle::Resolve_Layer(
		xObject != NULL,
		Class != NULL && Class->IsGroundLayer,
		Class != NULL ? Class->Layer : LAYER_NONE));
}


/***********************************************************************************************
 * AnimClass::Start -- Processes initial animation side effects.                               *
 *                                                                                             *
 *    This routine is called when the animation first starts. Sometimes there are side effects *
 *    associated with this animation that must occur immediately. Typically, this is the       *
 *    sound effect assigned to this animation. If this animation is supposed to attach itself  *
 *    to any object at its location, then do so at this time as well.                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/30/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void AnimClass::Apply_Periodic_Damage(void)
{
	if (Class->Damage > 0 && !IsBouncing) {
		double damage_step = Class->Damage;
		if (Is_Rain_Dousable(Class)) {
			damage_step *= RainDouse::Damage_Scale(IonStormClass::Sim_Rain_Level()) / 1024.0;
		}
		if (Is_Target_Terrain(xObject)) {
			Accum += damage_step * 5;
		} else {
			Accum += damage_step;
		}

		if (Accum >= 1 && !IsInert) {
			int damage = Accum;
			Accum -= damage;
			if (strcmp(Class->IniName, "INVISO") == 0) {
				Explosion_Damage(Center_Coord(), damage, NULL, Rule->C4Warhead);
			} else {
				Explosion_Damage(Center_Coord(), damage, NULL, (Class->Warhead != NULL) ? Class->Warhead : Rule->FlameDamage2);
			}
		}
	}
}


void AnimClass::Spawn_Configured_Anims(
	TypeList<AnimTypeClass const *> const & animlist,
	TypeList<int> const & countlist,
	TypeList<int> const & minlist,
	TypeList<int> const & maxlist,
	TypeList<int> const & delaylist)
{
	if (animlist.Count() <= 0) {
		return;
	}
	int const parent_rate = Fetch_Rate();
	Coord const origin = Center_Coord();
	for (int index = 0; index < animlist.Count(); index++) {
		AnimTypeClass const * const animtype = animlist[index];
		if (animtype == NULL) {
			continue;
		}
		int const explicit_count = AnimExt::List_Value_Or(index, countlist.Count(), [&](int i) { return countlist[i]; }, 1);
		int const min_count = AnimExt::List_Value_Or(index, minlist.Count(), [&](int i) { return minlist[i]; }, 1);
		int const max_count = AnimExt::List_Value_Or(index, maxlist.Count(), [&](int i) { return maxlist[i]; }, 1);
		int const count = AnimExt::Resolve_Child_Count(
			countlist.Count() > 0,
			explicit_count,
			min_count,
			max_count,
			[](int lo, int hi) { return Random_Pick(lo, hi); });
		int const raw_delay = AnimExt::List_Value_Or(index, delaylist.Count(), [&](int i) { return delaylist[i]; }, 0);
		int const delay = AnimExt::Resolve_Child_Delay(raw_delay, parent_rate);
		for (int i = 0; i < count; i++) {
			new AnimClass(animtype, origin, delay);
		}
	}
}


void AnimClass::Start(void)
{
	Mark(MARK_CHANGE);

	MiddleFrameZeroFired = false;
	LastMiddleEventFrame = -1;

	if (!IsInert && Class->Sound != VOC_NONE) {

		/*
		**	Play the sound effect for this animation.
		*/
		Sound_Effect(Class->Sound, Center_Coord(), WORLD_EXPLOSION);
	}

	/*
	**	If the stage where collateral effects occur is the first stage of the animation, then
	**	perform this action now. Subsequent checks against this stage value starts with the
	**	second frame of the animation.
	*/
	if (!Class->HasExplicitMiddleFrames) {
		if (!Class->Biggest) {
			Middle(Class->Biggest);
		}
	} else {
		ShapeSet const * const shape = (ShapeSet const *)Get_Image_Data();
		int const usable = (shape != NULL) ? AnimStyle::Usable_Frame_Count(shape->Get_Count(), Class->IsShadow) : 0;
		std::vector<int> raw;
		raw.reserve(Class->MiddleFrames.Count());
		for (int i = 0; i < Class->MiddleFrames.Count(); i++) {
			raw.push_back(Class->MiddleFrames[i]);
		}
		std::vector<int> const resolved = AnimExt::Resolve_Middle_Frames(raw, usable);
		if (AnimExt::Should_Fire_Start_Middle(true, resolved, Class->Biggest, MiddleFrameZeroFired)) {
			MiddleFrameZeroFired = true;
			LastMiddleEventFrame = 0;
			Middle(0);
		}
	}

	if (!IsActive) {
		return;
	}

	if (!IsInert && Class->IsTiberiumChainReaction) {
		CellClass *cptr = &Map[Center_Coord()];
		TiberiumType tib = cptr->Tiberium_Type_Here();

		if (tib != TIBERIUM_NONE) {
			TiberiumClass * tiberium = Tiberiums[tib];
			bool const is_blue = Is_Blue_Tiberium_Type(tiberium);
			cptr->Reduce_Tiberium(cptr->OverlayData + 1);

			if (is_blue) {
				Blue_Tiberium_Lighting(PositionCoord, Rule->TiberiumExplosionDamage, 1.15f, false);
			}

			if (tiberium->Debris.Count() > 0 && (is_blue || (abs(Scen->RandomNumber) % 3) == 0)) {
				AnimClass * debris = new AnimClass(tiberium->Debris[Random_Pick(0, tiberium->Debris.Count()-1)], Center_Coord() + Coord(0, 0, 10));
				debris->AlternativeDrawer = ColorSchemes[tiberium->Color]->Converter;
				debris->AlternativeBrightness = cptr->Brightness;
			}

			Explosion_Damage(PositionCoord, Rule->TiberiumExplosionDamage, NULL, Rule->C4Warhead, false);

			cptr->Recalc_Attributes();
			Map.Update_Cell_Zone(cptr->CellID);
			Map.Update_Cell_Subzones(cptr->CellID);
		}
	}

	if (IsActive) {
		Spawn_Configured_Anims(Class->StartAnims, Class->StartAnimsCount, Class->StartAnimsMinimum, Class->StartAnimsMaximum, Class->StartAnimsDelay);
	}
}


/***********************************************************************************************
 * AnimClass::Middle -- Processes any middle events.                                           *
 *                                                                                             *
 *    This routine is called when the animation as reached its largest stage. Typically, this  *
 *    routine is used to cause scorches or craters to appear at a cosmetically pleasing        *
 *    moment.                                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/30/1995 JLB : Created.                                                                 *
 *   10/17/1995 JLB : Ion camera added.                                                        *
 *=============================================================================================*/
void AnimClass::Middle(int event_frame)
{
	if (AnimExt::Should_Trigger_Middle_Explosion(Class->ExplosionDamage, Class->Warhead != NULL)) {
		Explosion_Damage(Center_Coord(), Class->ExplosionDamage, NULL, Class->Warhead, true);
		if (!IsActive) {
			return;
		}
	}

	Cell cell = Center_Coord().As_Cell();
	CellClass * cellptr = &Map[cell];

	int width = 30;
	int height = 30;

	ShapeSet const * shapefile = (ShapeSet const *)Get_Image_Data();
	if (shapefile != NULL) {
		int const rect_frame = AnimExt::Resolve_Middle_Rect_Frame(Class->HasExplicitMiddleFrames, event_frame, Class->Biggest, shapefile->Get_Count());
		if (rect_frame >= 0) {
			width = shapefile->Get_Rect(rect_frame).Width;
			height = shapefile->Get_Rect(rect_frame).Height;
		}
	} else if (Class != NULL && Scen != NULL) {
		char meta_name[MAX_PATH] = {};
		char meta_fb[MAX_PATH] = {};
		if (Class->IsTheater) {
			_makepath(meta_name, NULL, NULL, Class->Name(), Theater_Art_Suffix(Class->Name(), Scen->Theater));
			_makepath(meta_fb, NULL, NULL, Class->Name(), Theater_Art_Suffix(Class->Name(), THEATER_TEMPERATE));
		} else {
			_makepath(meta_name, NULL, NULL, Class->Graphic_Name(), ".SHP");
			Class->Theater_Naming_Convention(meta_name, Scen->Theater);
			_makepath(meta_fb, NULL, NULL, Class->Graphic_Name(), ".SHP");
			Class->Theater_Naming_Convention(meta_fb, THEATER_TEMPERATE);
		}
		if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fb)) {
			int const rect_frame = AnimExt::Resolve_Middle_Rect_Frame(Class->HasExplicitMiddleFrames, event_frame, Class->Biggest, meta->Count);
			if (rect_frame >= 0) {
				ShpMeta::Size2 const sz = meta->Frame_Size_At(rect_frame, Class->IsShadow);
				if (sz.W > 0 || sz.H > 0) {
					width = sz.W;
					height = sz.H;
				}
			}
		}
	}

	if (AnimExt::Should_Spawn_Middle_Particles(
			GasSystem != NULL,
			Class->SpawnsParticle != NULL,
			Class->SpawnsParticle != NULL && AnimExt::Is_Gas_System_Compatible_Behavior(Class->SpawnsParticle->BehavesLike, BEHAVIOR_GAS, BEHAVIOR_WEAKGAS, BEHAVIOR_SMOKE),
			Class->NumParticles)) {
		Coord const spawn_coord = Center_Coord() + Coord(Class->SpawnsParticleOffset.X, Class->SpawnsParticleOffset.Y, Class->SpawnsParticleOffset.Z);
		for (int i = 0; i < Class->NumParticles; i++) {
			GasSystem->Spawn_Particle(Class->SpawnsParticle, spawn_coord);
		}
	}

	if (HeightAGL < 30) {

		/*
		**	If this animation leaves scorch marks (e.g., napalm), then do so at this time.
		*/
		if (Class->IsScorcher && (!Class->IsCraterForming || Random_Double(0.0, 1.0) < 0.5)) {
			SmudgeTypeClass::Scorch_The_Ground(Center_Coord(), width, height);
		}

		/*
		**	Some animations leave a crater when they occur. Artillery is a good example.
		**	Craters always remove the Tiberium where they occur.
		*/
		else if (Class->IsCraterForming) {

			/*
			**	Craters reduce the level of Tiberium in the cell.
			*/
			cellptr->Reduce_Tiberium(6);

			/*
			**	If there already is a crater in the cell, then just expand the
			**	crater.
			*/
			AnimExt::CraterParams const crater = AnimExt::Resolve_Crater_Params(Class->IsForceBigCraters, width, height);
			SmudgeTypeClass::Crater_The_Ground(Center_Coord(), crater.Width, crater.Height, crater.Large);
		}
	}

	AnimClass * newanim;

	/*
	**	If this animation spawns side effects during its lifetime, then
	**	do so now. Usually, these side effects are in the form of other
	**	animations.
	*/
	if (Class->IsFlameThrower) {
		new AnimClass(Rule->SmallFire, Map.Closest_Free_Spot(Coord_Scatter(Center_Coord(), CELL_LEPTON / 4), true), 0, Random_Pick(1, 2));
		if (Percent_Chance(50)) {
			new AnimClass(Rule->SmallFire, Map.Closest_Free_Spot(Coord_Scatter(Center_Coord(), 5 * CELL_LEPTON / 8), true), 0, Random_Pick(1, 2));
		}
		if (Percent_Chance(50)) {
			new AnimClass(Rule->LargeFire, Map.Closest_Free_Spot(Coord_Scatter(Center_Coord(), 7 * CELL_LEPTON / 16), true), 0, Random_Pick(1, 2));
		}
	} else if (Class->IsScorcher) {
		if (HeightAGL < 10) {
			LandType land = Map[(Coord const &)PositionCoord].Land_Type();
			if (land != LAND_WATER && land != LAND_BEACH && land != LAND_ICE && land != LAND_ROCK) {
				newanim = new AnimClass(Rule->SmallFire, Center_Coord(), 0, Random_Pick(1, 2));
				if (newanim != NULL && xObject != NULL) {
					newanim->Attach_To(xObject);
				}
			}
		}
	}

	Spawn_Configured_Anims(Class->MiddleAnims, Class->MiddleAnimsCount, Class->MiddleAnimsMinimum, Class->MiddleAnimsMaximum, Class->MiddleAnimsDelay);
}


/***********************************************************************************************
 * AnimClass::Detach -- Remove animation if attached to target.                                *
 *                                                                                             *
 *    This routine is called when the specified target is being removed from the game. If this *
 *    animation happens to be attached to this object, then the animation must be remove as    *
 *    well.                                                                                    *
 *                                                                                             *
 * INPUT:   target   -- The target that is about to be destroyed.                              *
 *                                                                                             *
 *          all      -- Is the target being destroyed RIGHT NOW? If not, then it will be       *
 *                      destroyed soon. In that case, the animation should continue to remain  *
 *                      attached for cosmetic reasons.                                         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/30/1995 JLB : Created.                                                                 *
 *   07/02/1995 JLB : Detach is a precursor to animation destruction.                          *
 *=============================================================================================*/
void AnimClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (xObject == target) {
		Map.Remove(this);
		xObject = NULL;
		IsToDelete = true;
		Mark(MARK_UP);
	}
	// Keep BuildingOwner across non-destructive detaches (capture/garrison, cloak): the building still owns this anim in Anims[].
	if (all && BuildingOwner == target) {
		BuildingOwner = NULL;
	}
	if (Class == target) {
		Class = NULL;
	}
}


/***********************************************************************************************
 * AnimClass::Do_Atom_Damage -- Do atom bomb damage centered around the cell specified.        *
 *                                                                                             *
 *    This routine will apply damage around the ground-zero cell specified.                    *
 *                                                                                             *
 * INPUT:   ownerhouse  -- The owner of this atom bomb.                                        *
 *                                                                                             *
 *          cell        -- The ground zero location to apply the atom bomb damage.             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/06/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void AnimClass::Do_Atom_Damage(HousesType ownerhouse, Cell const & cell)
{
	int radius;
	int rawdamage;
	if (Session.Type == GAME_NORMAL) {
		radius = 4;
		rawdamage = Rule->AtomDamage;
	} else {
		radius = 3;
		rawdamage = Rule->AtomDamage/5;
	}

	Wide_Area_Damage(cell, radius * CELL_LEPTON_W, rawdamage, NULL, Rule->NukeWarhead);
}


/// <summary>
/// Disables the animation so that it stops playing.
/// A disabled animation remains in the game and is still drawn, but it is frozen on
/// whatever stage it had reached.
/// </summary>
void AnimClass::Disable(void)
{
	IsDisabled = true;
}


/// <summary>
/// Enables the animation so that it plays again.
/// </summary>
void AnimClass::Enable(void)
{
	IsDisabled = false;
}


/// <summary>
/// Lists the members this animation carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void AnimClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);
	StageClass::Serialize(stream);

	stream.Serialize(Class);
	stream.Serialize(xObject);
	stream.Serialize(OwnerHouse);
	// AlternativeDrawer -- a palette converter of the running session.
	stream.Serialize(AlternativeBrightness);
	stream.Serialize(ZAdjust);
	stream.Serialize(YSortAdjust);
	stream.Serialize(FlamingGuyCoords);
	stream.Serialize(FlamingGuyRetries);
	stream.Serialize(IsBuildingAnim);
	stream.Serialize(Bounce);
	stream.Serialize(TranslucencyLevel);
	stream.Serialize(Delay);
	stream.Serialize(Accum);
	stream.Serialize(ShapeFlags);
	stream.Serialize(IsBouncing);
	stream.Serialize(Loops);
	stream.Serialize(IsAttachedToCell);
	stream.Serialize(IsToDeleteOnOverpass);
	stream.Serialize(IsInert);
	stream.Serialize(IsFogged);
	stream.Serialize(IsFlamingGuyEnd);
	stream.Serialize(IsToDelete);
	stream.Serialize(IsBrandNew);
	stream.Serialize(IsInvisible);
	stream.Serialize(IsDisabled);
	if (stream.Version() >= SaveStamps::Anim_And_Visual_Options) {
		stream.Serialize(DamageStage);
		stream.Serialize(MiddleFrameZeroFired);
		stream.Serialize(LastMiddleEventFrame);
	} else if (stream.Is_Loading()) {
		DamageStage = StageClass();
		MiddleFrameZeroFired = false;
		LastMiddleEventFrame = -1;
	}
}


/// <summary>
/// Restores what the animation record could not carry.
/// The alternative drawer names a converter belonging to the running session, so it is
/// cleared here and picked up again by Post_Load_Game once the whole game is in place.
/// </summary>
void AnimClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	AlternativeDrawer = NULL;
}


/// <summary>
/// Adds the state of this animation to a running checksum.
/// The multiplayer code compares these checksums between machines so that it can tell
/// when two games have drifted out of sync.
/// </summary>
void AnimClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	if (xObject != NULL) {
		crc(xObject->Fetch_ID());
	}
	crc(OwnerHouse);
	crc((int)AlternativeBrightness);
	crc(ZAdjust);
	crc(YSortAdjust);
	crc(Delay);
	crc(Accum);
	crc(ShapeFlags);
	crc(IsBouncing);
	crc(Loops);
	crc(IsAttachedToCell);
	crc(IsToDeleteOnOverpass);
	crc(IsToDelete);
	crc(IsBrandNew);
	crc(IsInvisible);
	crc(IsDisabled);
	if (Class != NULL && Class->DamageRate >= 0) {
		crc(DamageStage.Fetch_Stage());
		crc(DamageStage.Fetch_Timer());
		crc(DamageStage.Fetch_Rate());
		crc(DamageStage.Fetch_Step());
	}
	if (Class != NULL && Class->HasExplicitMiddleFrames) {
		crc(MiddleFrameZeroFired);
		crc(LastMiddleEventFrame);
	}
}


/// <summary>
/// Fetches the number of stages this animation runs through.
/// </summary>
/// <returns>Returns with the stage count declared by the animation's type class.</returns>
int AnimClass::Stage_Count(void) const
{
	return(Class->Stages);
}


/// <summary>
/// Fetches the type class this animation was created from.
/// </summary>
/// <returns>Returns with a pointer to the animation's type class.</returns>
ObjectTypeClass const * AnimClass::Class_Of(void) const
{
	return(Class);
}


/// <summary>
/// Removes the animation from the map.
/// Any claim the animation had on its cell is given up and it is pulled from the display
/// list, but the animation object itself survives.
/// </summary>
/// <returns>bool; Was the animation removed from the map?</returns>
bool AnimClass::Limbo(void)
{
	if (Class != NULL && Class->IsVeins) {
		Map[(Coord const &)PositionCoord].IsAnimAttached = false;
	}

	if (BASECLASS::Limbo()) {

		/*
		**	Remove the object from the appropriate display list.
		*/
		Map.Remove(this);
		return(true);
	}
	return(false);
}


/// <summary>
/// Handles the damage that an attacking vein animation deals out.
/// Anything standing in the veins that is not immune to them takes damage while this
/// animation plays. The animation marks itself for deletion once the veins or the victim
/// are no longer there.
/// </summary>
void AnimClass::Vein_Attack_AI(void)
{
	CellClass * cellptr = &Map[(Coord const &)PositionCoord];
	ObjectClass * optr = cellptr->Cell_Occupier();

	if (optr == NULL || optr->HeightAGL > 0 || cellptr->Overlay != OVERLAY_VEINS || cellptr->OverlayData < OVERLAYDATA_FIRST_SOLID_VEIN || !VeinSlope::Attacks(cellptr->Ramp, Rule->VeinsGrowOnSlopes)) {
		IsToDelete = true;
	}

	if ((unsigned)Frame % 2 == 0) {
		while (optr != NULL) {
			ObjectClass * next = optr->Next;
			int damage = Rule->VeinDamage;
			TechnoClass * tech = Dynamic_Cast<TechnoClass *>(optr);
			if (tech != NULL && !tech->TClass->IsImmuneToVeins && !tech->Has_Ability(ABILITY_VEIN_PROOF) && tech->Strength > 0 && tech->IsActive && tech->HeightAGL <= 5) {
				HouseClass * owner = tech->House;
				ResultType const result = tech->Take_Damage(damage, 0, Rule->VeinholeWarhead);
				AIOpportunity::Vein_Harm(owner, cellptr->CellID, damage, result == RESULT_DESTROYED);	// aifair-3602: a computer answers a harmful veinhole
			}
			optr = next;
		}
	}
}


/// <summary>
/// Removes this animation from the game.
/// The animation is detached from whatever object it was riding before it goes away, so
/// that the object is not left pointing at an animation that no longer exists.
/// </summary>
void AnimClass::Delete_Me(void)
{
	if (IsActive && !IsInert && !ScenarioInit && Class->StopSound != VOC_NONE) {
		Sound_Effect(Class->StopSound, Center_Coord(), WORLD_EXPLOSION);
	}
	Attach_To(NULL);
	BASECLASS::Delete_Me();
}


/// <summary>
/// Fetches the vertical position of the animation.
/// An animation attached to another object is carried at that object's height as well as
/// its own.
/// </summary>
/// <returns>Returns with the height of the animation, expressed in leptons.</returns>
int AnimClass::Get_Height(void) const
{
	int z = Get_Coord().Z;
	if (xObject != NULL) {
		z += xObject->Get_Coord().Z;
	}
	return(z);
}


/// <summary>
/// Handles the per frame logic for a burning victim animation.
/// This routine moves the animation along toward the water it is making for, keeps the
/// running frames pointed the way it is traveling, and switches it over to the death
/// sequence once it arrives or runs out of anywhere to go.
/// </summary>
/// <remarks>Only call this routine once per animation per game logic loop.</remarks>
void AnimClass::Flaming_Guy_AI(void)
{
	static const int _max_distance = 18;
	static const int _max_tries = 7;
	static const int _frame_divisor = 3;
	static const int _min_stage = 0;

	if (!IsFlamingGuyEnd) {
		Set_Rate(0);
	}

	if (FlamingGuyCoords != COORD_NONE && !IsFlamingGuyEnd) {
		Coord coord = PositionCoord;
		coord.Z = 0;
		Coord target = FlamingGuyCoords;
		target.Z = 0;
		if (coord.Distance_To(target) <= _max_distance) {
			if (!IsFalling) {
				Coord nextcoord = Next_Flaming_Guy_Coord();
				bool sink = Map[FlamingGuyCoords].Land_Type() == LAND_WATER && HeightAGL <= LEVEL_LEPTON_H;
				if (nextcoord != COORD_NONE && FlamingGuyRetries < _max_tries && !sink) {
					FlamingGuyRetries++;
					int z = PositionCoord.Z;
					Coord oldcoord = FlamingGuyCoords;
					if (z <= Map.Get_Height_GL(oldcoord) + 2 * LEVEL_LEPTON_H) {
						oldcoord.Z = Map.Get_Height_GL(oldcoord);
					} else {
						oldcoord.Z = Map.Get_Height_GL(oldcoord) + BRIDGE_LEPTON_HEIGHT;
					}
					PositionCoord = oldcoord;
					FlamingGuyCoords = nextcoord;
				} else {
					FlamingGuyCoords = COORD_NONE;
					IsFlamingGuyEnd = true;
					Set_Rate(1);
					Set_Stage(Class->RunningFrames * FACING_COUNT + 1);
					return;
				}
			}
		} else {
			int z = PositionCoord.Z;
			DirType direction = DirType().Direction(Center_Coord(), FlamingGuyCoords);
			Coord newcoord = Move_Coord(PositionCoord, direction, (float)_max_distance);
			if (z <= Map.Get_Height_GL(newcoord) + 2 * LEVEL_LEPTON_H) {
				newcoord.Z = Map.Get_Height_GL(newcoord);
			} else {
				newcoord.Z = Map.Get_Height_GL(newcoord) + BRIDGE_LEPTON_HEIGHT;
			}
			PositionCoord = newcoord;
		}

		if (!IsFalling) {
			Cell position = PositionCoord.As_Cell();
			if (PositionCoord.Z >= Map.Get_Height_GL(PositionCoord) + BRIDGE_LEPTON_HEIGHT) {
				if (!Map[Get_Coord()].IsUnderBridge && !Map[Adjacent_Cell(position, FACING_W)].IsUnderBridge && !Map[Adjacent_Cell(position, FACING_N)].IsUnderBridge) {
					IsFalling = true;
				}
			}
		}
	} else {
		if (!IsFalling) {
			if (!IsFlamingGuyEnd) {
				Coord nextcoord = Next_Flaming_Guy_Coord();
				if (nextcoord != COORD_NONE) {
					FlamingGuyCoords = nextcoord;
				} else {
					FlamingGuyCoords = COORD_NONE;
					IsFlamingGuyEnd = true;
					Set_Rate(1);
					Set_Stage(Class->RunningFrames * FACING_COUNT + 1);
				}
			}
		}
	}

	if (!IsFlamingGuyEnd) {
		int stage = _min_stage;
		if (FlamingGuyCoords != COORD_NONE) {
			stage = Class->RunningFrames * (Facing_Sub(-1, ::Direction(Center_Coord(), FlamingGuyCoords).As_Dir8()));
		}
		Set_Stage(stage + Frame / _frame_divisor % MapRules::Divisor(Class->RunningFrames));
		return;
	} else {
		ShapeSet const * shape = (ShapeSet const *)Get_Image_Data();
		int stage = (shape != NULL ? shape->Get_Count() : 0) / 2 - 1;
		if (Fetch_Stage() >= stage) {
			Delete_Me();
		}
	}
}


/// <summary>
/// Fetches the next place for a burning victim to run to.
/// A man who has been set on fire heads for the nearest water in sight, and failing that
/// he takes any neighboring cell he can still get into.
/// </summary>
/// <returns>Returns with the coordinate to move to next, or COORD_NONE if the victim is
/// boxed in.</returns>
Coord AnimClass::Next_Flaming_Guy_Coord(void)
{
	bool any = false;

	Cell cell = PositionCoord.As_Cell();
	int mindist = 10000;
	Cell mincell = CELL_NONE;

	for (int x = cell.X - 5; x < cell.X + 5; x++) {
		any = true;
		for (int y = cell.Y - 5; y < cell.Y + 5; y++) {
			if (Map.In_Local_Radar(Cell(x, y))) {
				CellClass * cellptr = &Map[Cell(x, y)];
				if (cellptr->Land_Type() == LAND_WATER && !cellptr->IsUnderBridge && !cellptr->Adjacent_Cell(FACING_W).IsUnderBridge && !cellptr->Adjacent_Cell(FACING_N).IsUnderBridge) {
					int dist = cellptr->CellID != cell ? Point2D(x - cell.X, y - cell.Y).Length() : 0;
					if (x > cell.X || y > cell.Y) {
						dist -= 3;
					}
					if (dist < mindist) {
						mindist = dist;
						mincell = Cell(x, y);
					}
				}
			}
		}
	}

	if (any && mincell != CELL_NONE) {
		int dx = mincell.X - cell.X;
		int dy = mincell.Y - cell.Y;
		short ndy = 0;
		short ndx = 0;
		if (dx < 0) {
			ndx = -1;
		} else if (dx > 0) {
			ndx = 1;
		}
		if (dy < 0) {
			ndy = -1;
		} else if (dy > 0) {
			ndy = 1;
		}

		if (Is_Valid_Flaming_Guy_Cell(cell + Cell(ndx, ndy))) {
			return(Cell(cell.X + ndx, cell.Y + ndy));
		}

		if (Is_Valid_Flaming_Guy_Cell(cell + Cell(ndx, 0))) {
			return(Cell(cell.X + ndx, cell.Y).As_Coord());
		}

		if (Is_Valid_Flaming_Guy_Cell(cell + Cell(0, ndy))) {
			return(Cell(cell.X, cell.Y + ndy).As_Coord());
		}
	}

	if (CELL_NONE == Cell(0, 0)) {
		FacingType dir = Random_Pick(FACING_FIRST, FacingType(FACING_COUNT - 1));
		for (int i = 0; i < FACING_COUNT; i++) {
			Cell newcell = Adjacent_Cell(cell, FacingType((dir + i) % FACING_COUNT));
			if (Is_Valid_Flaming_Guy_Cell(newcell)) {
				return(newcell);
			}
		}
	}

	return(COORD_NONE);
}


/// <summary>
/// Can a burning victim run into the specified cell?
/// This routine is used while choosing the next step for a man who is on fire. Rock,
/// tunnels, walls and any cell already occupied by a building or vehicle turn him away.
/// </summary>
/// <returns>bool; May the animation move into this cell?</returns>
bool AnimClass::Is_Valid_Flaming_Guy_Cell(Cell const & cell)
{
	CellClass * cptr = &Map[cell];

	if (cptr->IsUnderBridge && Get_Coord().Z - LEVEL_LEPTON_H * cptr->Height > 2 * LEVEL_LEPTON_H) {
		if ((cptr->BridgeFlag.Occupy.Building || cptr->BridgeFlag.Occupy.Monolith || cptr->BridgeFlag.Occupy.Vehicle)) {
			return(false);
		}
	} else {

		if (cptr->Land_Type() == LAND_ROCK || cptr->Land_Type() == LAND_TUNNEL || cptr->Land_Type() == LAND_WALL) {
			return(false);
		}

		if (cptr->Overlay != OVERLAY_NONE && OverlayTypes[cptr->Overlay]->IsWall) {
			return(false);
		}
		if ((cptr->Flag.Occupy.Building || cptr->Flag.Occupy.Monolith || cptr->Flag.Occupy.Vehicle) || LEVEL_LEPTON_H * cptr->Height - Get_Coord().Z > 2 * LEVEL_LEPTON_H) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Restores the drawing state of every animation after a save game is loaded.
/// The alternative drawer is a pointer that cannot survive a save, so the tiberium and
/// flaming guy animations have theirs looked up again here.
/// </summary>
/// <remarks>This routine tends to the entire animation list, so it need only be called
/// once per load.</remarks>
void AnimClass::Post_Load_Game(void)
{
	for (int i = 0; i < Anims.Count(); i++) {
		AnimClass * anim = Anims[i];
		if (anim->Class->IsAnimatedTiberium) {
			CellClass * cptr = &Map[anim->Get_Coord()];
			TiberiumType tib = cptr->Tiberium_Type_Here();
			if (tib != TIBERIUM_NONE) {
				TiberiumClass * tptr = Tiberiums[tib];
				if (tptr != NULL) {
					anim->AlternativeDrawer = ColorSchemes[tptr->Color]->Converter;
				}
			}
		} else if (anim->Class->IsTiberium && anim->IsBouncing && anim->AlternativeDrawer == NULL) {
			for (int t = 0; t < Tiberiums.Count(); ++t) {
				TiberiumClass const * tptr = Tiberiums[t];
				if (Is_Blue_Tiberium_Type(tptr)
					&& tptr->Color >= 0 && tptr->Color < ColorSchemes.Count()
					&& ColorSchemes[tptr->Color] != NULL) {
					anim->AlternativeDrawer = ColorSchemes[tptr->Color]->Converter;
					break;
				}
			}
		}
		if (anim->Class->IsFlamingGuy) {
			anim->AlternativeDrawer = ColorSchemes[PlayerPtr->Scheme]->Converter;
		}
	}
}


/// <summary>
/// Fetches the persistent class identifier for animation objects.
/// The save and load machinery uses this identifier to recreate the right kind of object
/// when a game is restored.
/// </summary>
/// <param name="retval">Pointer to the location to store the class identifier at.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE AnimClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_AnimClass;
	return(S_OK);
}


/// <summary>
/// Fetches the RTTI identifier for this object.
/// The identifier lets the rest of the game recognize an animation without having to
/// perform a dynamic cast.
/// </summary>
RTTIType AnimClass::Fetch_RTTI(void) const
{
	return(RTTI_ANIM);
}
