/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

/*
 * Sinking laser turrets (turretsink.h): the part that needs no engine types, so it can be tested alone.
 * Presentation only. A sink amount runs from 0 (raised, as the game draws it) to 1 (lowered into its
 * plate). With the voxel turret (Pose_For) the first part of the way retracts it into the pylon and the
 * rest plays the pylon's build-up frames backward, down to the open pit. With the pictures of the lift
 * (Lift_Pose, Gun_Frame), which come with the HD artwork, the gun turns to where it folds and rides down
 * with the pylon, the door shuts over it, and its beam comes out of it (Gun_Lens, Beam_Parts). Times are
 * game seconds.
 */
namespace TurretSinkLogic
{
	enum Want : int
	{
		WANT_HOLD,		// Stay where it is (switched off, stunned, being sold).
		WANT_UP,		// An enemy is near, it is damaged, or it has not been idle long enough.
		WANT_UP_FAST,	// It has a target: it may fire while still rising.
		WANT_DOWN		// Idle for the hold time.
	};

	struct Pace
	{
		float Sink;		// Fully raised to fully lowered.
		float Rise;		// Fully lowered to fully raised.
	};
	constexpr Pace VOXEL_PACE = { 2.4f, 1.4f };
	constexpr Pace LIFT_PACE = { 3.0f, 1.75f };	// It has the door to shut as well.
	constexpr float FAST_RISE_SECONDS = 0.4f;	// Fully lowered to fully raised with a target.
	constexpr float IDLE_SECONDS = 6.0f;		// No enemy near and no target for this long before it sinks.
	constexpr double KEEP_SECONDS = 5.0;		// Out of view, where it stood is remembered this long (see Is_Forgotten).
	constexpr float TURRET_SHARE = 0.35f;		// Share of the way spent retracting the voxel turret.

	// How one type's art moves (see Profile_NALASR).
	struct Profile
	{
		int UpFrame;		// Build-up frame identical to the raised body.
		int OpenFrame;		// Build-up frame with the pylon fully down and the door still open.
		int DownFrame;		// Build-up frame with the door shut.
		int TurretPixels;	// How far the voxel turret retracts, in screen pixels at zoom 1.
		int PlatePixels;	// Height of what stays visible when lowered.
		int PylonPixels;	// Height the pylon loses between UpFrame and OpenFrame.
		char const * RiseName;	// Stands in for "MK" at the end of the build-up's name: the body on the lift, one frame a step.
		char const * GunName;	// The gun's own pictures, the same for every theater.
	};

	/*
	 * Nod Laser Turret: NALASRMK.SHP frames 11-20 raise the pylon out of the plate 2 px a frame, frame 20 is
	 * NALASR.SHP frame 0 pixel for pixel, frame 10 is the open, empty pit and frames 9-0 close its door.
	 */
	constexpr Profile Profile_NALASR(void)
	{
		return Profile{ 20, 10, 0, 12, 6, 20, "UP", "LASERGUN" };
	}

	/*
	 * The pictures of the lift. Its place is a step: 0 to 20 opens the door, 11 to 40 raises pylon and folded gun
	 * a pixel a step, 40 to 54 levels the gun and runs its barrel out. The rise set (Profile::RiseName) has the body for
	 * steps 0 to 40, step 2k being build-up frame k and step 40 the raised body. The gun set has the ready gun for every
	 * pitch and heading and after those the gun at every step, turned to the heading it folds at.
	 */
	constexpr int STEP_PLATE = 11;			// Up to here only the plate stands.
	constexpr int STEP_DARK = 34;			// Up to here the lamps are out.
	constexpr int STEP_BODY = 40;			// From here on the body is the raised one.
	constexpr int STEP_READY = 54;
	constexpr int RISE_FRAMES = 2 * (STEP_BODY + 1);	// With their shadows.
	constexpr int GUN_FACINGS = 64;			// Headings of the ready gun: 0 cell east, counter-clockwise.
	constexpr int GUN_STOW = 48;			// The heading it folds at (screen lower left).
	constexpr int GUN_PITCH_MIN = -3;		// Pitches of the ready gun, in 32nds of a turn, up positive.
	constexpr int GUN_PITCH_MAX = 2;
	constexpr int GUN_FOLD = (GUN_PITCH_MAX - GUN_PITCH_MIN + 1) * GUN_FACINGS;	// The frame of step 0.
	constexpr int GUN_FRAMES = 2 * (GUN_FOLD + STEP_READY + 1);					// With their (empty) shadows.
	constexpr int GUN_WIDTH = 64;
	constexpr int GUN_HEIGHT = 96;
	constexpr float AIM_SHARE = 0.20f;		// Share of the way, at its start, spent turning the gun to GUN_STOW.

