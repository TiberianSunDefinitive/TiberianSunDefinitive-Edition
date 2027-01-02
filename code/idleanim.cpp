/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "idleanim.h"
#include "ambience.h"
#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "devoptions.h"
#include "ftimer.h"
#include "globals.h"
#include "goptions.h"
#include "ilocos.h"
#include "infantry.h"
#include "renderinterp.h"
#include "rules.h"
#include "spawner.h"
#include "stimer.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"
#include "vehicle3d.h"
#include "voxlib.h"
#include "voxmeta.h"
#include "motlib.h"
#include "ramp.hh"

#include <algorithm>
#include <climits>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>


namespace
{
	using namespace IdleAnim;

	// Built-in assignment, used when IDLEANIM.INI is missing or has no row for a type.
	struct DefaultRow
	{
		char const * Type;
		char const * Anims;
	};

	DefaultRow const _Defaults[] = {
		{"MCV", "settle / sigh"},
		{"NMCV", "settle / sigh"},
		{"HARV", "twitch,settle / shake"},
		{"HORV", "twitch,settle / shake"},
		{"WEED", "twitch,settle / shake"},
		{"APC", "settle,shudder / bounce"},
		{"4TNK", "scan,sweep,lift / sigh"},
		{"MMCH", "scan,sweep,step / jog"},
		{"SMECH", "sway,step / moonwalk"},
		{"HMEC", "sway,step / stomp"},
		{"JUGG", "sway,step / squat,stomp"},
		{"DEFENDER", "sway,step / stomp"},
		{"REAPER", "sway,step / tapstep"},
		{"BIKE", "settle,shudder / wheelie"},
		{"BGGY", "settle,shudder / doughnut"},
		{"SAPC", "settle,shudder / wiggle"},
		{"SUBTANK", "settle,shudder / wiggle"},
		{"SONIC", "scan,sweep / tremble"},
		{"STNK", "settle,shudder / nod"},
		{"ART2", "settle,shudder / nod"},
		{"TTNK", "scan,sweep,lift,settle / wave"},
		{"HVR", "drift,sweep,lift / pirouette"},
		{"LPST", "settle / sigh"},
		{"NLPST", "settle / sigh"},
		{"REPAIR", "settle,shudder / wave,waggle"},
		{"LIMPET", "rev / scuttle"},
		{"MOBILEMP", "settle,shudder / bounce"},
		{"CMOBILEMP", "settle,shudder / bounce"},
		{"SGEN", "settle / sigh"},
		{"MOBWARG", "settle / sigh"},
		{"MOBWARN", "settle / sigh"},
		{"ICBM", "settle / nod"},
		{"FLMTNK", "settle,shudder / shake"},
		{"TDFTNK", "settle,shudder / shake"},
		{"MNTK", "settle / sigh"},
		{"CAR", "settle / bounce"},
		{"BUS", "settle / bounce"},
		{"PICK", "settle / bounce"},
		{"WINI", "settle / bounce"},
		{"TRUCKA", "settle / bounce"},
		{"TRUCKB", "settle / bounce"},
		// Tokyo Blue-Zone 17-vehicle mixed-era fleet
		{"TKKBOX", "settle / bounce"},
		{"TKKOBV", "settle / bounce"},
		{"TKKTR", "settle / bounce"},
		{"TKSHOB", "settle / bounce"},
		{"TKAMBU", "settle / bounce"},
		{"TKKEI", "settle / bounce"},
		{"TKTAXI", "drift,sweep,lift / pirouette"},
		{"TKDELV", "settle / bounce"},
		{"TKCLNR", "scan,sweep / tremble"},
		{"TKMAIV", "scan,sweep / tremble"},
		{"TKSHTL", "drift,sweep,lift / pirouette"},
		{"TKSEDN", "settle / bounce"},
		{"TKHATC", "settle / bounce"},
		{"TKMPV", "settle / bounce"},
		{"TKCPEX", "settle / bounce"},
		{"TKCVAN", "settle / bounce"},
		{"TKCROS", "settle / bounce"},
		{"TD1TNK", "scan,sweep,lift,settle"},
		{"TD2TNK", "scan,sweep,lift,settle"},
		{"TD4TNK", "scan,sweep,lift,settle"},
		{"TDJEEP", "sweep,settle,shudder"},
		{"TDM113", "sweep,settle,shudder"},
		{"TDMLRS", "sweep,lift,settle"},
		{"TDARTY", "lift,settle"},
		{"JFISH", "none"},
		{"VISC_SML", "none"},
		{"VISC_LRG", "none"},
		{"GHUNTER", "none"},
		{"NHUNTER", "none"},
	};

