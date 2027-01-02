/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "renderinterp.h"
#include "vfxdemo.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "actionspot.h"
#include "aircraft.h"
#include "airctype.h"
#include "airharvloco.h"
#include "airmotion.h"
#include "bgfxbackend.h"
#include "cell.h"
#include "devoptions.h"
#include "drive.h"
#include "driveturn.h"
#include "evenway.h"
#include "flightattitude.h"
#include "fly.h"
#include "vehicleattitude.h"
#include "turretsink.h"
#include "barracksdoor.h"
#include "handstairs.h"
#include "hover.h"
#include "infantryanim.h"
#include "infantryphysicsfx.h"
#include "hdpictures.h"
#include "display.h"
#include "framesmooth.h"
#include "gameclock.h"
#include "stimer.h"
#include "globals.h"
#include "idleanim.h"
#include "ilocos.h"
#include "infantry.h"
#include "ion.h"
#include "inline.h"
#include "infatype.h"
#include "jumpjetconfig.h"
#include "layer.h"
#include "mech.h"
#include "goptions.h"
#include "object.h"
#include "observerzoom.h"
#include "previewfilm.h"
#include "rules.h"
#include "spawner.h"
#include "setdownturn.h"
#include "soldierway.h"
#include "tactical.h"
#include "techno.h"
#include "tunnel.h"
#include "turnsmooth.h"
#include "unit.h"
#include "unittype.h"
#include "building.h"
#include "building3d.h"
#include "builtype.h"
#include "creature3d.h"
#include "sign3d.h"
#include "infantry3d.h"
#include "vehicle3d.h"
#include "vehicledynamics.h"
#include "walk.h"
#include "walkfeet.h"
#include "wheel.h"
#include "wheelturn.h"
#include "win.h"

#include "special.hh"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <vector>


namespace RenderInterp
{
	Point2D DrawOffset(0, 0);
	float DrawRestX = 0.0f;
	float DrawRestY = 0.0f;
	int DrawZAdjust = 0;
}


namespace
{
	struct InterpState
	{
		Coord At;
		unsigned short Body = 0;
		unsigned short Turret = 0;
		unsigned short Pitch = 0;		// Of the gun.
		DigPose::Tick Dig;				// Of a machine that tunnels.
		int Swing = 0;					// How much farther round its body is drawn after a Carryall has set it down,
		int TurretSwing = 0;			// and its turret.
		InfantryFrames::Moment Soldier;	// Infantry only.
		float AsideX = 0.0f;			// A vehicle that rolls round instead of turning on the spot (driveturn.h): how far from its place it is drawn, leptons,
		float AsideY = 0.0f;
		float Veer = 0.0f;				// how much farther round, radians,
		float TurretVeer = 0.0f;		// and how much of that its turret goes along with. An aircraft in a dogfight (airmotion.h) has them too,
		float AsideZ = 0.0f;			// and this.
		bool Flies = false;				// Then its lean, nose down and right side down, radians, with the rates a tick, and the pixels it has sunk in its bobbing.
		float LeanPitch = 0.0f;
		float LeanPitchRate = 0.0f;
		float LeanRoll = 0.0f;
		float LeanRollRate = 0.0f;
		float Bob = 0.0f;
	};

	int const HISTORY = FrameSmooth::PRESENT_HISTORY;

	/*
	 * The object's state after each of the last HISTORY ticks, slot = capture number mod HISTORY. A snap fills
	 * every slot with the new state, so a picture drawn earlier than the snap shows the object where it is now.
	 */
	struct InterpEntry
	{
		// Compared against to catch a recycled ID; never dereferenced.
		ObjectClass const * Object = nullptr;
		InterpState Ring[FrameSmooth::PRESENT_HISTORY];
		unsigned int SnapCapture = 0;	// Capture number of the last snap: slots before it hold no real motion.
		unsigned int SeenCapture = 0;
		DriveTurn::Rolling Rolls;
		EvenWay::Drive Drives;				// Of a vehicle that drives along the tables of drive.h,
		EvenWay::Glide Glides;				// of a hovercraft,
		EvenWay::March Marches;				// and of a machine on legs:
		int EvenX = 0, EvenY = 0;			// how far from its place it was drawn in the last tick, on its way.
		TurnSmooth::SteadyHeading Heading;	// Of a machine on legs: what its body is drawn at.
		std::unique_ptr<AirMotion::Flight> Flight;	// Of one in the air.
		int Strength = 0;					// It had after the last tick.
		Coord Stood = Coord(0, 0, 0);		// Of a soldier: where the simulation had him after the last tick.

		static size_t Slot(long long capture) { return(static_cast<size_t>(((capture % HISTORY) + HISTORY) % HISTORY)); }
		InterpState const & At(long long capture) const { return(Ring[Slot(capture)]); }
		InterpState & At(long long capture) { return(Ring[Slot(capture)]); }
	};

	// How a vehicle hung under its Carryall at the last tick it did (setdownturn.h).
	struct HungEntry
	{
		ObjectClass const * Object = nullptr;	// Only compared.
		unsigned short Heading = 0;
		unsigned int Capture = 0;
	};

	// One in the air, as the others see it: where the simulation has it after this tick, and how the last tick had it drawn.
	struct Flier
	{
		AircraftClass const * Craft = nullptr;
		int Foe = -1;				// The one of them it is in a dogfight with,
		bool Hunts = false;			// which it is after itself.
		double X = 0.0, Y = 0.0, Z = 0.0;
		double WasX = 0.0, WasY = 0.0;
		double AsideX = 0.0, AsideY = 0.0;
		double Phase = 0.0;
	};

	std::vector<Flier> _Fliers;
	std::unordered_map<int, HungEntry> _Hung;
	std::unordered_map<int, InterpEntry> _Entries;
	unsigned int _CaptureCount = 0;
	int _LastFrame = -1;
	bool _HasCapture = false;
	double _TickMs = 0.0;
	LONGLONG _TickStart = 0;
	LONGLONG _CaptureTime = 0;
	double _CountsPerMs = 0.0;
	LONGLONG _LastCaptureAt = 0;
	LONGLONG _WallLast = 0;
	double _WallSeconds = 0.0;
	double _GameTicks = 0.0;	// GameClock: the tick the last frame showed, never running backwards.
	double _SeenSeconds = 0.0;	// GameClock::Seen_Step, with where the two clocks stood at the last frame.
	double _SeenSpare = 0.0;
	double _SeenGame = 0.0;
	double _SeenWall = 0.0;

	// Presentation clock: once per drawn frame, how many ticks behind the latest one the picture is drawn.
	FrameSmooth::PresentClock _Clock;
	FrameSmooth::TickLength _TickLength;
	double _Behind = 0.0;
	bool _Paused = false;
	int _PauseDepth = 0;
	LONGLONG _PauseAt = 0;


	LONGLONG Now(void)
	{
		if (PreviewFilm::Running) {
			return(PreviewFilm::Counts());
		}
		LARGE_INTEGER count;
		QueryPerformanceCounter(&count);
		return(count.QuadPart);
	}


	double Counts_Per_Ms(void)
	{
		if (_CountsPerMs <= 0.0) {
			LARGE_INTEGER freq;
			QueryPerformanceFrequency(&freq);
			_CountsPerMs = static_cast<double>(freq.QuadPart) / 1000.0;
		}
		return(_CountsPerMs);
	}


	bool Is_Interpolated(ObjectClass const & object)
	{
		if (object.RTTI == RTTI_INFANTRY) {
			return(static_cast<InfantryClass const &>(object).Has_Glide_Art());
		}
		// Projectiles too: shells and missiles glide between ticks instead of stepping.
		return(FrameSmooth::Is_Interpolated_Kind(object.RTTI));
	}


	InterpEntry const * Find_Entry(ObjectClass const * object)
	{
		if (object == nullptr) {
			return(nullptr);
		}
		auto found = _Entries.find(object->ID);
		if (found == _Entries.end() || found->second.Object != object) {
			return(nullptr);
		}
		if (object->RTTI == RTTI_INFANTRY && !static_cast<InfantryClass const *>(object)->Is_Gliding()) {
			return(nullptr);
		}
		return(&found->second);
	}


	InfantryFrames::Moment Soldier_Moment(InfantryClass const & soldier)
	{
		InfantryFrames::Moment moment;
		moment.Doing = soldier.Doing;
		moment.Stage = soldier.Fetch_Stage();
		moment.Timer = soldier.Fetch_Timer();
		moment.Rate = soldier.Fetch_Rate();
		moment.Slot = soldier.Shape_Slot();
		moment.Turn = static_cast<float>(moment.Slot);
		return(moment);
	}


	int Lerp_Int(int from, int to, float alpha)
	{
		return(from + static_cast<int>(std::lround(static_cast<double>(to - from) * alpha)));
	}


	bool Walks_On_Legs(ObjectClass const & object)
	{
		return(object.RTTI == RTTI_UNIT && static_cast<UnitClass const &>(object).Class->Locomotor == CLSID_MechLocomotion);
	}