	/*
	 * The gun's model, in pixels at zoom 1. Barrel and focusing ring share one line, and the beam leaves along it: it starts
	 * at the lens in the end of the barrel and passes through the ring in front. A place on the line is its distance from the
	 * trunnion the gun nods on. Barrel and ring are drawn in while the gun is folded.
	 */
	constexpr float GUN_TRUNNION = 20.06f;		// The trunnion above the middle of the picture.
	constexpr float GUN_LINE = 3.85f;			// The line above the trunnion.
	constexpr float GUN_LENS = 14.0f;
	constexpr float GUN_LENS_IN = 8.8f;
	constexpr float GUN_RING = 22.3f;
	constexpr float GUN_MUZZLE_EDGE = 1.95f;	// Radius of the muzzle round the lens.
	constexpr float GUN_RING_HOLE = 1.7f;		// Radius of the ring's hole,
	constexpr float GUN_RING_EDGE = 3.05f;		// of the ring itself,
	constexpr float GUN_RING_HALF = 1.0f;		// and half its thickness.
	constexpr float GUN_FOLD_PITCH = 80.0f;		// Degrees up while folded.
	constexpr float GUN_LINE_LEPTONS = 204.0f;	// The height of the level gun's line over the ground it is drawn at.
	constexpr float VIEW_RISE = 0.8660254f;		// Screen pixels a pixel of height takes; one of depth takes half a pixel.
	constexpr float GUN_PITCH_RATE = 16.0f;		// How fast the drawn gun nods, in 32nds of a turn a second.

	// What the drawing shows for a sink amount.
	struct Pose
	{
		int BodyFrame = -1;			// Frame to draw instead of the body (build-up or rise set); -1 draws the body as usual.
		int TurretDrop = 0;			// Pixels the voxel turret is moved down and clipped at its foot.
		bool TurretHidden = false;	// The voxel turret is not drawn: fully inside the pylon, or the gun has its own pictures.
		float HeightScale = 1.0f;	// Share of the structure's height still standing (selection box, health bar).
		float LightScale = 1.0f;	// Share of its lamps and glow.
	};

	inline float Clamp01(float value)
	{
		return std::clamp(value, 0.0f, 1.0f);
	}

	// 0 to 1, slow at both ends.
	inline float Ease(float way)
	{
		way = Clamp01(way);
		return way * way * (3.0f - 2.0f * way);
	}

	/*
	 * Moves a sink amount toward what is wanted over dt game seconds. Never jumps: the rate is bounded by
	 * the fastest rise.
	 */
	inline float Step(float sink, Want want, float dt, Pace const & pace)
	{
		sink = Clamp01(sink);
		if (!(dt > 0.0f)) {
			return sink;
		}
		switch (want) {
			case WANT_DOWN:
				return Clamp01(sink + dt / pace.Sink);
			case WANT_UP:
				return Clamp01(sink - dt / pace.Rise);
			case WANT_UP_FAST:
				return Clamp01(sink - dt / FAST_RISE_SECONDS);
			default:
				return sink;
		}
	}

	/*
	 * What is wanted, from what the drawing side read of the game. held: its weapon is off or it is being
	 * sold; damaged: at or below the yellow health line (it stays up and shows its damaged art);
	 * idle_for: game seconds since an enemy was last near or it last had a target.
	 */
	inline Want Choose(bool held, bool damaged, bool has_target, bool enemy_near, float idle_for)
	{
		if (held) {
			return WANT_HOLD;
		}
		if (has_target) {
			return WANT_UP_FAST;
		}
		if (damaged || enemy_near || idle_for < IDLE_SECONDS) {
			return WANT_UP;
		}
		return WANT_DOWN;
	}

	/*
	 * Whether a turret's state is dropped, since seconds after its last update; below 0 the clock was turned back (another
	 * game). held: its weapon was off then. Such a turret stays where it was, so it is remembered however long it is out of
	 * view; any other takes its state anew when it is seen again.
	 */
	inline bool Is_Forgotten(bool held, double since)
	{
		return since < 0.0 || (!held && since > KEEP_SECONDS);
	}