	enum { MAX_LIST = 4 };

	struct TypeData
	{
		bool Resolved = false;
		bool Excluded = false;
		unsigned Caps = 0;
		int Subtle[MAX_LIST] = {};
		int SubtleCount = 0;
		int Character[MAX_LIST] = {};
		int CharacterCount = 0;
	};

	struct Settings
	{
		double SubtleMin = 30.0;
		double SubtleMax = 45.0;
		double CharacterMin = 180.0;
		double CharacterMax = 300.0;
		double MinIdle = 12.0;
		double CharacterGap = 20.0;
		int Test = IDLE_NONE;		// IDLE_COUNT means every animation.
	};

	struct Entry
	{
		UnitClass const * Object = nullptr;
		double IdleSince = 0.0;
		double LastSeen = -1.0;
		int LastStrength = 0;
		int Anim = IDLE_NONE;
		bool Character = false;
		double Start = 0.0;
		uint32_t Seed = 0;
		bool Cancelling = false;
		int Lane = -1;
		double CancelledFor = 0.0;		// Milliseconds of real time since the cancel, without those of a pause,
		unsigned Clock = 0;				// up to this one (Spawner_Render_Clock_Ms).
		Pose CancelPose;
		long long LastSubtleSlot = LLONG_MIN;
		long long LastCharacterSlot = LLONG_MIN;
	};

	constexpr double START_WINDOW = 0.25;		// A slot starts only if the unit is drawn this soon after its start.
	constexpr double SEEN_GAP = 0.5;			// Not drawn for longer than this: idle time counts again from now.
	constexpr double TEST_CYCLE = 9.0;
	constexpr double TEST_IDLE = 2.0;
	constexpr double PRUNE_EVERY = 10.0;

	bool _Loaded = false;
	Settings _Settings;
	std::unordered_map<std::string, std::string> _Rows;
	std::vector<TypeData> _Types;
	std::unordered_map<int, Entry> _Entries;
	CharacterLanes _Lanes;
	double _LastPrune = 0.0;
	bool _HaveBasis = false;
	float _BasisX[2] = {};
	float _BasisY[2] = {};


	std::string Upper(char const * text)
	{
		std::string out(text != nullptr ? text : "");
		for (char & c : out) {
			c = (char)toupper((unsigned char)c);
		}
		return(out);
	}


	void Load(void)
	{
		_Loaded = true;
		for (DefaultRow const & row : _Defaults) {
			_Rows[row.Type] = row.Anims;
		}

		CCFileClass file("IDLEANIM.INI");
		if (!file.Is_Available()) {
			return;
		}
		CCINIClass ini;
		if (!ini.Load(file, false)) {
			return;
		}

		char const * const G = "General";
		_Settings.SubtleMin = std::clamp(ini.Get_Float(G, "SubtleMin", _Settings.SubtleMin), 5.0, 3600.0);
		_Settings.SubtleMax = std::clamp(ini.Get_Float(G, "SubtleMax", _Settings.SubtleMax), _Settings.SubtleMin, 3600.0);
		_Settings.CharacterMin = std::clamp(ini.Get_Float(G, "CharacterMin", _Settings.CharacterMin), 10.0, 36000.0);
		_Settings.CharacterMax = std::clamp(ini.Get_Float(G, "CharacterMax", _Settings.CharacterMax), _Settings.CharacterMin, 36000.0);
		_Settings.MinIdle = std::clamp(ini.Get_Float(G, "MinIdle", _Settings.MinIdle), 0.0, 3600.0);
		_Settings.CharacterGap = std::clamp(ini.Get_Float(G, "CharacterGap", _Settings.CharacterGap), 0.0, 3600.0);

		char buffer[128];
		ini.Get_String(G, "Test", "", buffer, sizeof(buffer));
		if (buffer[0] == '*') {
			_Settings.Test = IDLE_COUNT;
		} else if (buffer[0] != '\0') {
			_Settings.Test = Find(buffer);
		}

		int const count = ini.Entry_Count("Types");
		for (int i = 0; i < count; i++) {
			char const * entry = ini.Get_Entry("Types", i);
			if (entry != nullptr && ini.Get_String("Types", entry, "", buffer, sizeof(buffer)) > 0) {
				_Rows[Upper(entry)] = buffer;
			}
		}
	}