	/*
	 * The heading a walking machine's body is drawn at after this tick (TurnSmooth::SteadyHeading). Its shots, its turret and all that the
	 * simulation does keep the real one.
	 */
	unsigned short Walker_Heading(TurnSmooth::SteadyHeading & heading, UnitClass const & unit, bool snap)
	{
		unsigned short const facing = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int());
		if (!Options.SmoothTurning || Spawner_Frame_Checksum() || unit.Locomotion == nullptr) {
			heading.Reset(facing);
			return(facing);
		}
		if (snap) {
			heading.Reset(facing);
		}
		// In the air, under a Carryall or in a leap, it is turned by something else.
		bool const moving = unit.HeightAGL <= 0 && unit.Locomotion->Is_Moving();
		if (unit.HeightAGL > 0) {
			heading.Rests = false;
			heading.Marches = false;
		}
		Coord const at = unit.Get_Coord();
		Coord const head = moving ? Coord(unit.Locomotion->Head_To_Coord()) : at;
		heading.Tick(at.X, at.Y, moving, head.X, head.Y, unit.IsReverseDriving, facing,
			static_cast<unsigned short>(unit.PrimaryFacing.Desired().As_Int()), unit.Class->ROT * 256);
		return(heading.Drawn);
	}


	/*
	 * How much farther round the turret of a walking machine is drawn, radians: come to rest and with nothing to aim at, the simulation has
	 * it over its own heading, and the legs may stand a little beside that. It goes there and back at its own rate.
	 */
	float Walker_Turret(TurnSmooth::SteadyHeading const & heading, UnitClass const & unit, float last)
	{
		unsigned short const facing = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int());
		bool const ahead = heading.Rests && unit.TarCom == NULL && static_cast<unsigned short>(unit.SecondaryFacing.Desired().As_Int()) == facing;
		float const goal = ahead ? static_cast<float>(TurnSmooth::Angle_Delta(facing, heading.Drawn) * TurnSmooth::PI / 32768.0) : 0.0f;
		float const most = static_cast<float>(unit.Class->ROT * 256 * TurnSmooth::PI / 32768.0);
		return((most > 0.0f) ? last + std::clamp(goal - last, -most, most) : goal);
	}


	DigPose::Tick Dig_Tick(UnitClass const & unit, DigPose::Tick const & last)
	{
		if (unit.Class->Locomotor != CLSID_TunnelLocomotion) {
			return(DigPose::Tick());
		}
		// Hung under a carrier or on its way out of a factory it has another one.
		TunnelLocomotionClass const * const tunnel = dynamic_cast<TunnelLocomotionClass const *>(unit.Locomotion.GetInterfacePtr());
		return((tunnel != nullptr) ? DigPose::Step(last, tunnel->Dig_Stage(), static_cast<float>(tunnel->Dig_Progress())) : DigPose::Tick());
	}


	// Turns the short way round the circle.
	unsigned short Lerp_Angle(unsigned short from, unsigned short to, float alpha)
	{
		int diff = static_cast<short>(static_cast<unsigned short>(to - from));
		return(static_cast<unsigned short>(from + static_cast<int>(std::lround(diff * alpha))));
	}


	double const RADIANS_16 = DriveTurn::PI / 32768.0;		// A 16 bit facing is clockwise from north, as DriveTurn's headings are.

	// It stands or drives by itself on open ground, and the simulation turns it on the spot: a car's own path is round already (wheel.h).
	bool Rolls_Round(UnitClass const & unit)
	{
		if (unit.Class == nullptr || unit.Locomotion == nullptr || unit.Class->IsTrain || !unit.Class->IsVoxel) {
			return(false);
		}
		CLSID const & loco = unit.Class->Locomotor;
		if (loco != CLSID_DriveLocomotion && !(Is_Wheeled_Locomotion(loco) && !WheeledLocomotionClass::Car_Mode_Allowed())) {
			return(false);
		}
		return(unit.CurrentTube < 0 && unit.HeightAGL <= 0 && !unit.IsFalling && !unit.IsSinking && !unit.IsTethered && !unit.IsInLimbo && !unit.IsOnBridge);
	}


	// What the simulation has done with a vehicle in the tick being captured, as DriveTurn asks for it.
	struct DrivenTick
	{
		DriveTurn::Gear Gear;
		double Dx = 0.0, Dy = 0.0;
		double Before = 0.0, Now = 0.0;
		double Whole = 0.0;
		bool Moving = false;
		bool Rolls = false;
		bool Back = false;
	};


	DrivenTick Tick_Of(InterpEntry const & entry, UnitClass const & unit, Coord const & at, unsigned short body)
	{
		InterpState const & last = entry.At(static_cast<long long>(_CaptureCount) - 1);
		DrivenTick tick;
		tick.Before = double(last.Body) * RADIANS_16;
		tick.Now = double(body) * RADIANS_16;
		tick.Dx = double(at.X - last.At.X);
		tick.Dy = double(at.Y - last.At.Y);
		tick.Moving = unit.Locomotion->Is_Moving();
		tick.Rolls = tick.Moving && tick.Dx == 0.0 && tick.Dy == 0.0 && body != last.Body;
		unsigned short const desired = static_cast<unsigned short>(unit.PrimaryFacing.Desired().As_Int());
		tick.Whole = double(static_cast<short>(static_cast<unsigned short>(desired - last.Body))) * RADIANS_16;
		tick.Back = unit.IsReverseDriving || (tick.Rolls && unit.Is_Reversing());
		Vehicle3D::Turning_Circle(unit, tick.Gear.Radius, tick.Gear.Axle);
		return(tick);
	}


	// A vehicle that begins to roll round in this tick.
	struct Rounder
	{
		UnitClass const * Unit = nullptr;
		DriveTurn::Gear Gear;
		DriveTurn::Round Round;
		Coord At;						// Where the simulation has it.
		double Ticks = 1.0;				// So long it takes,
		double Tight = 0.0;				// on this share of its full curve; 0 is on the spot.
		double Checked = -1.0;			// For that much, ground and whatever stands about it leave it the room.

		double Apart(Rounder const & other) const
		{
			return(std::hypot(At.X + Round.X - other.At.X - other.Round.X, At.Y + Round.Y - other.At.Y - other.Round.Y));
		}

		// Where it is drawn after so many ticks.
		void Place(double ticks, double & x, double & y) const
		{
			DriveTurn::Way_Round(Gear, Tight, Round.From, Round.Turned * std::min(ticks / Ticks, 1.0), Round.Way, x, y);
			x += At.X + Round.X;
			y += At.Y + Round.Y;
		}
	};
	std::vector<Rounder> _Rounders;
	std::unordered_map<int, int> _RounderOf;		// By the vehicle's ID.


	// How near two machines may be drawn that were so far apart before. In the narrowest curves they may all but touch.
	double Nearest(double apart, double tight)
	{
		static double const NEXT_TO = 215.0;		// Two that stand side by side are a cell apart, 256.
		bool const narrow = tight < 0.7;
		return(std::min(NEXT_TO - (narrow ? 25.0 : 0.0), apart - (narrow ? 12.0 : 1.0)));
	}


	/*
	 * No other machine is in the way of that curve. One that is in a turn already counts where it will be when that is over, and one that
	 * drives gets on meanwhile, as far as the cell it is on its way into. What begins a turn in this very tick is not looked at here
	 * (Agree_On_Rounds).
	 */
	bool Is_Clear_Of_Others(Rounder const & it)
	{
		Cell const own = it.At.As_Cell();
		for (int dy = -2; dy <= 2; dy++) {
			for (int dx = -2; dx <= 2; dx++) {
				Cell const cell(own.X + dx, own.Y + dy);
				if (!Map.In_Radar(cell)) {
					continue;
				}
				for (ObjectClass const * other = Map[cell].Cell_Occupier(); other != nullptr; other = other->Next) {
					if (other == it.Unit || (other->RTTI != RTTI_UNIT && other->RTTI != RTTI_AIRCRAFT) || _RounderOf.contains(other->ID)) {
						continue;
					}
					Coord const there = other->Center_Coord();
					double aside_x = 0.0, aside_y = 0.0;
					auto const entry = _Entries.find(other->ID);
					if (entry != _Entries.end() && entry->second.Object == other) {
						entry->second.Rolls.Goes_To(aside_x, aside_y);
					}
					double const x = there.X + aside_x;
					double const y = there.Y + aside_y;
					double on_x = 0.0, on_y = 0.0, on_ticks = 1.0;
					if (UnitClass const * const driver = (other->RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(other) : nullptr;
						driver != nullptr && driver->Locomotion != nullptr && driver->Locomotion->Is_Moving_Now()) {
						Coord const head = driver->Locomotion->Head_To_Coord();
						if (head != COORD_NONE && !driver->PrimaryFacing.Is_Rotating()) {
							on_x = double(head.X - there.X);
							on_y = double(head.Y - there.Y);
							on_ticks = std::hypot(on_x, on_y) / std::max(driver->Get_Max_Speed() * (0.5 + 0.5 * driver->Speed), 1.0);
						}
					}
					double const nearest = Nearest(std::hypot(it.At.X + it.Round.X - x, it.At.Y + it.Round.Y - y), it.Tight);
					for (int step = 1; step <= 4; step++) {
						double own_x, own_y;
						double const ticks = it.Ticks * step / 4.0;
						double const on = std::min(ticks / std::max(on_ticks, 1.0), 1.0);
						it.Place(ticks, own_x, own_y);
						if (std::hypot(own_x - x - on_x * on, own_y - y - on_y * on) < nearest) {
							return(false);
						}
					}
				}
			}
		}
		return(true);
	}


	// Two that roll round at the same time come too near each other on the way.
	bool Do_Meet(Rounder const & one, Rounder const & other)
	{
		double const nearest = Nearest(one.Apart(other), std::max(one.Tight, other.Tight));
		double const ticks = std::max(one.Ticks, other.Ticks);
		for (int step = 1; step <= 6; step++) {
			double x, y, other_x, other_y;
			one.Place(ticks * step / 6.0, x, y);
			other.Place(ticks * step / 6.0, other_x, other_y);
			if (std::hypot(x - other_x, y - other_y) < nearest) {
				return(true);
			}
		}
		return(false);
	}


	/*
	 * The middle and the outer side of that curve stay on ground it could drive on, at its own height or up and down a slope, and clear of
	 * whatever stands there. Read only.
	 */
	bool Is_Open_Ground(Rounder const & it)
	{
		static double const HALF_WIDE = 88.0;
		UnitClass const & unit = *it.Unit;
		Coord const & at = it.At;
		Cell const own = at.As_Cell();
		int const height = Map.Get_Height_GL(at);
		for (int step = 1; step <= 4; step++) {
			double x, y;
			DriveTurn::Way_Round(it.Gear, it.Tight, it.Round.From, it.Round.Turned * step / 4.0, it.Round.Way, x, y);
			double const beside = std::hypot(x, y);
			for (int side = 0; side < 2; side++) {
				double const out = side ? 1.0 + HALF_WIDE / std::max(beside, 1.0) : 1.0;
				Coord const there(at.X + static_cast<int>(std::lround(it.Round.X + x * out)), at.Y + static_cast<int>(std::lround(it.Round.Y + y * out)), at.Z);
				Cell const cell = there.As_Cell();
				if (cell == own) {
					continue;
				}
				if (!Map.In_Radar(cell)) {
					return(false);
				}
				CellClass const & ground = Map[cell];
				if (ground.IsUnderBridge || std::abs(Map.Get_Height_GL(there) - height) >= CELL_LEPTON_W / 2
					|| !ground.Is_Clear_To_Move(unit.Class->Speed, true, true, -1, MZONE_NORMAL, -1, false)) {
					return(false);
				}
				for (ObjectClass const * other = ground.Cell_Occupier(); other != nullptr; other = other->Next) {
					if (other == &unit || other->RTTI == RTTI_INFANTRY || other->RTTI == RTTI_UNIT || other->RTTI == RTTI_AIRCRAFT) {
						continue;		// The machines were seen to above.
					}
					if (other->RTTI == RTTI_BUILDING) {
						BuildingTypeClass const * const type = static_cast<BuildingClass const *>(other)->Class;
						if (type->IsInvisibleInGame || type->IsLandmine || type->IsLimpetMine) {
							continue;	// Nothing that is in its way (DriveLocomotionClass::Is_Room_Beside).
						}
					}
					// Beside a thing that stands there only a narrow curve.
					if (other->RTTI == RTTI_BUILDING || it.Tight > 0.5) {
						return(false);
					}
				}
			}
		}
		return(true);
	}


	/*
	 * Those that begin to roll round in this tick agree on how wide each of them goes. In a group ordered off together all do so at once: one
	 * that asked alone would find the others still standing where they are about to leave.
	 */
	void Agree_On_Rounds(bool snap_all)
	{
		_Rounders.clear();
		_RounderOf.clear();
		if (snap_all || !Options.SmoothTurning || Spawner_Frame_Checksum()) {
			return;
		}
		for (int layer = LAYER_FIRST; layer < LAYER_COUNT; layer++) {
			for (int i = 0; i < DisplayClass::Layer[layer].Count(); i++) {
				ObjectClass const * const object = DisplayClass::Layer[layer][i];
				if (object == nullptr || object->ID <= 0 || object->RTTI != RTTI_UNIT) {
					continue;
				}
				UnitClass const & unit = *static_cast<UnitClass const *>(object);
				auto const found = _Entries.find(unit.ID);
				unsigned short const body = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int());
				if (found == _Entries.end() || found->second.Object != object || found->second.SeenCapture != _CaptureCount - 1
					|| found->second.At(_CaptureCount - 1).Body == body || !Rolls_Round(unit)) {
					continue;
				}
				Rounder next;
				Coord at = unit.Center_Coord();
				at.X += found->second.EvenX;		// As it was drawn in the last tick (Go_Evenly).
				at.Y += found->second.EvenY;
				DrivenTick const tick = Tick_Of(found->second, unit, at, body);
				if (!found->second.Rolls.Begins(tick.Gear, tick.Before, tick.Now, tick.Rolls, tick.Back, tick.Whole, next.Round)) {
					continue;
				}
				double const rate = next.Round.Share * std::fabs(std::remainder(tick.Now - tick.Before, 2.0 * DriveTurn::PI));
				next.Unit = &unit;
				next.Gear = tick.Gear;
				next.At = unit.Center_Coord();
				next.Ticks = std::max(std::fabs(next.Round.Turned) / rate, 1.0);
				next.Tight = next.Round.Widest;
				_RounderOf[unit.ID] = static_cast<int>(_Rounders.size());
				_Rounders.push_back(next);
			}
		}

		std::vector<std::pair<int, int>> pairs;
		for (int one = 0; one < static_cast<int>(_Rounders.size()); one++) {
			for (int other = one + 1; other < static_cast<int>(_Rounders.size()); other++) {
				if (_Rounders[one].Apart(_Rounders[other]) < 3.0 * CELL_LEPTON) {
					pairs.emplace_back(one, other);
				}
			}
		}
		auto const narrow = [](Rounder & it) {
			it.Tight -= DriveTurn::TIGHTER;
			if (it.Tight < DriveTurn::TIGHTEST) {
				it.Tight = 0.0;
			}
		};
		for (bool settled = false; !settled; ) {
			settled = true;
			for (Rounder & it : _Rounders) {
				while (it.Tight > 0.0 && it.Checked != it.Tight) {
					if (DriveTurn::Stays_Near(it.Gear, it.Round, it.Tight) && Is_Clear_Of_Others(it) && Is_Open_Ground(it)) {
						it.Checked = it.Tight;
					} else {
						narrow(it);
						settled = false;
					}
				}
			}
			for (auto const & [one, other] : pairs) {
				Rounder & a = _Rounders[one];
				Rounder & b = _Rounders[other];
				while ((a.Tight > 0.0 || b.Tight > 0.0) && Do_Meet(a, b)) {
					narrow(b.Tight > a.Tight ? b : a);		// The one that takes more room gives way.
					settled = false;
				}
			}
		}
	}


	// A place on the ground is that far beside, on the ground as it is there; one on a bridge stays on it.
	void Move_Aside(Coord & place, double x, double y, bool on_bridge)
	{
		int const ground = on_bridge ? 0 : Map.Get_Height_GL(place);
		place.X += static_cast<int>(std::lround(x));
		place.Y += static_cast<int>(std::lround(y));
		if (!on_bridge) {
			place.Z += Map.Get_Height_GL(place) - ground;
		}
	}


	// The same on the way a vehicle or a soldier takes. Where a bridge ends, the ground beside the deck lies far below it: no slope is that steep.
	void Move_Along(Coord & place, int x, int y, bool on_bridge)
	{
		int const height = place.Z;
		Move_Aside(place, x, y, on_bridge);
		if (std::abs(place.Z - height) > std::abs(x) + std::abs(y) + 1) {
			place.Z = height;
		}
	}


	// Lets the tables of drive.h be read here, and where a vehicle is on them. No object of it is ever made.
	struct DriveLook : public DriveLocomotionClass
	{
		// The table a vehicle is on; none while it stands or turns on the spot, nor in and out of a refinery: those two end at the dock.
		static EvenWay::Table const * Table_Of(DriveLocomotionClass const & loco)
		{
			static EvenWay::Table tables[std::size(TrackControl)];
			int const number = loco.*(&DriveLook::TrackNumber);
			if (!(loco.*(&DriveLook::IsDriving)) || loco.*(&DriveLook::IsOnShortTrack) || loco.*(&DriveLook::HeadToCoord) == COORD_NONE
				|| number < 0 || number >= static_cast<int>(std::size(TrackControl)) || number == BACKUP_INTO_REFINERY || number == OUT_OF_REFINERY) {
				return(nullptr);
			}
			TurnTrackType const & control = TrackControl[number];
			if (control.Track <= 0) {
				return(nullptr);
			}
			EvenWay::Table & table = tables[number];
			if (table.Steps == 0) {
				RawTrackType const & raw = RawTracks[control.Track - 1];
				int step = 0;
				do {
					Dir256 dir = static_cast<Dir256>(WheeledTurn::Sanitize_Track_Raw_Facing(control.Track, step, static_cast<int>(raw.Track[step].Facing)));
					Point2D const at = Transform_Track_Point(raw.Track[step].Offset, dir, control.Flag, Coord(0, 0, 0));
					table.Step_To(at.X, at.Y, static_cast<int>(dir));
					step++;
				} while (raw.Track[step].Offset != Point2D(0, 0));
				table.Leaves = (raw.Jump > 0) ? raw.Jump + 1 : 0;
				table.Enters = std::max(raw.Entry, 0);
			}
			return(&table);
		}

		// One tick of a vehicle that is here on this table and goes on in that direction from the table's end.
		static EvenWay::Place Tick(DriveLocomotionClass const & loco, EvenWay::Table const & table, EvenWay::Drive & drives, FacingType next, Coord const & at, double faces)
		{
			Coord const & end = loco.*(&DriveLook::HeadToCoord);
			FacingType const leaves = DirType(TrackControl[loco.*(&DriveLook::TrackNumber)].Facing).As_Facing();
			bool const turns = next >= FACING_FIRST && next < FACING_COUNT && next != leaves;
			return(drives.Tick(table, end.X, end.Y, loco.*(&DriveLook::TrackIndex), loco.*(&DriveLook::SpeedAccum), turns,
				EvenWay::Place{ double(at.X - end.X), double(at.Y - end.Y), faces }));
		}
	};


	// One tick of a hovercraft on its way to the middle of the next cell. What it drifts (vehicledynamics.h) is beside that way.
	EvenWay::Place Glide_Evenly(EvenWay::Glide & glides, HoverLocomotionClass const & hover, UnitClass const & unit, Coord const & at)
	{
		Coord const head = unit.Locomotion->Head_To_Coord();
		if (head.X == at.X && head.Y == at.Y) {
			glides.Reset();
			return(EvenWay::Place());
		}
		Coord const goal = unit.Locomotion->Destination();
		int const drift_x = hover.Has_Hover_Dyn() ? hover.Drift_X_Q8() / VehicleDynamics::Q8 : 0;
		int const drift_y = hover.Has_Hover_Dyn() ? hover.Drift_Y_Q8() / VehicleDynamics::Q8 : 0;
		return(glides.Tick(at.X - drift_x, at.Y - drift_y, head.X, head.Y, goal == COORD_NONE || goal.As_Cell() == head.As_Cell()));
	}


	// One tick of a machine on legs. Its path begins with the step it is on, and with the next one as soon as it has been put on the middle.
	EvenWay::Place March_Evenly(EvenWay::March & marches, UnitClass const & unit, Coord const & at)
	{
		Coord const head = unit.Locomotion->Head_To_Coord();
		Coord const goal = unit.Locomotion->Destination();
		FacingType next = FACING_NONE;
		if (goal != COORD_NONE && goal.As_Cell() != head.As_Cell() && unit.Path[0] != FACING_NONE) {
			next = unit.Path[marches.Put_There(at.X, at.Y, head.X, head.Y) ? 0 : 1];
		}
		Coord after = head;
		int stands = 1;
		if (next >= FACING_FIRST && next < FACING_COUNT) {
			after = Coord(Adjacent_Cell(head.As_Cell(), next));
			// On the middle it stands until the simulation has turned it toward that one.
			int const turn = TurnSmooth::Angle_Delta(static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int()),
				static_cast<unsigned short>(DirType(next).As_Int() + (unit.IsReverseDriving ? 0x8000 : 0)));
			stands = (unit.Class->ROT > 0) ? std::abs(turn) / (unit.Class->ROT * 256) : 1;
		}
		return(marches.Tick(at.X, at.Y, head.X, head.Y, after.X, after.Y, stands));
	}


	/*
	 * One tick of a vehicle that drives along the tables of drive.h, hovers or walks on legs: it is drawn going evenly over the cells
	 * (evenway.h), and what is taken from the way it is drawn on goes with it, tracks, wheels and feet, the nod of the hull and its rest on a
	 * slope. A car that finds its own way (wheel.h) goes evenly by itself.
	 */
	void Go_Evenly(InterpEntry & entry, UnitClass const & unit, bool snap, InterpState & state)
	{
		bool const own_way = Is_Wheeled_Locomotion(unit.Class->Locomotor) && !unit.Class->IsTrain && WheeledLocomotionClass::Car_Mode_Allowed();
		bool const as_it_is = snap || own_way || unit.CurrentTube >= 0 || !Options.SmoothTurning || Spawner_Frame_Checksum();
		ILocomotion const * const loco = as_it_is ? nullptr : unit.Locomotion.GetInterfacePtr();
		DriveLocomotionClass const * const drive = dynamic_cast<DriveLocomotionClass const *>(loco);
		HoverLocomotionClass const * const hover = (drive == nullptr) ? dynamic_cast<HoverLocomotionClass const *>(loco) : nullptr;
		EvenWay::Table const * const table = (drive != nullptr) ? DriveLook::Table_Of(*drive) : nullptr;
		EvenWay::Place aside;

		if (table != nullptr) {
			aside = DriveLook::Tick(*drive, *table, entry.Drives, unit.Path[0], state.At, double(state.Body) / 256.0 + (unit.IsReverseDriving ? 128.0 : 0.0));
		} else {
			entry.Drives.Reset();
		}
		if (hover != nullptr) {
			aside = Glide_Evenly(entry.Glides, *hover, unit, state.At);
		} else {
			entry.Glides.Reset();
		}
		if (dynamic_cast<MechLocomotionClass const *>(loco) != nullptr) {
			aside = March_Evenly(entry.Marches, unit, state.At);
		} else {
			entry.Marches.Reset();
		}

		entry.EvenX = static_cast<int>(std::lround(aside.X));
		entry.EvenY = static_cast<int>(std::lround(aside.Y));
		if (entry.EvenX != 0 || entry.EvenY != 0) {
			Move_Along(state.At, entry.EvenX, entry.EvenY, unit.IsOnBridge);
		}
		if (aside.Faces != 0.0) {
			// While it is drawn at the same place its heading stays too: it is not turning on the spot.
			InterpState const & last = entry.At(static_cast<long long>(_CaptureCount) - 1);
			unsigned short const heading = (state.At.X == last.At.X && state.At.Y == last.At.Y) ? last.Body
				: static_cast<unsigned short>(state.Body + static_cast<int>(std::lround(aside.Faces * 256.0)));
			int const turn = static_cast<short>(static_cast<unsigned short>(heading - state.Body));
			// The turret as in Roll_Round.
			double const off = std::abs(static_cast<int>(static_cast<short>(static_cast<unsigned short>(state.Turret - state.Body)))) * RADIANS_16;
			state.Turret = static_cast<unsigned short>(state.Turret + static_cast<int>(std::lround(turn * std::clamp(1.5 - off / 0.2, 0.0, 1.0))));
			state.Body = heading;
		}
	}


	/*
	 * One tick of a soldier on foot: how far he is into the walk, and where he is drawn. In the simulation he stands still for a tick at
	 * every cell (soldierway.h).
	 */
	void Walk_On(InterpEntry & entry, InfantryClass const & soldier, bool snap, InterpState & state)
	{
		Coord const at = state.At;
		bool const moved = at.X != entry.Stood.X || at.Y != entry.Stood.Y;
		entry.Stood = at;
		if (soldier.Locomotion == NULL) {
			return;
		}
		InterpState const & last = entry.At(static_cast<long long>(_CaptureCount) - 1);
		InfantryFrames::Moment & moment = state.Soldier;
		bool const walks = soldier.Locomotion->Is_Really_Moving_Now();
		int const speed = const_cast<InfantryClass &>(soldier).Current_Speed();		// Only reads.
		if (moment.Doing == DO_WALK || moment.Doing == DO_CRAWL || (walks && (moment.Doing == DO_LIE_DOWN || moment.Doing == DO_GET_UP))) {
			int const nominal = soldier.Get_Max_Speed();
			int const crawl = soldier.Class->DoControls[DO_CRAWL].Count;
			moment.WalkPace = SoldierWay::Pace(false, speed, nominal) / static_cast<float>(std::max(soldier.Class->DoControls[DO_WALK].Count, 1));
			moment.CrawlPace = (crawl > 0) ? SoldierWay::Pace(true, speed, nominal) / static_cast<float>(crawl) : moment.WalkPace;
			moment.Walked = (snap ? 0.0f : last.Soldier.Walked) + moment.WalkPace;
			moment.Crawled = (snap ? 0.0f : last.Soldier.Crawled) + moment.CrawlPace;
		}

		if (snap || Spawner_Frame_Checksum() || soldier.CurrentTube != -1 || soldier.IsFalling || (soldier.HeightAGL > 0 && !soldier.IsOnBridge)
			|| dynamic_cast<WalkLocomotionClass const *>(soldier.Locomotion.GetInterfacePtr()) == NULL) {
			return;
		}
		Coord const head = soldier.Locomotion->Head_To_Coord();
		SoldierWay::Place const drawn = SoldierWay::Step({ double(last.At.X), double(last.At.Y) }, { double(at.X), double(at.Y) }, moved,
			{ double(head.X), double(head.Y) }, walks ? speed : 0);
		Move_Along(state.At, static_cast<int>(std::lround(drawn.X - at.X)), static_cast<int>(std::lround(drawn.Y - at.Y)), soldier.IsOnBridge);
	}


	// One tick of a vehicle that rolls round where the simulation turns it on the spot (driveturn.h).
	void Roll_Round(InterpEntry & entry, UnitClass const & unit, bool snap, InterpState & state)
	{
		if (snap || !Options.SmoothTurning || Spawner_Frame_Checksum()) {
			entry.Rolls.Reset();
			return;
		}
		if (!Rolls_Round(unit)) {
			entry.Rolls.Give_Up();
		} else {
			DrivenTick const tick = Tick_Of(entry, unit, state.At, state.Body);
			entry.Rolls.Tick(tick.Gear, tick.Dx, tick.Dy, tick.Before, tick.Now, tick.Rolls, tick.Back, tick.Moving, tick.Whole,
				[&](double, double, double tight, double, double, double) {
					auto const agreed = _RounderOf.find(unit.ID);
					return(agreed != _RounderOf.end() && tight <= _Rounders[agreed->second].Tight);
				});
		}
		if (!entry.Rolls.On) {
			return;
		}
		state.AsideX = static_cast<float>(entry.Rolls.X);
		state.AsideY = static_cast<float>(entry.Rolls.Y);
		state.Veer = static_cast<float>(entry.Rolls.Veer);
		// A turret that points ahead lies on the hull; one that aims stays on its target.
		double const off = std::abs(static_cast<int>(static_cast<short>(static_cast<unsigned short>(state.Turret - state.Body)))) * RADIANS_16;
		state.TurretVeer = state.Veer * static_cast<float>(std::clamp(1.5 - off / 0.2, 0.0, 1.0));
	}


	double const TROOPER_LEANS = 0.22;				// A jump jet soldier at full speed leans this far ahead, radians.
	double const ROOM_TO_FIGHT = 200.0;				// Lower than this none is in a dogfight.
	double const DOGFIGHT_REACH = 2.5 * CELL_LEPTON;	// So much farther than its weapon shoots it takes place.


	// The aircraft in the air this one is after, once it is near enough for a dogfight.
	AircraftClass const * Hunted(AircraftClass const & air)
	{
		if (air.CurrentMission != MISSION_ATTACK || air.TarCom == NULL || !air.Can_Engage_Air()) {
			return(nullptr);
		}
		AircraftClass const * const other = static_cast<AbstractClass const *>(air.TarCom)->As_AircraftClass();
		if (other == nullptr || other == &air || !other->IsActive || other->IsInLimbo || other->Strength <= 0 || other->HeightAGL < ROOM_TO_FIGHT) {
			return(nullptr);
		}
		Coord const off = other->Center_Coord() - air.Center_Coord();
		double const range = air.Class->IsHTOL
			? double(std::max(air.Weapon_Range(0), air.Weapon_Range(1)))
			: double(air.Weapon_Range(0));
		return((std::hypot(double(off.X), double(off.Y)) <= range + DOGFIGHT_REACH) ? other : nullptr);
	}


	// How freely it flies in a dogfight, 0 for one that takes no part in any: what lands and a Dropship keep to their way.
	double Dogfights(AircraftClass const & air, bool hunts)
	{
		if (air.Strength <= 0 || air.Class->IsDropship || air.Class->IsHunterSeeker || air.HeightAGL < ROOM_TO_FIGHT) {
			return(0.0);
		}
		FlyLocomotionClass const * const fly = dynamic_cast<FlyLocomotionClass const *>(air.Locomotion.GetInterfacePtr());
		if (fly == nullptr || fly->Is_Landing_Now() || fly->Is_Taking_Off_Now()) {
			return(0.0);
		}
		if (air.Class->IsHTOL) {
			if (fly->HTOL_Phase() != HTOL_NONE) {
				return(0.0);
			}
			return(hunts ? 1.0 : 0.85);
		}
		if (hunts) {
			return(1.0);
		}
		// Hunted only. A bomber on its run and one that comes in to land get out of the way a little at most.
		double const most = air.Has_Toted_Vehicle() ? 0.35 : air.Can_Engage_Air() ? 1.0 : (air.Class->MaxSpeed >= 43) ? 0.9 : 0.5;
		if (air.CurrentMission == MISSION_ATTACK && air.TarCom != NULL) {
			return(std::min(most, 0.35));
		}
		if (air.NavCom == NULL) {
			return(most);
		}
		Coord const left = static_cast<AbstractClass const *>(air.NavCom)->Center_Coord() - air.Center_Coord();
		return(most * AirMotion::Smooth((std::hypot(double(left.X), double(left.Y)) - 2.0 * CELL_LEPTON) / (4.0 * CELL_LEPTON)));
	}


	// Who is in the air and who fights whom there: looked up before the first of them is moved, so their order makes no difference.
	void Note_Fliers(void)
	{
		_Fliers.clear();
		if (Spawner_Frame_Checksum()) {
			return;
		}
		for (int i = 0; i < Aircraft.Count(); i++) {
			AircraftClass const * const air = Aircraft[i];
			if (air == nullptr || !air->IsActive || air->IsInLimbo || air->Class == nullptr || air->HeightAGL < ROOM_TO_FIGHT) {
				continue;
			}
			Coord const at = air->Center_Coord();
			Flier flier;
			flier.Craft = air;
			flier.X = at.X;
			flier.Y = at.Y;
			flier.Z = at.Z;
			flier.WasX = at.X;
			flier.WasY = at.Y;
			auto const found = _Entries.find(air->ID);
			if (found != _Entries.end() && found->second.Object == air && found->second.Flight) {
				InterpState const & last = found->second.At(static_cast<long long>(_CaptureCount) - 1);
				flier.AsideX = last.AsideX;
				flier.AsideY = last.AsideY;
				flier.WasX = double(last.At.X) + last.AsideX;
				flier.WasY = double(last.At.Y) + last.AsideY;
				flier.Phase = found->second.Flight->Phase;
			}
			_Fliers.push_back(flier);
		}
		if (!Options.SmoothTurning) {
			return;
		}
		int const count = static_cast<int>(_Fliers.size());
		for (Flier & flier : _Fliers) {
			AircraftClass const * const after = Hunted(*flier.Craft);
			for (int i = 0; after != nullptr && i < count; i++) {
				if (_Fliers[i].Craft == after) {
					flier.Foe = i;
					flier.Hunts = true;
				}
			}
		}
		// One that is only hunted has to do with the nearest that hunts it.
		for (int own = 0; own < count; own++) {
			if (_Fliers[own].Hunts) {
				continue;
			}
			double nearest = 0.0;
			for (int i = 0; i < count; i++) {
				if (!_Fliers[i].Hunts || _Fliers[i].Foe != own) {
					continue;
				}
				double const apart = std::hypot(_Fliers[i].X - _Fliers[own].X, _Fliers[i].Y - _Fliers[own].Y);
				if (_Fliers[own].Foe < 0 || apart < nearest) {
					_Fliers[own].Foe = i;
					nearest = apart;
				}
			}
		}
	}


	void Set_Lean(AirMotion::Flight const & flight, AirMotion::Moment const & now, InterpState & state)
	{
		state.Flies = true;
		state.LeanPitch = static_cast<float>(flight.Pitch);
		state.LeanPitchRate = static_cast<float>(flight.PitchRate * now.Seconds);
		state.LeanRoll = static_cast<float>(flight.Roll);
		state.LeanRollRate = static_cast<float>(flight.RollRate * now.Seconds);
	}


	// One tick of an aircraft in the air (airmotion.h).
	void Fly(InterpEntry & entry, AircraftClass const & air, bool snap, InterpState & state)
	{
		if (Spawner_Frame_Checksum() || air.Class == nullptr || air.HeightAGL <= 0) {
			entry.Flight.reset();
			entry.Strength = air.Strength;
			return;
		}
		if (!entry.Flight) {
			entry.Flight = std::make_unique<AirMotion::Flight>();
			entry.Strength = air.Strength;
		} else if (snap) {
			entry.Flight->Reset();
		}
		AirMotion::Flight & flight = *entry.Flight;

		AirMotion::Gear gear;
		gear.Kind = air.Class->IsDropship ? AirMotion::Craft::Dropship : air.Class->IsHTOL ? AirMotion::Craft::Jet : AirMotion::Craft::Copter;
		gear.Speed = std::max(1.0, static_cast<double>(air.Class->MaxSpeed));
		gear.Pitch = static_cast<double>(air.Class->PitchAngle);
		gear.Loaded = air.Has_Toted_Vehicle();

		AirMotion::Moment now;
		double const tick_ms = RenderInterp::Tick_Ms();
		if (tick_ms > 0.0) {
			now.Seconds = tick_ms / 1000.0;
		}
		now.X = state.At.X;
		now.Y = state.At.Y;
		now.Z = state.At.Z;
		now.Nose = double(state.Turret) * RADIANS_16;		// Its body turns by this one.
		now.Height = double(air.HeightAGL) - double(const_cast<AircraftClass &>(air).Landing_Altitude());
		now.Gust = IonStormClass::Render_Wind_Storm();
		now.Falls = air.Strength <= 0;
		now.IsHit = air.Strength < entry.Strength;
		entry.Strength = air.Strength;

		int own = 0;
		while (own < static_cast<int>(_Fliers.size()) && _Fliers[own].Craft != &air) {
			own++;
		}
		if (own < static_cast<int>(_Fliers.size())) {
			Flier const & me = _Fliers[own];
			if (me.Foe >= 0) {
				Flier const & foe = _Fliers[me.Foe];
				int const low = std::min(static_cast<int>(air.ID), static_cast<int>(foe.Craft->ID));
				int const high = std::max(static_cast<int>(air.ID), static_cast<int>(foe.Craft->ID));
				now.Fight = Dogfights(air, me.Hunts);
				now.FoeX = foe.X;
				now.FoeY = foe.Y;
				now.FoeZ = foe.Z;
				now.FoeAsideX = foe.AsideX;
				now.FoeAsideY = foe.AsideY;
				now.FoeSpeed = std::max(1.0, static_cast<double>(foe.Craft->Class->MaxSpeed));
				now.FoePhase = foe.Phase;
				now.Side = ((low * 73 + high * 31) & 4) ? 1 : -1;
				now.Above = (air.ID == low) ? 1 : -1;
				now.IsPair = foe.Foe == own;
				now.Hunts = me.Hunts;
			}
			if (air.Class->IsHTOL) {
				FlyLocomotionClass const * const fly = dynamic_cast<FlyLocomotionClass const *>(air.Locomotion.GetInterfacePtr());
				bool const free_air = (air.Strength > 0 && air.HeightAGL >= ROOM_TO_FIGHT &&
					fly != nullptr && !fly->Is_Landing_Now() && !fly->Is_Taking_Off_Now() && fly->HTOL_Phase() == HTOL_NONE);
				if (free_air) {
					int nearest_foe_id = -1;
					double nearest_foe_d = 1.0e9;
					for (Flier const & other : _Fliers) {
						if (other.Craft == &air) {
							continue;
						}
						bool const enemy = (air.House != nullptr && other.Craft->House != nullptr && !air.House->Is_Ally(other.Craft->House));
						if (enemy || now.Fight > 0.0 || flight.Is_Aside()) {
							AirMotion::Keep_Apart(me.WasX - other.WasX, me.WasY - other.WasY, air.ID, other.Craft->ID, now.CrowdX, now.CrowdY);
							if (enemy) {
								double const d = std::hypot(me.X - other.X, me.Y - other.Y);
								if (d < nearest_foe_d) {
									nearest_foe_d = d;
									nearest_foe_id = other.Craft->ID;
								}
							}
						}
					}
					if (me.Foe < 0 && nearest_foe_id >= 0) {
						now.Above = (air.ID < nearest_foe_id) ? 1 : -1;
					}
				}
			} else if (now.Fight > 0.0 || flight.Is_Aside()) {
				for (Flier const & other : _Fliers) {
					if (other.Craft != &air) {
						AirMotion::Keep_Apart(me.WasX - other.WasX, me.WasY - other.WasY, air.ID, other.Craft->ID, now.CrowdX, now.CrowdY);
					}
				}
			}
		}

		flight.Tick(gear, now, air.ID);
		state.AsideX = static_cast<float>(flight.AsideX);
		state.AsideY = static_cast<float>(flight.AsideY);
		state.AsideZ = static_cast<float>(flight.AsideZ);
		state.Veer = static_cast<float>(flight.Veer);
		state.TurretVeer = state.Veer;
		state.Bob = static_cast<float>(flight.Bob);
		Set_Lean(flight, now, state);
	}


	// One tick of a harvester that flies: its lean.
	void Fly(InterpEntry & entry, UnitClass const & unit, bool snap, InterpState & state)
	{
		if (!unit.Is_Aerial_Harvester() || Spawner_Frame_Checksum() || !unit.Is_Aerial_Flight_Active()) {
			entry.Flight.reset();
			return;
		}
		if (!entry.Flight) {
			entry.Flight = std::make_unique<AirMotion::Flight>();
		} else if (snap) {
			entry.Flight->Reset();
		}
		AirMotion::Gear gear;
		gear.Kind = AirMotion::Craft::Harvester;
		gear.Speed = std::max(1.0, static_cast<double>(unit.Locomotion->Apparent_Speed()));
		gear.Pitch = AirHarv::Flight_Pitch_Rad(AirHarv::STATE_CRUISING, 1.0, 1.0);
		AirMotion::Moment now;
		double const tick_ms = RenderInterp::Tick_Ms();
		if (tick_ms > 0.0) {
			now.Seconds = tick_ms / 1000.0;
		}
		now.X = state.At.X;
		now.Y = state.At.Y;
		now.Z = state.At.Z;
		now.Nose = double(state.Body) * RADIANS_16;
		AirHarvLocomotionClass const * const air = dynamic_cast<AirHarvLocomotionClass const *>(unit.Locomotion.GetInterfacePtr());
		now.Height = (air != nullptr) ? double(unit.PositionCoord.Z - air->Surface_Z_Below(unit.PositionCoord)) : 0.0;
		now.Gust = IonStormClass::Render_Wind_Storm();
		entry.Flight->Tick(gear, now, unit.ID);
		Set_Lean(*entry.Flight, now, state);
	}


	// One tick of a jump jet soldier in the air: his lean.
	void Fly(InterpEntry & entry, InfantryClass const & soldier, bool snap, InterpState & state)
	{
		if (soldier.HeightAGL <= 0 || soldier.Strength <= 0 || Spawner_Frame_Checksum() || !soldier.Is_JumpJet()) {
			entry.Flight.reset();
			return;
		}
		if (!entry.Flight) {
			entry.Flight = std::make_unique<AirMotion::Flight>();
		} else if (snap) {
			entry.Flight->Reset();
		}
		AirMotion::Gear gear;
		gear.Kind = AirMotion::Craft::Trooper;
		gear.Speed = std::max(1.0, static_cast<double>(JumpjetConfig::Effective_Speed(soldier.TClass->JumpjetSpeed, Rule->JumpjetSpeed)));
		gear.Pitch = TROOPER_LEANS;
		AirMotion::Moment now;
		double const tick_ms = RenderInterp::Tick_Ms();
		if (tick_ms > 0.0) {
			now.Seconds = tick_ms / 1000.0;
		}
		now.X = state.At.X;
		now.Y = state.At.Y;
		now.Z = state.At.Z;
		// He hovers with his front to his target (Infantry3D::Draw).
		DirType const nose = InfantryAnim::Jumpjet_Faces_Target(soldier.TarCom != NULL, soldier.Locomotion->Is_Really_Moving_Now(), soldier.IsFiring)
			? soldier.Direction(soldier.TarCom) : soldier.PrimaryFacing.Current();
		now.Nose = double(nose.As_Int() & 0xFFFF) * RADIANS_16;
		now.Height = double(soldier.HeightAGL);
		now.Gust = IonStormClass::Render_Wind_Storm();
		entry.Flight->Tick(gear, now, soldier.ID);
		Set_Lean(*entry.Flight, now, state);
	}


	// From one tick to the next through both, at the rates it has there.
	float Glide(float from, float from_rate, float to, float to_rate, float alpha)
	{
		float const left = 1.0f - alpha;
		return((1.0f + 2.0f * alpha) * left * left * from + alpha * left * left * from_rate
			+ alpha * alpha * (3.0f - 2.0f * alpha) * to - alpha * alpha * left * to_rate);
	}


	// The two ticks captured the picture lies between, and how far on from the first.
	struct Between
	{
		InterpState const * From = nullptr;
		InterpState const * To = nullptr;
		float Alpha = 1.0f;
	};

	Between Shown_Between(InterpEntry const & entry)
	{
		double const behind = RenderInterp::Behind();
		double const back = std::floor(behind);
		long long const hi = static_cast<long long>(_CaptureCount) - static_cast<long long>(back);
		Between shown;
		shown.From = &entry.At(std::max(hi - 1, static_cast<long long>(entry.SnapCapture)));
		shown.To = &entry.At(hi);
		shown.Alpha = static_cast<float>(1.0 - (behind - back));
		return(shown);
	}
}