	/*
	 * The sink amount of a turret that comes into view, from the one it had when it was last seen. It has long reached what it
	 * wants: no animation is shown for what it did out of view. A held one is still where it was; when that is not known
	 * (after a load) it stands where it would if it were not held.
	 */
	inline float Sink_In_View(float sink, bool known, bool held, bool damaged, bool has_target, bool enemy_near, float idle_for)
	{
		switch (Choose(held && known, damaged, has_target, enemy_near, idle_for)) {
			case WANT_HOLD:
				return Clamp01(sink);
			case WANT_DOWN:
				return 1.0f;
			default:
				return 0.0f;
		}
	}

	// The pose with the voxel turret and the build-up frames: the turret goes into the pylon, then the pylon into the open pit.
	inline Pose Pose_For(float sink, Profile const & profile)
	{
		Pose pose;
		sink = Clamp01(sink);
		float const turret = Clamp01(sink / TURRET_SHARE);
		float const pylon = Clamp01((sink - TURRET_SHARE) / (1.0f - TURRET_SHARE));
		pose.TurretDrop = static_cast<int>(std::lround(turret * static_cast<float>(profile.TurretPixels)));
		pose.TurretHidden = turret >= 1.0f;
		int const steps = profile.UpFrame - profile.OpenFrame;
		int const frame = profile.UpFrame - static_cast<int>(std::lround(pylon * static_cast<float>(steps)));
		pose.BodyFrame = (frame < profile.UpFrame) ? frame : -1;
		float const full = static_cast<float>(profile.PlatePixels + profile.PylonPixels + profile.TurretPixels);
		float const shown = static_cast<float>(profile.PlatePixels) + static_cast<float>(profile.PylonPixels) * (1.0f - pylon)
			+ static_cast<float>(profile.TurretPixels) * (1.0f - turret);
		pose.HeightScale = full > 0.0f ? shown / full : 1.0f;
		pose.LightScale = 1.0f - 0.75f * sink;
		return pose;
	}

	/*
	 * The build-up frame a structure being sold shows: the sale plays the build-up backward from the raised
	 * frame, so a lowered turret keeps its lowered frame until the sale's own frame passes below it.
	 */
	inline int Sale_Frame(int sale_frame, Pose const & pose)
	{
		return pose.BodyFrame >= 0 ? std::min(sale_frame, pose.BodyFrame) : sale_frame;
	}

	// Where the lift stands for a sink amount: at STEP_READY until the gun has turned, then down to 0. A 3D model stands between two steps too.
	inline float Lift_Place(float sink)
	{
		float const down = Clamp01((Clamp01(sink) - AIM_SHARE) / (1.0f - AIM_SHARE));
		return (1.0f - down) * static_cast<float>(STEP_READY);
	}

	inline int Lift_Step(float sink)
	{
		return static_cast<int>(std::lround(Lift_Place(sink)));
	}

	// The sink amount at which the lift stands at a place, and at a step.
	inline float Sink_At_Place(float place)
	{
		return AIM_SHARE + (1.0f - AIM_SHARE) * (1.0f - Clamp01(place / static_cast<float>(STEP_READY)));
	}

	inline float Sink_At_Step(int step)
	{
		return Sink_At_Place(static_cast<float>(step));
	}

	// The step a build-up frame stands for, in construction and (played backward) in a sale.
	inline int Buildup_Step(int frame, Profile const & profile)
	{
		return 2 * std::clamp(frame, profile.DownFrame, profile.UpFrame);
	}

	/*
	 * The sink amount of a turret being sold over dt game seconds: the gun folds as fast as it rises with a
	 * target, then body and gun go down with the sale's own build-up frame. A lowered turret stays as it is
	 * until the sale passes it.
	 */
	inline float Sale_Sink(float sink, float sale, float dt)
	{
		sink = Clamp01(sink);
		return std::max(sink, std::min(sale, sink + std::max(dt, 0.0f) / FAST_RISE_SECONDS));
	}

	inline float Sale_Sink(float sink, int sale_frame, float dt, Profile const & profile)
	{
		return Sale_Sink(sink, Sink_At_Step(Buildup_Step(sale_frame, profile)), dt);
	}