	unsigned Caps_Of(UnitTypeClass const * type)
	{
		unsigned const circle = (type->TurretArc <= 0 || type->TurretArc >= 180) ? unsigned(CAN_CIRCLE) : 0u;
		if (type->IsVoxel) {
			bool const has_vox = type->Voxel.VoxLib != nullptr && !type->Voxel.VoxLib->Load_Failed();
			bool const has_3d = Vehicle3D::Has_Candidate(*type);
			if (!has_vox && !has_3d) {
				return(0);
			}
			unsigned caps = CAN_ROTATE | CAN_LIFT;
			if (has_vox) {
				if (type->IsTurretEquipped && (type->AuxVoxel.VoxLib != nullptr || type->AuxVoxel2.VoxLib != nullptr)) {
					caps |= CAN_TURRET | CAN_GUN | circle;
				}
			} else if (type->IsTurretEquipped && (Vehicle3D::Has_Turret(type->Graphic_Name()) || Vehicle3D::Has_Barrel(type->Graphic_Name()))) {
				caps |= CAN_TURRET | (Vehicle3D::Has_Barrel(type->Graphic_Name()) ? CAN_GUN : 0u) | circle;
			}
			bool const walker = (type->Locomotor == CLSID_MechLocomotion || type->Locomotor == CLSID_WalkLocomotion)
				|| (!has_vox && Vehicle3D::Is_Walker(type->Graphic_Name()));
			int const live_frames = (type->Voxel.MotLib != nullptr && !type->Voxel.MotLib->Load_Failed()) ? type->Voxel.MotLib->Get_Frame_Count() : 0;
			int const mot_frames = VoxMeta::Resolve_Hva_Frames(live_frames, VoxMeta::Global().Find(type->Graphic_Name()));
			if (walker && mot_frames > 1) {
				caps |= CAN_WALK;
			}
			return(caps);
		}
		if (type->IsLimpetDrone) {
			return(0);
		}
		unsigned caps = 0;
		if (type->IsTurretEquipped) {
			caps |= CAN_TURRET | CAN_LIFT | circle;
		}
		if (type->WalkFrames > 1 && type->Facings == FACING_COUNT) {
			caps |= CAN_WALK;
		}
		return(caps);
	}


	// "subtle,subtle / character,character" into the two lists, keeping what the unit can play.
	void Parse_Row(std::string const & row, TypeData & data)
	{
		int * list = data.Subtle;
		int * count = &data.SubtleCount;
		std::string name;
		auto flush = [&]() {
			size_t const a = name.find_first_not_of(" \t");
			size_t const b = name.find_last_not_of(" \t");
			if (a != std::string::npos) {
				int const anim = Find(name.substr(a, b - a + 1).c_str());
				if (Can_Play(anim, data.Caps) && *count < MAX_LIST) {
					list[(*count)++] = anim;
				}
			}
			name.clear();
		};
		for (char c : row) {
			if (c == ',' || c == '/') {
				flush();
				if (c == '/') {
					list = data.Character;
					count = &data.CharacterCount;
				}
			} else if (c != ';') {
				name += c;
			} else {
				break;
			}
		}
		flush();
	}


	TypeData const & Type_Data(UnitTypeClass const * type)
	{
		int const index = (int)type->HeapID;
		if (index >= (int)_Types.size()) {
			_Types.resize(index + 1);
		}
		TypeData & data = _Types[index];
		if (data.Resolved) {
			return(data);
		}
		data.Resolved = true;
		data.Caps = Caps_Of(type);
		data.Excluded = type->IsTrain || type->IsJellyfish || type->IsSmallVisceroid || type->IsLargeVisceroid || type->IsHunterSeeker;

		auto found = _Rows.find(Upper(type->IniName));
		if (found != _Rows.end()) {
			std::string const row = Upper(found->second.c_str());
			if (row.find("NONE") == 0) {
				data.Excluded = true;
			}
			Parse_Row(found->second, data);
		}

		if (data.SubtleCount == 0) {
			int const fallback[] = {IDLE_SCAN, IDLE_STEP, IDLE_SWAY, IDLE_SETTLE, IDLE_SHUDDER, IDLE_REV};
			for (int anim : fallback) {
				if (Can_Play(anim, data.Caps) && data.SubtleCount < 2) {
					if (anim == IDLE_SWAY && !(data.Caps & CAN_WALK)) {
						continue;
					}
					if (anim == IDLE_REV && data.SubtleCount > 0) {
						continue;
					}
					data.Subtle[data.SubtleCount++] = anim;
				}
			}
		}
		return(data);
	}