void RenderInterp::Mark_Tick_Start(void)
{
	_TickStart = Now();
}


void RenderInterp::Capture(int frame, double tick_ms)
{
	_TickMs = tick_ms;

	/*
	 * Frames are measured from the start of the tick, so the first frame drawn after it shows
	 * the fraction the tick's own logic already used up and motion carries on without a jump.
	 */
	LONGLONG now = Now();
	_LastCaptureAt = now;
	_CaptureTime = (_TickStart != 0 && _TickStart <= now) ? _TickStart : now;
	_TickStart = 0;

	// A frame that did not follow on from the last capture (a load, a restart) snaps everything.
	bool snap_all = !_HasCapture || frame != _LastFrame + 1;
	_LastFrame = frame;
	_CaptureCount++;
	FrameSmooth::Present_Capture(_Clock, static_cast<long long>(_CaptureCount), static_cast<double>(_CaptureTime) / Counts_Per_Ms(), tick_ms, snap_all);
	_TickLength.Tick(Spawner_Render_Clock_Ms(), snap_all);
	Note_Fliers();
	Agree_On_Rounds(snap_all);

	for (int layer = LAYER_FIRST; layer < LAYER_COUNT; layer++) {
		for (int i = 0; i < DisplayClass::Layer[layer].Count(); i++) {
			ObjectClass const * object = DisplayClass::Layer[layer][i];
			if (object == nullptr || object->ID <= 0 || !Is_Interpolated(*object)) {
				continue;
			}

			Coord coord = object->Center_Coord();
			unsigned short body = 0;
			unsigned short turret = 0;
			unsigned short pitch = 0;
			if (object->Is_Techno()) {
				TechnoClass const * techno = static_cast<TechnoClass const *>(object);
				body = static_cast<unsigned short>(techno->PrimaryFacing.Current().As_Int());
				turret = static_cast<unsigned short>(techno->SecondaryFacing.Current().As_Int());
				pitch = static_cast<unsigned short>(techno->BarrelPitch.Current().As_Int());
			}

			auto found = _Entries.find(object->ID);
			bool fresh = (found == _Entries.end());
			InterpEntry & entry = fresh ? _Entries[object->ID] : found->second;

			bool snap = snap_all || fresh || entry.Object != object || entry.SeenCapture != _CaptureCount - 1;
			if (!snap) {
				Coord const & last = entry.At(_CaptureCount - 1).At;
				snap = std::abs(coord.X - last.X) > CELL_LEPTON_W
					|| std::abs(coord.Y - last.Y) > CELL_LEPTON_H
					|| std::abs(coord.Z - last.Z) > CELL_LEPTON_W;
			}

			if (Walks_On_Legs(*object)) {
				body = Walker_Heading(entry.Heading, *static_cast<UnitClass const *>(object), snap);
			}

			InterpState state;
			state.At = coord;
			state.Body = body;
			state.Turret = turret;
			state.Pitch = pitch;
			if (object->RTTI == RTTI_INFANTRY) {
				state.Soldier = Soldier_Moment(*static_cast<InfantryClass const *>(object));
				if (!snap) {
					state.Soldier.Turn = InfantryFrames::Turn_Step(entry.At(_CaptureCount - 1).Soldier, state.Soldier.Doing, state.Soldier.Slot);
				}
				Walk_On(entry, *static_cast<InfantryClass const *>(object), snap, state);
				Fly(entry, *static_cast<InfantryClass const *>(object), snap, state);
			}
			if (object->RTTI == RTTI_AIRCRAFT) {
				Fly(entry, *static_cast<AircraftClass const *>(object), snap, state);
				if (UnitClass const * const load = static_cast<AircraftClass const *>(object)->Toted_Vehicle()) {
					_Hung[load->ID] = HungEntry{ load, static_cast<unsigned short>(load->PrimaryFacing.Current().As_Int()), _CaptureCount };
				}
			} else if (object->RTTI == RTTI_UNIT) {
				int const rate = static_cast<UnitClass const *>(object)->Class->ROT * 256;
				if (snap) {
					auto const hung = snap_all ? _Hung.end() : _Hung.find(object->ID);
					if (hung != _Hung.end() && hung->second.Object == object && _CaptureCount - hung->second.Capture <= SetDownTurn::FRESH_TICKS) {
						state.Swing = SetDownTurn::Start(hung->second.Heading, body, rate);
						state.TurretSwing = state.Swing;
					}
				} else if (InterpState const & last = entry.At(_CaptureCount - 1); last.Swing != 0 || last.TurretSwing != 0) {
					bool const moved = coord.X + entry.EvenX != last.At.X || coord.Y + entry.EvenY != last.At.Y;		// Those two are still the last tick's.
					state.Swing = SetDownTurn::Step(last.Swing, rate, moved);
					state.TurretSwing = SetDownTurn::Turret_Step(last.TurretSwing, rate, moved, TurnSmooth::Angle_Delta(state.Body, state.Turret));
				}
			}
			if (object->RTTI == RTTI_UNIT) {
				UnitClass const & unit = *static_cast<UnitClass const *>(object);
				Go_Evenly(entry, unit, snap, state);
				Roll_Round(entry, unit, snap, state);
				Fly(entry, unit, snap, state);
				if (unit.Class->IsTurretEquipped && Walks_On_Legs(unit)) {
					state.TurretVeer = Walker_Turret(entry.Heading, unit, snap ? 0.0f : entry.At(static_cast<long long>(_CaptureCount) - 1).TurretVeer);
				}
				state.Dig = Dig_Tick(unit, snap ? DigPose::Tick() : entry.At(static_cast<long long>(_CaptureCount) - 1).Dig);
			}
			entry.Object = object;
			if (snap) {
				for (InterpState & slot : entry.Ring) {
					slot = state;
				}
				entry.SnapCapture = _CaptureCount;
			} else {
				entry.At(_CaptureCount) = state;
			}
			entry.SeenCapture = _CaptureCount;
		}
	}

	for (auto it = _Entries.begin(); it != _Entries.end(); ) {
		if (it->second.SeenCapture != _CaptureCount) {
			it = _Entries.erase(it);
		} else {
			++it;
		}
	}
	for (auto it = _Hung.begin(); it != _Hung.end(); ) {
		it = (_CaptureCount - it->second.Capture > SetDownTurn::FRESH_TICKS) ? _Hung.erase(it) : std::next(it);
	}

	VfxDemo::Capture_Gas();
	VfxDemo::Prepare_Chem_Frame();
	_HasCapture = true;
}