	// The pose with the pictures of the lift. BodyFrame is then the rise set's.
	inline Pose Lift_Pose(float sink, Profile const & profile)
	{
		Pose pose;
		int const step = Lift_Step(sink);
		pose.BodyFrame = (step < STEP_BODY) ? step : -1;
		pose.TurretHidden = true;
		float const risen = Clamp01(static_cast<float>(step - STEP_PLATE) / static_cast<float>(STEP_BODY - STEP_PLATE));
		float const full = static_cast<float>(profile.PlatePixels + profile.PylonPixels + profile.TurretPixels);
		pose.HeightScale = full > 0.0f ? (static_cast<float>(profile.PlatePixels) + (full - static_cast<float>(profile.PlatePixels)) * risen) / full : 1.0f;
		pose.LightScale = Clamp01(static_cast<float>(step - STEP_DARK) / static_cast<float>(STEP_BODY - STEP_DARK));
		return pose;
	}

	// How far the gun has turned from its real heading to GUN_STOW, 0 to 1, slow at both ends.
	inline float Aim_Turned(float sink)
	{
		return Ease(sink / AIM_SHARE);
	}

	/*
	 * The way from GUN_STOW to the real heading, in 64ths of a turn. The shorter way round is picked (pick) only while
	 * the gun is drawn at one of the two; between them it stays on the side it was last on, so a gun whose real heading
	 * moves past the opposite one is not thrown round.
	 */
	inline float Gun_Turn(float heading, float last, bool pick)
	{
		float const whole = static_cast<float>(GUN_FACINGS);
		float const turn = std::remainder(heading - static_cast<float>(GUN_STOW), whole);
		return pick ? turn : turn + whole * std::round((last - turn) / whole);
	}

	// The heading the gun is drawn at, in 64ths of a turn (not wrapped); turn as Gun_Turn gave it.
	inline float Gun_Heading(float sink, float turn)
	{
		return static_cast<float>(GUN_STOW) + turn * (1.0f - Aim_Turned(sink));
	}

	// Where a gun looks: its heading in 64ths of a turn (not wrapped), its pitch in 32nds, up positive.
	struct Aim
	{
		float Heading = 0.0f;
		float Pitch = 0.0f;
	};

	// The aim along a way over the map in leptons: x to cell east, y to cell south, z up.
	inline Aim Aim_Along(float x, float y, float z)
	{
		constexpr float TURN = 6.2831853f;
		return Aim{ std::atan2(-y, x) * static_cast<float>(GUN_FACINGS) / TURN, std::atan2(z, std::hypot(x, y)) * 32.0f / TURN };
	}

	// The shorter way from one heading to another.
	inline float Heading_Way(float from, float to)
	{
		return std::remainder(to - from, static_cast<float>(GUN_FACINGS));
	}

	/*
	 * The heading the drawn gun should have for a target. The game aims from a point in front of the one the gun stands on, so at that
	 * aim (aimed) the barrel would point past the target; line is the heading that points at it. The gun comes to that line together
	 * with the game's turret (real). From then on (reached) it stays on it by itself: the game aims afresh only every second tick, and
	 * a gun that followed it would step back in between while the target passes by. tick_turn is how far the game's turret turns in one.
	 */
	inline float Line_Heading(float line, float aimed, float real, float tick_turn, bool & reached)
	{
		float const lag = Heading_Way(real, aimed);
		reached = reached || std::fabs(lag) <= tick_turn;
		return reached ? line : line - lag;
	}

	// A heading moved toward another by at most step, the shorter way round.
	inline float Turn_Toward(float from, float to, float step)
	{
		float const way = Heading_Way(from, to);
		return std::fabs(way) <= step ? to : from + std::copysign(std::max(step, 0.0f), way);
	}

	inline float Step_Toward(float from, float to, float step)
	{
		return std::fabs(to - from) <= step ? to : from + std::copysign(std::max(step, 0.0f), to - from);
	}

	// The pitch the ready gun is drawn at; it levels as it turns to where it folds.
	inline float Gun_Tilt(float sink, float pitch)
	{
		return std::clamp(pitch * (1.0f - Aim_Turned(sink)), static_cast<float>(GUN_PITCH_MIN), static_cast<float>(GUN_PITCH_MAX));
	}