	double Clock(void)
	{
		return((static_cast<double>(Frame) - 1.0 + std::clamp(static_cast<double>(RenderInterp::Alpha()), 0.0, 1.0)) / TICKS_PER_SECOND);
	}


	bool Is_Waiting_Mission(MissionType mission)
	{
		return(mission == MISSION_GUARD || mission == MISSION_STICKY || mission == MISSION_SLEEP
			|| mission == MISSION_GUARD_AREA || mission == MISSION_AMBUSH);
	}


	bool Is_Idle(UnitClass const & unit)
	{
		if (!unit.IsActive || unit.IsInLimbo || unit.Strength <= 0 || unit.IsToExplode) return(false);
		if (unit.IsInTransport || unit.IsSinking || unit.IsFalling || unit.IsTethered || unit.In_Radio_Contact()) return(false);
		if (unit.Cloak != UNCLOAKED || unit.StunDuration > 0) return(false);
		if (unit.TarCom != nullptr || unit.NavCom != nullptr) return(false);
		if (unit.TertiaryTarget != nullptr && unit.Has_Contact_Tertiary()) return(false);
		if (!Is_Waiting_Mission(unit.CurrentMission) || unit.MissionQueue != MISSION_NONE) return(false);
		if (unit.IsDeploying || unit.IsUnloading || unit.IsDumping || unit.IsHarvesting || unit.IsFiring || unit.IsRotating || unit.IsInRecoilState) return(false);
		if (unit.FiringSyncDelay >= 0 || unit.DeathCounter >= 0 || unit.CurrentTube >= 0) return(false);
		if (unit.PrimaryFacing.Is_Rotating() || unit.SecondaryFacing.Is_Rotating()) return(false);
		if (unit.Locomotion == nullptr) return(false);
		if (unit.Locomotion->Is_Moving() || unit.Locomotion->Is_Moving_Now() || !unit.Locomotion->Is_Powered()) return(false);
		if (unit.Locomotion->In_Which_Layer() != LAYER_GROUND) return(false);

		// A borrowed locomotor (leaving the factory, a tunnel, a drop pod) means the unit is being moved for it.
		IPersistPtr persist(unit.Locomotion);
		CLSID clsid;
		if (persist == nullptr || FAILED(persist->GetClassID(&clsid)) || clsid != unit.Class->Locomotor) return(false);
		return(true);
	}


	// How far the unit's body may play an animation: a hovering craft that has settled on the ground lies there (idleanim.h).
	float Body_Share(UnitClass const & unit)
	{
		if (unit.Class->Locomotor != CLSID_HoverLocomotion || unit.IsInLimbo) {
			return(1.0f);
		}
		return(Float_Share((float)unit.HeightAGL));
	}


	// Keeps of the list what such a craft can play now.
	int Playable(int const * list, int count, bool lies, int (&out)[MAX_LIST])
	{
		int n = 0;
		for (int i = 0; i < count && n < MAX_LIST; i++) {
			if (!lies || Plays_On_Ground(list[i])) {
				out[n++] = list[i];
			}
		}
		return(n);
	}


	bool On_Level_Ground(UnitClass const & unit)
	{
		return(!unit.IsOnBridge && Map[unit.Get_Coord()].Ramp == RAMP_NONE);
	}


	void Begin(Entry & entry, int anim, double start, uint32_t seed, bool character)
	{
		entry.Anim = anim;
		entry.Start = start;
		entry.Seed = seed;
		entry.Character = character;
		entry.Cancelling = false;
		entry.Lane = character ? _Lanes.Take(start + Info(anim).Duration) : -1;
	}