void RenderInterp::Pause(void)
{
	if (_PauseDepth++ == 0) {
		_Paused = true;
		_PauseAt = Now();
	}
}


// A single-step view needs the just-completed simulation tick, even on a slow speed.
void RenderInterp::Pause_At_Tick(void)
{
	Pause();
	_Behind = 0.0;
	_Clock.Pos = double(_Clock.Latest);
	GameClock::Advance(_GameTicks, _Clock.Valid, _Clock.Pos, static_cast<long long>(_CaptureCount));
}


void RenderInterp::Resume(void)
{
	if (_PauseDepth <= 0) {
		_Paused = false;
		_PauseAt = 0;
		return;
	}
	if (--_PauseDepth == 0 && _Paused) {
		LONGLONG const now = Now();
		LONGLONG const delta_qpc = (now > _PauseAt) ? (now - _PauseAt) : 0;
		double const now_ms = static_cast<double>(now) / Counts_Per_Ms();
		double const delta_ms = static_cast<double>(delta_qpc) / Counts_Per_Ms();
		if (_Clock.Valid) {
			_Clock.LatestStart = std::min(_Clock.LatestStart + delta_ms, now_ms);
			if (_Clock.Framed) {
				_Clock.LastFrame = std::min(_Clock.LastFrame + delta_ms, now_ms);
			}
		}
		if (_TickStart != 0) _TickStart = std::min(_TickStart + delta_qpc, now);
		if (_CaptureTime != 0) _CaptureTime = std::min(_CaptureTime + delta_qpc, now);
		if (_LastCaptureAt != 0) _LastCaptureAt = std::min(_LastCaptureAt + delta_qpc, now);
		if (_WallLast != 0) _WallLast = std::min(_WallLast + delta_qpc, now);
		_Paused = false;
		_PauseAt = 0;
	}
}