	// The gun set's frame for a sink amount; pitch is the drawn gun's in 32nds of a turn, up positive.
	inline int Gun_Frame(float sink, float turn, float pitch)
	{
		int const step = Lift_Step(sink);
		if (step < STEP_READY) {
			return GUN_FOLD + step;
		}
		int const facing = static_cast<int>(std::lround(Gun_Heading(sink, turn))) & (GUN_FACINGS - 1);
		int const tilt = std::clamp(static_cast<int>(std::lround(pitch * (1.0f - Aim_Turned(sink)))), GUN_PITCH_MIN, GUN_PITCH_MAX);
		return (tilt - GUN_PITCH_MIN) * GUN_FACINGS + facing;
	}

	// The gun as it is drawn. Angles in radians: the heading counter-clockwise from the right of the screen.
	struct GunPose
	{
		float Heading;
		float Pitch;
		float Reach;	// How far barrel and ring are run out, 0 to 1.
		float Down;		// Pixels the lift is down.
		bool Ready;		// It is up and level.
	};

	// At a place of the lift, looking along a heading in 64ths of a turn and, when it is ready, a pitch in 32nds.
	inline GunPose Gun_Pose(float place, float heading, float pitch)
	{
		constexpr float TURN = 6.2831853f;
		float const way = heading * TURN / static_cast<float>(GUN_FACINGS) - TURN / 8.0f;
		if (place >= static_cast<float>(STEP_READY)) {
			return GunPose{ way, pitch * TURN / 32.0f, 1.0f, 0.0f, true };
		}
		float const level = (place - static_cast<float>(STEP_BODY)) / static_cast<float>(STEP_READY - STEP_BODY);
		return GunPose{ way, GUN_FOLD_PITCH * TURN / 360.0f * (1.0f - Ease((level - 0.12f) / 0.88f)), Ease(1.25f * level),
			std::clamp(static_cast<float>(STEP_BODY) - place, 0.0f, static_cast<float>(STEP_BODY - 10)), false };
	}

	// As a frame of the gun set shows it.
	inline GunPose Gun_Pose(int frame)
	{
		if (frame < GUN_FOLD) {
			return Gun_Pose(static_cast<float>(STEP_READY), static_cast<float>(frame % GUN_FACINGS), static_cast<float>(frame / GUN_FACINGS + GUN_PITCH_MIN));
		}
		return Gun_Pose(static_cast<float>(frame - GUN_FOLD), static_cast<float>(GUN_STOW), 0.0f);
	}

	struct Spot
	{
		float X;
		float Y;
	};

	// Where the gun has its lens, from the middle of its picture, y down.
	inline Spot Gun_Lens(GunPose const & pose)
	{
		float const along = GUN_LENS_IN + (GUN_LENS - GUN_LENS_IN) * pose.Reach;
		float const out = along * std::cos(pose.Pitch) - GUN_LINE * std::sin(pose.Pitch);
		float const up = along * std::sin(pose.Pitch) + GUN_LINE * std::cos(pose.Pitch);
		// The lift goes down along the lean of the pylon, then straight.
		float const straight = std::clamp(pose.Down - 8.0f, 0.0f, 6.0f);
		float const lean = 0.3f * (std::min(pose.Down, 8.0f) + straight - straight * straight / 12.0f);
		return Spot{ out * std::cos(pose.Heading) + 0.74f * lean,
			-GUN_TRUNNION - 0.5f * out * std::sin(pose.Heading) - VIEW_RISE * up + pose.Down - 0.5f * lean };
	}

	// A stretch of a beam, in pixels on the screen from the lens.
	struct BeamPart
	{
		float From;
		float To;
		bool Behind;	// Part of the gun is in front of it.
	};
	constexpr int BEAM_PARTS = 5;