	void Notify_Start(UnitClass const & unit, int anim)
	{
		if (anim == IDLE_NONE || !Options.IsFoleyDestruction || unit.Class == nullptr) {
			return;
		}
		Coord const at = unit.Center_Coord();
		if (Map.In_Radar(at) && !Map.Is_Shrouded_Apparent(at) && !Map.Is_Fogged_Apparent(at) && unit.Visual_Character() == VISUAL_NORMAL) {
			bool const heavy = (unit.Class->WalkFrames > 0 || unit.Class->MaxStrength >= 450);
			Ambience::On_Vehicle_Idle_Move(at, heavy);
		}
	}


	void End(Entry & entry)
	{
		entry.Anim = IDLE_NONE;
		entry.Cancelling = false;
	}


	void Try_Start(UnitClass const & unit, Entry & entry, TypeData const & type, double now, int level)
	{
		uint32_t const id = (uint32_t)unit.ID;
		double const idle = now - entry.IdleSince;
		bool const lies = Body_Share(unit) < 0.5f;
		int subtle[MAX_LIST];
		int character[MAX_LIST];
		int const subtle_count = Playable(type.Subtle, type.SubtleCount, lies, subtle);
		int const character_count = Playable(type.Character, type.CharacterCount, lies, character);

		if (_Settings.Test != IDLE_NONE) {
			int list[MAX_LIST * 2];
			int n = 0;
			for (int i = 0; i < subtle_count; i++) list[n++] = subtle[i];
			if (level >= 2) for (int i = 0; i < character_count; i++) list[n++] = character[i];
			if (_Settings.Test != IDLE_COUNT) {
				int const want = _Settings.Test;
				n = (int)(std::find(list, list + n, want) != list + n) ? 1 : 0;
				list[0] = want;
			}
			if (n == 0 || idle < TEST_IDLE) {
				return;
			}
			double const phase = TEST_CYCLE * Unit01(Hash(id, 0x7E57u));
			long long const k = (long long)std::floor((now - phase) / TEST_CYCLE);
			double const start = phase + (double)k * TEST_CYCLE;
			if (k != entry.LastSubtleSlot && now - start < START_WINDOW && start - entry.IdleSince >= 0.0) {
				entry.LastSubtleSlot = k;
				int const anim = list[(int)(((k % n) + n) % n)];
				Begin(entry, anim, start, Anim_Seed(id, k), false);
				Notify_Start(unit, anim);
			}
			return;
		}

		bool const red = unit.HealthRatio <= Rule->ConditionRed;

		// The Developer page's rate divides the gaps between animations; 0 starts none.
		double const rate = Dev_Look(DEVLOOK_IDLE_RATE);
		if (rate < 0.01) {
			return;
		}

		if (level >= 2 && !red && character_count > 0 && On_Level_Ground(unit)) {
			Slot const slot = Slot_At(id, now, _Settings.CharacterMin / rate, _Settings.CharacterMax / rate, SALT_CHARACTER);
			if (slot.Index != entry.LastCharacterSlot && now >= slot.Start && now - slot.Start < START_WINDOW
				&& slot.Start - entry.IdleSince >= _Settings.MinIdle && _Lanes.Free(slot.Start, _Settings.CharacterGap)) {
				entry.LastCharacterSlot = slot.Index;
				uint32_t const seed = Anim_Seed(id, slot.Index);
				Begin(entry, character[(seed >> 4) % (uint32_t)character_count], slot.Start, seed, true);
				Notify_Start(unit, entry.Anim);
				return;
			}
		}

		if (subtle_count > 0) {
			Slot const slot = Slot_At(id, now, _Settings.SubtleMin / rate, _Settings.SubtleMax / rate, SALT_SUBTLE);
			if (red && (slot.Index & 1) != 0) {
				return;
			}
			if (slot.Index != entry.LastSubtleSlot && now >= slot.Start && now - slot.Start < START_WINDOW
				&& slot.Start - entry.IdleSince >= _Settings.MinIdle) {
				entry.LastSubtleSlot = slot.Index;
				uint32_t const seed = Anim_Seed(id, slot.Index);
				Begin(entry, subtle[(seed >> 4) % (uint32_t)subtle_count], slot.Start, seed, false);
				Notify_Start(unit, entry.Anim);
			}
		}
	}


	void Prune(double now)
	{
		if (now >= _LastPrune && now - _LastPrune < PRUNE_EVERY) {
			return;
		}
		_LastPrune = now;
		for (auto it = _Entries.begin(); it != _Entries.end(); ) {
			if (it->second.LastSeen < now - PRUNE_EVERY || it->second.LastSeen > now) {
				it = _Entries.erase(it);
			} else {
				++it;
			}
		}
	}