void RenderInterp::Begin_Frame(void)
{
	if (_Paused) {
		return;
	}
	if (PreviewFilm::Running && _Clock.Valid) {
		// The hand-stepped clock never drifts, so the picture lies exactly where the clock is inside the tick.
		double const since = static_cast<double>(Now()) / Counts_Per_Ms() - _Clock.LatestStart;
		_Behind = 1.0 - std::clamp(since / std::max(_TickMs, 0.1), 0.0, 1.0);
		_Clock.Pos = static_cast<double>(_Clock.Latest) - _Behind;
	} else {
		_Behind = FrameSmooth::Present_Frame(_Clock, static_cast<double>(Now()) / Counts_Per_Ms());
	}
	GameClock::Advance(_GameTicks, _Clock.Valid, _Clock.Pos, static_cast<long long>(_CaptureCount));

	double const game = Game_Seconds();
	double const wall = Wall_Seconds();
	_SeenSeconds += GameClock::Seen_Step(_SeenSpare, game - _SeenGame, wall - _SeenWall);
	_SeenGame = game;
	_SeenWall = wall;
}


double RenderInterp::Behind(void)
{
	if (VfxDemo::FilmSamples > 1) return VfxDemo::FilmBehind;
	if (!_HasCapture || _TickMs <= 0.0) {
		return(0.0);
	}
	if (Spawner_Frame_Checksum()) {
		return(0.0);
	}
	return(std::clamp(_Behind, 0.0, FrameSmooth::PRESENT_MAX_BEHIND));
}