	/*
	 * Cuts a beam of a length on the screen, with pad more at both ends, where the gun covers it, and returns how
	 * many parts that makes. The edge of the muzzle covers its start when the gun looks away from the viewer, and the near side
	 * of the ring a stretch before, at or behind the ring: both lie round the beam's own line, so all of it follows from
	 * how far that line points at the viewer. A gun on its lift covers nothing.
	 */
	inline int Beam_Parts(GunPose const & pose, float length, float pad, BeamPart (&parts)[BEAM_PARTS])
	{
		float at = -pad;
		float const end = length + pad;
		int count = 0;
		auto const add = [&](float to, bool behind) {
			to = std::min(to, end);
			if (to > at) {
				parts[count++] = BeamPart{ at, to, behind };
				at = to;
			}
		};
		if (pose.Ready) {
			float const toward = 0.5f * std::sin(pose.Pitch) - VIEW_RISE * std::cos(pose.Pitch) * std::sin(pose.Heading);
			float const across = std::sqrt(std::max(0.0f, 1.0f - toward * toward));
			if (toward < 0.0f) {
				add(-toward * GUN_MUZZLE_EDGE, true);
			}
			float const ring = (GUN_RING - GUN_LENS) * across;
			float const from = ring - GUN_RING_HALF * across - toward * (toward > 0.0f ? GUN_RING_EDGE : GUN_RING_HOLE);
			float const to = ring + GUN_RING_HALF * across - toward * (toward > 0.0f ? GUN_RING_HOLE : GUN_RING_EDGE);
			if (to > at) {
				add(from, false);
				add(to, true);
			}
		}
		add(end, false);
		return count;
	}

	/*
	 * Whether a shape file in memory (ShapeSet) has this canvas and this many frames, each of them empty or packed line by
	 * line and wholly inside both the canvas and the file: a set that is missing something is not used at all.
	 */
	inline bool Shape_File_Fits(void const * memory, size_t size, int width, int height, int count)
	{
		constexpr size_t HEADER = 8;
		constexpr size_t RECORD = 24;
		unsigned char const * const data = static_cast<unsigned char const *>(memory);
		auto const word = [data](size_t at) { return static_cast<int>(data[at]) | (static_cast<int>(data[at + 1]) << 8); };
		if (data == nullptr || size < HEADER || word(2) != width || word(4) != height || word(6) != count
			|| size < HEADER + RECORD * static_cast<size_t>(count)) {
			return false;
		}
		for (int i = 0; i < count; i++) {
			size_t const at = HEADER + RECORD * static_cast<size_t>(i);
			int const w = word(at + 4);
			int const h = word(at + 6);
			if (w == 0 || h == 0) {
				continue;
			}
			if (word(at) + w > width || word(at + 2) + h > height || (data[at + 8] & 2) == 0) {
				return false;
			}
			size_t line = static_cast<size_t>(word(at + 20)) | (static_cast<size_t>(word(at + 22)) << 16);
			for (int row = 0; row < h; row++) {
				if (line + 2 > size || line + static_cast<size_t>(word(line)) > size) {
					return false;
				}
				size_t const end = line + static_cast<size_t>(word(line));
				int pixels = 0;
				for (line += 2; line < end; line++) {
					// A zero is followed by how many clear pixels it stands for.
					pixels += (data[line] != 0) ? 1 : (line + 1 < end) ? data[++line] : width + 1;
				}
				if (pixels != w) {
					return false;
				}
				line = end;
			}
		}
		return true;
	}

	/*
	 * Radius, in cells, inside which an enemy raises the turret: wider than its weapon's reach (by two
	 * cells) and at least its sight, so it is up before it can fire.
	 */
	inline int Watch_Radius(int sight_cells, int range_leptons)
	{
		int const range_cells = (std::max(range_leptons, 0) + 255) / 256;
		return std::clamp(std::max(sight_cells, range_cells + 2), 1, 16);
	}

	/*
	 * Whether a turret scans for enemies on this frame, from the frame it last scanned (below 0: never). At least
	 * every SCAN_EVERY game frames, by the distance and not a remainder, so drawn frames that skip game frames
	 * (a fast game speed at a low frame rate) can never step over its turn. A frame before the last scan (a load
	 * or restart turned the clock back) scans at once.
	 */
	constexpr int SCAN_EVERY = 4;
	inline bool Scan_Due(int frame, int last_scan)
	{
		return last_scan < 0 || frame < last_scan || frame - last_scan >= SCAN_EVERY;
	}

	/*
	 * The scan frame recorded for a turret's first scan, when it comes into view: set back by up to SCAN_EVERY - 1
	 * frames by its ID, so turrets that come into view together do not all scan again on the same frame.
	 */
	inline int Scan_First(int frame, unsigned id)
	{
		return frame - static_cast<int>(id % static_cast<unsigned>(SCAN_EVERY));
	}
}