	// Screen pixels of one lepton along world X and world Y.
	void Projection_Basis(void)
	{
		if (_HaveBasis || TacticalMap == nullptr) {
			return;
		}
		Point2D const o = TacticalMap->Coord_To_Pixel_Absolute(Point2D(0, 0));
		Point2D const x = TacticalMap->Coord_To_Pixel_Absolute(Point2D(4096, 0));
		Point2D const y = TacticalMap->Coord_To_Pixel_Absolute(Point2D(0, 4096));
		_BasisX[0] = (x.X - o.X) / 4096.0f;
		_BasisX[1] = (x.Y - o.Y) / 4096.0f;
		_BasisY[0] = (y.X - o.X) / 4096.0f;
		_BasisY[1] = (y.Y - o.Y) / 4096.0f;
		_HaveBasis = true;
	}


	DrawPose Resolve(UnitClass const & unit, Pose const & pose)
	{
		DrawPose out;
		if (Is_Rest(pose)) {
			return(out);
		}
		out.Active = true;
		out.BodyYaw = pose.BodyYaw;
		out.TurretYaw = pose.TurretYaw;
		out.Pitch = std::clamp(pose.Pitch, -MAX_TILT, MAX_TILT);
		out.Roll = std::clamp(pose.Roll, -MAX_TILT, MAX_TILT);
		out.Rotates = out.BodyYaw != 0.0f || out.Pitch != 0.0f || out.Roll != 0.0f;
		out.TurretFacing = (int)std::lround(-Wrap_Angle(pose.BodyYaw + pose.TurretYaw) * (65536.0f / TWO_PI));
		out.Lift = (int)std::lround(std::clamp(pose.Lift, -MAX_LIFT, MAX_LIFT));
		out.GunPitch = std::clamp(pose.GunPitch, -MAX_GUN, MAX_GUN);
		out.Walk = pose.Walk;
		out.WalkPhase = pose.WalkPhase;

		float const forward = std::clamp(pose.Forward, -MAX_SLIDE, MAX_SLIDE);
		float const side = std::clamp(pose.Side, -MAX_SLIDE, MAX_SLIDE);
		if (forward != 0.0f || side != 0.0f) {
			Projection_Basis();

			// The world direction of the unit's facing, as Move_Coord has it; its right is a quarter turn clockwise.
			double const radian = unit.PrimaryFacing.Current().As_Radian();
			float const fx = (float)std::cos(radian);
			float const fy = (float)-std::sin(radian);
			float const wx = fx * forward - fy * side;
			float const wy = fy * forward + fx * side;
			out.SlideX = (int)std::lround(wx * _BasisX[0] + wy * _BasisY[0]);
			out.SlideY = (int)std::lround(wx * _BasisX[1] + wy * _BasisY[1]);
		}
		return(out);
	}
}