float RenderInterp::Alpha(void)
{
	return(static_cast<float>(std::clamp(1.0 - Behind(), 0.0, 1.0)));
}


double RenderInterp::Wall_Seconds(void)
{
	// Checksum runs draw the GPU world on game time, so a repeated match gives the same frame images.
	if (Spawner_Frame_Checksum()) {
		return(static_cast<double>(Spawner_Render_Clock_Ms()) * 0.001);
	}
	if (_Paused) {
		return(_WallSeconds);
	}
	LONGLONG now = Now();
	if (_WallLast != 0 && now > _WallLast) {
		double dt = static_cast<double>(now - _WallLast) / (Counts_Per_Ms() * 1000.0);
		// No tick captured for half a second means the game is paused or held by a dialog.
		bool running = !_HasCapture || static_cast<double>(now - _LastCaptureAt) / (Counts_Per_Ms() * 1000.0) < 0.5;
		if (running) {
			_WallSeconds += std::min(dt, 0.25);
		}
	}
	_WallLast = now;
	return(_WallSeconds);
}


double RenderInterp::Game_Seconds(void)
{
	if (VfxDemo::FilmSamples > 1) return (double(Frame) - VfxDemo::FilmBehind) * (1000 / TICKS_PER_SECOND) * 0.001;
	if (Spawner_Frame_Checksum()) {
		return(static_cast<double>(Spawner_Render_Clock_Ms()) * 0.001);
	}
	return(GameClock::Seconds(_GameTicks));
}