DrawPose IdleAnim::Pose_For(UnitClass const & unit)
{
	int const level = std::clamp((int)Options.VehicleIdleAnimations, 0, 2);
	if (level == 0 || unit.Class == nullptr) {
		if (level == 0 && !_Entries.empty()) {
			Clear();
		}
		return(DrawPose());
	}
	if (!_Loaded) {
		Load();
	}
	TypeData const & type = Type_Data(unit.Class);
	if (type.Excluded || type.SubtleCount + type.CharacterCount == 0) {
		return(DrawPose());
	}

	double const now = Clock();
	Prune(now);

	Entry & entry = _Entries[unit.ID];
	if (entry.Object != &unit || now < entry.LastSeen) {
		entry = Entry();
		entry.Object = &unit;
		entry.LastStrength = unit.Strength;
	}

	bool const unseen = entry.LastSeen < 0.0 || now - entry.LastSeen > SEEN_GAP;
	unsigned const clock = Spawner_Render_Clock_Ms();
	if (now > entry.LastSeen) {
		entry.CancelledFor += (double)(clock - entry.Clock);	// Unsigned: right across the clock's wrap.
	}
	entry.Clock = clock;
	bool const hit = unit.Strength < entry.LastStrength;
	entry.LastStrength = unit.Strength;
	bool const idle = !hit && Is_Idle(unit);
	if (!idle || unseen) {
		entry.IdleSince = now;
	}
	entry.LastSeen = now;

	float const share = Body_Share(unit);
	if (entry.Anim != IDLE_NONE && !entry.Cancelling && (!idle || unseen || (entry.Character && level < 2))) {
		entry.CancelPose = Grounded(Mask(Evaluate(entry.Anim, (float)(now - entry.Start), entry.Seed), type.Caps), share);
		entry.Cancelling = true;
		entry.CancelledFor = unseen ? CANCEL_MS : 0.0;
		if (entry.Character) {
			_Lanes.Release(entry.Lane, now);
		}
	}

	Pose pose;
	if (entry.Anim != IDLE_NONE) {
		if (entry.Cancelling) {
			if (entry.CancelledFor >= CANCEL_MS) {
				End(entry);
			} else {
				pose = Cancelled(entry.CancelPose, entry.CancelledFor);
			}
		} else if (now - entry.Start >= Info(entry.Anim).Duration) {
			End(entry);
		} else {
			pose = Grounded(Mask(Evaluate(entry.Anim, (float)(now - entry.Start), entry.Seed), type.Caps), share);
		}
	}

	if (entry.Anim == IDLE_NONE && idle) {
		Try_Start(unit, entry, type, now, level);
		if (entry.Anim != IDLE_NONE) {
			pose = Grounded(Mask(Evaluate(entry.Anim, (float)(now - entry.Start), entry.Seed), type.Caps), share);
		}
	}
	return(Resolve(unit, pose));
}


bool IdleAnim::Bench_Begin(UnitClass const & unit, int anim)
{
	if (unit.Class == nullptr || anim <= IDLE_NONE || anim >= IDLE_COUNT || Options.VehicleIdleAnimations <= 0) {
		return(false);
	}
	if (!_Loaded) {
		Load();
	}
	TypeData const & type = Type_Data(unit.Class);
	if (type.Excluded || type.SubtleCount + type.CharacterCount == 0 || !Can_Play(anim, type.Caps) || !Is_Idle(unit)) {
		return(false);
	}

	// The earliest moment a picture of this tick can show, so the next picture never lies before the start.
	double const now = (static_cast<double>(Frame) - 1.0) / TICKS_PER_SECOND;
	Entry & entry = _Entries[unit.ID];
	if (entry.Object != &unit) {
		entry = Entry();
		entry.Object = &unit;
	}
	entry.LastStrength = unit.Strength;
	entry.IdleSince = now;
	entry.LastSeen = now;
	Begin(entry, anim, now, Anim_Seed(static_cast<uint32_t>(unit.ID), 0), false);
	return(true);
}


void IdleAnim::Clear(void)
{
	_Entries.clear();
	_Lanes.Reset();
	_LastPrune = 0.0;
}


static bool Infantry_Standing_Idle(InfantryClass const & infantry)
{
	if (std::clamp((int)Options.VehicleIdleAnimations, 0, 2) == 0 || !infantry.IsActive || infantry.IsInLimbo || infantry.Strength <= 0) {
		return(false);
	}
	if ((infantry.Doing != DO_STAND_READY && infantry.Doing != DO_STAND_GUARD) || infantry.HeightAGL > 0 || infantry.CurrentTube != -1) {
		return(false);
	}
	if (infantry.TarCom != nullptr || infantry.NavCom != nullptr || infantry.IsFiring || infantry.IsInTransport || infantry.Cloak != UNCLOAKED) {
		return(false);
	}
	return(infantry.Locomotion != nullptr && !infantry.Locomotion->Is_Moving());
}


int IdleAnim::Infantry_Draw_Lift(InfantryClass const & infantry)
{
	return(Infantry_Standing_Idle(infantry) ? Infantry_Lift((uint32_t)infantry.ID, Clock()) : 0);
}


int IdleAnim::Infantry_Draw_Glance(InfantryClass const & infantry)
{
	return(static_cast<int>(std::lround(Infantry_Draw_Glance_Turn(infantry))));
}


float IdleAnim::Infantry_Draw_Glance_Turn(InfantryClass const & infantry)
{
	if (!Infantry_Standing_Idle(infantry)) {
		return(0.0f);
	}
	float const turn = Infantry_Glance_Turn(static_cast<uint32_t>(infantry.ID), Clock());
	float const t = std::fabs(turn);
	return(0.65f * turn * t * (3.0f - 2.0f * t));
}