double RenderInterp::Seen_Seconds(void)
{
	return(_SeenSeconds);
}


bool RenderInterp::Lerp(ObjectClass const * object, Coord & coord, unsigned short * body, unsigned short * turret)
{
	InterpEntry const * const found = Find_Entry(object);
	if (found == nullptr) {
		return(false);
	}

	/*
	 * The picture lies Behind() ticks before the latest capture: between capture hi - 1 and hi, alpha of the
	 * way. While frames come faster than ticks this is the last two captures, as it always was.
	 */
	InterpEntry const & entry = *found;
	double const behind = Behind();
	long long const back = static_cast<long long>(std::floor(behind));
	long long const hi = static_cast<long long>(_CaptureCount) - back;
	long long const lo = hi - 1;
	float const alpha = static_cast<float>(1.0 - (behind - static_cast<double>(back)));
	bool const has_lo = lo >= static_cast<long long>(entry.SnapCapture);
	InterpState const & curr_state = entry.At(hi);
	InterpState const & prev_state = has_lo ? entry.At(lo) : curr_state;
	bool const has_older = lo - 1 >= static_cast<long long>(entry.SnapCapture);
	InterpState const & older_state = has_older ? entry.At(lo - 1) : prev_state;
	Coord const & prev = prev_state.At;
	Coord const & curr = curr_state.At;

	coord = Coord(
		Lerp_Int(prev.X, curr.X, alpha),
		Lerp_Int(prev.Y, curr.Y, alpha),
		Lerp_Int(prev.Z, curr.Z, alpha));

	bool is_wheeled_car = false;
	if (object->RTTI == RTTI_UNIT) {
		UnitClass const * unit = static_cast<UnitClass const *>(object);
		is_wheeled_car = unit->Class != nullptr
			&& Is_Wheeled_Locomotion(unit->Class->Locomotor)
			&& !unit->Class->IsTrain
			&& unit->CurrentTube < 0
			&& unit->HeightAGL == 0
			&& !unit->IsFalling
			&& !unit->IsTethered
			&& WheeledLocomotionClass::Car_Mode_Allowed();
	}

	unsigned short body_angle = Lerp_Angle(prev_state.Body, curr_state.Body, alpha);

	/*
	 * Smooth turning: a moving vehicle follows a spline through its tick positions and heads along its
	 * tangent. The drawn point stays continuously clamped inside a cell the vehicle occupies. A car-mode
	 * wheeled vehicle already moves along a smooth curve in the simulation, so it is only interpolated.
	 */
	if (!is_wheeled_car && Options.SmoothTurning && object->RTTI == RTTI_UNIT
		&& !Spawner_Frame_Checksum() && (prev.X != curr.X || prev.Y != curr.Y)) {
		Coord const & older = older_state.At;
		TurnSmooth::Vec const linear{double(coord.X), double(coord.Y)};
		TurnSmooth::PathSample const sample = TurnSmooth::Sample_Path(
			TurnSmooth::Vec{double(older.X), double(older.Y)}, has_older,
			TurnSmooth::Vec{double(prev.X), double(prev.Y)}, TurnSmooth::Vec{double(curr.X), double(curr.Y)}, alpha);
		Cell const prev_cell = prev.As_Cell();
		Cell const curr_cell = curr.As_Cell();
		Cell const older_cell = older.As_Cell();
		TurnSmooth::Vec const clamped = TurnSmooth::Smooth_Cell_Clamp(
			linear, sample.Point,
			prev_cell.X, prev_cell.Y, curr_cell.X, curr_cell.Y,
			has_older, older_cell.X, older_cell.Y);
		coord.X = static_cast<int>(std::lround(clamped.X));
		coord.Y = static_cast<int>(std::lround(clamped.Y));
	}

	// One that rolls round instead of turning on the spot, on the ground as it is there, or one that flies its own way in a dogfight.
	bool const aside = prev_state.AsideX != 0.0f || prev_state.AsideY != 0.0f || curr_state.AsideX != 0.0f || curr_state.AsideY != 0.0f;
	if (aside && object->RTTI == RTTI_AIRCRAFT) {
		coord.X += static_cast<int>(std::lround(prev_state.AsideX + (curr_state.AsideX - prev_state.AsideX) * alpha));
		coord.Y += static_cast<int>(std::lround(prev_state.AsideY + (curr_state.AsideY - prev_state.AsideY) * alpha));
		coord.Z += static_cast<int>(std::lround(prev_state.AsideZ + (curr_state.AsideZ - prev_state.AsideZ) * alpha));
	} else if (aside) {
		Move_Aside(coord, prev_state.AsideX + (curr_state.AsideX - prev_state.AsideX) * alpha, prev_state.AsideY + (curr_state.AsideY - prev_state.AsideY) * alpha,
			object->IsOnBridge);
	}
	body_angle = static_cast<unsigned short>(body_angle + static_cast<int>(std::lround(DriveTurn::Rolling::Between(prev_state.Veer, curr_state.Veer, alpha) / RADIANS_16)));
	int const turret_veer = static_cast<int>(std::lround(DriveTurn::Rolling::Between(prev_state.TurretVeer, curr_state.TurretVeer, alpha) / RADIANS_16));

	int const swing = Spawner_Frame_Checksum() ? 0 : Lerp_Int(prev_state.Swing, curr_state.Swing, alpha);
	int const turret_swing = Spawner_Frame_Checksum() ? 0 : Lerp_Int(prev_state.TurretSwing, curr_state.TurretSwing, alpha);
	if (body != nullptr) {
		*body = static_cast<unsigned short>(body_angle + swing);
	}
	if (turret != nullptr) {
		*turret = static_cast<unsigned short>(Lerp_Angle(prev_state.Turret, curr_state.Turret, alpha) + turret_swing + turret_veer);
	}
	return(true);
}


bool RenderInterp::Barrel_Pitch(ObjectClass const * object, unsigned short & pitch)
{
	InterpEntry const * const entry = Find_Entry(object);
	if (entry == nullptr) {
		return(false);
	}
	Between const shown = Shown_Between(*entry);
	pitch = Lerp_Angle(shown.From->Pitch, shown.To->Pitch, shown.Alpha);
	return(true);
}


bool RenderInterp::Shows_Rest(void)
{
	return(TacticalMap != nullptr && Camera_Buffer_Zoom() > 1.001f && !Spawner_Frame_Checksum());
}


bool RenderInterp::Flight_Pose(ObjectClass const * object, float & pitch, float & roll, float & bob)
{
	InterpEntry const * const entry = Find_Entry(object);
	if (entry == nullptr) {
		return(false);
	}
	Between const shown = Shown_Between(*entry);
	InterpState const & from = *shown.From;
	InterpState const & to = *shown.To;
	if (!from.Flies && !to.Flies) {
		return(false);
	}
	pitch = Glide(from.LeanPitch, from.LeanPitchRate, to.LeanPitch, to.LeanPitchRate, shown.Alpha);
	roll = Glide(from.LeanRoll, from.LeanRollRate, to.LeanRoll, to.LeanRollRate, shown.Alpha);
	bob = from.Bob + (to.Bob - from.Bob) * shown.Alpha;
	return(true);
}


DigPose::Pose RenderInterp::Dig_Pose(UnitClass const & unit)
{
	InterpEntry const * const entry = Find_Entry(&unit);
	if (entry == nullptr) {
		DigPose::Tick const now = Dig_Tick(unit, DigPose::Tick());
		return(DigPose::Between(now, now, 1.0f));
	}
	Between const shown = Shown_Between(*entry);
	return(DigPose::Between(shown.From->Dig, shown.To->Dig, shown.Alpha));
}


void RenderInterp::Draw_Rest(Coord const & drawn, float lift, float & rest_x, float & rest_y)
{
	rest_x = 0.0f;
	rest_y = 0.0f;
	if (!Shows_Rest()) {
		return;
	}
	// A level is exactly its pixel height here: Z_Lepton_To_Pixel rounds a slightly smaller step up to it.
	Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(drawn);
	double const x = double(drawn.X - drawn.Y) * ISO_TILE_PIXEL_W / (2.0 * CELL_LEPTON);
	double const y = double(drawn.X + drawn.Y) * ISO_TILE_PIXEL_H / (2.0 * CELL_LEPTON)
		- double(drawn.Z) * LEVEL_PIXEL_H_1 / LEVEL_LEPTON_H;
	rest_x = static_cast<float>(std::clamp(x - double(pixel.X), -1.0, 1.0));
	rest_y = static_cast<float>(std::clamp(y - double(pixel.Y) - double(lift), -2.5, 2.5));
}


void RenderInterp::Set_Draw_Rest(Coord const * drawn, float lift)
{
	DrawRestX = 0.0f;
	DrawRestY = 0.0f;
	if (drawn != nullptr) {
		Draw_Rest(*drawn, lift, DrawRestX, DrawRestY);
	}
}


void RenderInterp::Sink_Draw_Rest(float pixels)
{
	if (Shows_Rest()) {
		DrawRestY += pixels;
	}
}


Coord RenderInterp::Drawn_Place(ObjectClass const & object)
{
	Coord place = object.PositionCoord;
	Coord shown;
	if (Lerp(&object, shown)) {
		Coord const now = object.Center_Coord();
		place.X += shown.X - now.X;
		place.Y += shown.Y - now.Y;
		place.Z += shown.Z - now.Z;
	}
	return(place);
}


Point2D RenderInterp::Pixel_Under(ObjectClass const & object, Coord const & ground, float & rest_x, float & rest_y)
{
	Coord shown;
	Point2D const offset = DrawOffset;
	if (Lerp(&object, shown)) {
		// What is left of it moves the whole object somewhere else, as a move preview's ghost.
		DrawOffset -= TacticalMap->Coord_To_Pixel_Absolute(shown) - TacticalMap->Coord_To_Pixel_Absolute(object.Center_Coord());
	}
	Point2D pixel;
	TacticalMap->Coord_To_Pixel(ground, pixel);
	DrawOffset = offset;
	Draw_Rest(ground, 0.0f, rest_x, rest_y);
	return(pixel);
}


bool RenderInterp::Soldier_Pose(InfantryClass const & soldier, InfantryFrames::Moment & moment, float & share)
{
	InterpEntry const * const entry = Find_Entry(&soldier);
	if (entry == nullptr) {
		return(false);
	}

	// The tick at or before the one shown: the same moment Lerp places the body at, and never a stage it has not reached.
	double const behind = Behind();
	long long const back = static_cast<long long>(std::ceil(behind));
	long long const lo = static_cast<long long>(_CaptureCount) - back;
	long long const first = static_cast<long long>(entry->SnapCapture);
	share = (lo >= first) ? static_cast<float>(static_cast<double>(back) - behind) : 0.0f;
	moment = entry->At(std::max(lo, first)).Soldier;
	if (share > 0.0f) {
		InfantryFrames::Moment const & next = entry->At(lo + 1).Soldier;
		if (next.Doing == moment.Doing) {
			moment.Turn = InfantryFrames::Wrap_Turn(moment.Turn + InfantryFrames::Turn_Difference(moment.Turn, next.Turn) * share);
		}
	}
	return(true);
}


bool RenderInterp::Soldier_Stride(InfantryClass const & soldier, SoldierStride & stride)
{
	stride = SoldierStride();
	InterpEntry const * const entry = Find_Entry(&soldier);
	if (entry == nullptr) {
		return(false);
	}

	// The ticks Soldier_Pose takes.
	double const behind = Behind();
	long long const back = static_cast<long long>(std::ceil(behind));
	long long const lo = static_cast<long long>(_CaptureCount) - back;
	long long const first = static_cast<long long>(entry->SnapCapture);
	float const share = (lo >= first) ? static_cast<float>(static_cast<double>(back) - behind) : 0.0f;
	InterpState const & now = entry->At(std::max(lo, first));
	InterpState const & next = (share > 0.0f) ? entry->At(lo + 1) : now;
	stride.Next = next.Soldier.Doing;
	stride.Walked = InfantryFrames::Cycles_At(now.Soldier.Walked, next.Soldier.Walked, now.Soldier.WalkPace, share);
	stride.Crawled = InfantryFrames::Cycles_At(now.Soldier.Crawled, next.Soldier.Crawled, now.Soldier.CrawlPace, share);
	stride.Moves = now.At.X != next.At.X || now.At.Y != next.At.Y;
	return(true);
}


double RenderInterp::Tick_Ms(void)
{
	if (_TickMs > 0.0 && _Clock.Period > 0.0 && !Spawner_Frame_Checksum()) {
		return(_Clock.Period);
	}
	return((_TickLength.Ms > 0.0) ? _TickLength.Ms : 1000.0 / 15.0);
}


bool RenderInterp::Turn_Motion(ObjectClass const * object, double & speed, double & yaw16)
{
	speed = 0.0;
	yaw16 = 0.0;
	if (object == nullptr) {
		return(false);
	}
	auto found = _Entries.find(object->ID);
	if (found == _Entries.end() || found->second.Object != object) {
		return(false);
	}

	// The same tick the frame shows (as Lerp), and up to three ticks before it.
	InterpEntry const & entry = found->second;
	long long const hi = static_cast<long long>(_CaptureCount) - static_cast<long long>(std::floor(Behind()));
	long long const lo = std::max({hi - 3, static_cast<long long>(entry.SnapCapture), static_cast<long long>(_CaptureCount) - (HISTORY - 1)});
	if (lo >= hi) {
		return(false);
	}
	double distance = 0.0;
	double veer = 0.0;
	int turn = 0;
	for (long long c = lo; c < hi; c++) {
		InterpState const & a = entry.At(c);
		InterpState const & b = entry.At(c + 1);
		distance += std::hypot(double(b.At.X - a.At.X) + double(b.AsideX - a.AsideX), double(b.At.Y - a.At.Y) + double(b.AsideY - a.AsideY));
		turn += static_cast<short>(static_cast<unsigned short>(b.Body - a.Body));
		veer += double(b.Veer - a.Veer);
	}
	double const ticks = static_cast<double>(hi - lo);
	speed = distance / ticks;
	yaw16 = (static_cast<double>(turn) + veer / RADIANS_16) / ticks;
	return(true);
}


bool RenderInterp::Stride_Motion(ObjectClass const * object, GpuMeshPose::WalkMotion & motion)
{
	motion = GpuMeshPose::WalkMotion();
	if (object == nullptr || object->RTTI != RTTI_UNIT) {
		return(false);
	}
	UnitClass const & unit = *static_cast<UnitClass const *>(object);
	motion.Under = unit.PrimaryFacing.Is_Rotating() || (unit.Locomotion != nullptr && unit.Locomotion->Is_Moving());
	if (double const tick_ms = RenderInterp::Tick_Ms(); tick_ms > 0.0) {
		motion.TickMs = tick_ms;
	}
	auto found = _Entries.find(object->ID);
	if (found == _Entries.end() || found->second.Object != object) {
		return(false);
	}

	// From three ticks before the one the frame shows, as Turn_Motion, to the latest: a foot leaves the ground with the first picture that moves.
	InterpEntry const & entry = found->second;
	long long const latest = static_cast<long long>(_CaptureCount);
	long long const hi = latest - static_cast<long long>(std::floor(Behind()));
	long long const lo = std::max({hi - 3, static_cast<long long>(entry.SnapCapture), latest - (HISTORY - 1)});
	if (lo >= latest) {
		return(false);
	}
	double const tick_ms = motion.TickMs;
	bool const under = motion.Under || entry.At(latest).Swing != 0;		// Set down by a Carryall it turns, and its feet step round with it.
	motion = GpuMeshPose::Walk_Motion([&entry](long long c, double & x, double & y, double & yaw) {
		InterpState const & state = entry.At(c);
		x = double(state.At.X);
		y = double(state.At.Y);
		yaw = double(GpuMeshPose::PI_F) * (0.5 - double(int(state.Body) + state.Swing) / 32768.0);
	}, lo, latest, 33.9411255 / 256.0);		// A cell side is 48 / sqrt(2) mesh units.
	motion.TickMs = tick_ms;
	motion.Under = under;
	return(true);
}


bool RenderInterp::Rolled_Aside(ObjectClass const * object, Coord & place, unsigned short & heading, unsigned short * turret)
{
	InterpEntry const * const entry = Find_Entry(object);
	if (entry != nullptr && object->RTTI == RTTI_AIRCRAFT) {
		InterpState const & state = entry->At(static_cast<long long>(_CaptureCount));
		if (state.AsideX == 0.0f && state.AsideY == 0.0f && state.Veer == 0.0f) {
			return(false);
		}
		place = Coord(place.X + static_cast<int>(std::lround(state.AsideX)), place.Y + static_cast<int>(std::lround(state.AsideY)),
			place.Z + static_cast<int>(std::lround(state.AsideZ)));
		int const veer = static_cast<int>(std::lround(state.Veer / RADIANS_16));
		heading = static_cast<unsigned short>(heading + veer);
		if (turret != nullptr) {
			*turret = static_cast<unsigned short>(*turret + veer);
		}
		return(true);
	}
	if (entry == nullptr) {
		return(false);
	}
	if (entry->EvenX != 0 || entry->EvenY != 0) {
		Move_Along(place, entry->EvenX, entry->EvenY, object->IsOnBridge);
	}
	if (!entry->Rolls.On) {
		return(false);
	}
	Move_Aside(place, entry->Rolls.X, entry->Rolls.Y, object->IsOnBridge);
	heading = static_cast<unsigned short>(heading + static_cast<int>(std::lround(entry->Rolls.Veer / RADIANS_16)));
	if (turret != nullptr) {
		*turret = static_cast<unsigned short>(*turret + static_cast<int>(std::lround(entry->At(static_cast<long long>(_CaptureCount)).TurretVeer / RADIANS_16)));
	}
	return(true);
}


Coord RenderInterp::Aside_Of(ObjectClass const * object)
{
	Coord const at = (object != nullptr) ? object->Center_Coord() : Coord(0, 0, 0);
	Coord place = at;
	unsigned short heading = 0;
	return(Rolled_Aside(object, place, heading) ? place - at : Coord(0, 0, 0));
}


bool RenderInterp::Host_Shift(ObjectClass const * host, int & dx, int & dy, int & dz)
{
	dx = dy = dz = 0;
	Coord smoothed;
	if (host == nullptr || !Options.SmoothStructureAnims || !Lerp(host, smoothed)) {
		return(false);
	}
	Coord const sim = host->Center_Coord();
	dx = smoothed.X - sim.X;
	dy = smoothed.Y - sim.Y;
	dz = smoothed.Z - sim.Z;
	return(true);
}


void RenderInterp::Clear(void)
{
	_Entries.clear();
	_Hung.clear();
	_Fliers.clear();
	_HasCapture = false;
	_LastFrame = -1;
	_TickStart = 0;
	_Clock = FrameSmooth::PresentClock();
	_TickLength = FrameSmooth::TickLength();
	_Behind = 0.0;
	_Paused = false;
	_PauseDepth = 0;
	_PauseAt = 0;
	DrawOffset = Point2D(0, 0);
	Set_Draw_Rest(nullptr);
	DrawZAdjust = 0;
	IdleAnim::Clear();	// Vehicle idle state is the same kind of per-object presentation memory.
	TurretSink::Clear();
	InfantryPhysicsFX::Clear();
	HdPictures::Clear();
	FlightAttitude::Clear();
	VehicleAttitude::Clear();
	Vehicle3D::Clear();
	Building3D::Clear();
	Infantry3D::Clear();
	HandStairs::Clear();
	BarracksDoor::Clear();
	Creature3D::Clear();
	Sign3D::Clear();
	Action_Spot_Clear();
	VfxDemo::Clear_Gas();
	UnitClass::Clear_Draw_State();
}


void RenderInterp::Forget(ObjectClass const * object)
{
	if (object == nullptr) {
		return;
	}
	int const id = object->ID;
	_Entries.erase(id);
	_Hung.erase(id);
	_RounderOf.erase(id);
	VehicleAttitude::Forget(id);
	Vehicle3D::Forget(id);
	Infantry3D::Forget(id);
	UnitClass::Forget_Draw_State(id);
}
