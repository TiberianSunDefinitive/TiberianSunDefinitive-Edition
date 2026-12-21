#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RocketLogic {

inline constexpr float PI_F = 3.14159265358979323846f;

enum class FlightPhase : uint8_t {
	Paused = 0,
	Tilting = 1,
	VerticalTakeOff = 2,
	GainingAltitude = 3,
	Flight = 4,
	ClosingIn = 5,
	Exploded = 6,
};

struct RocketTypeEntry {
	std::string Name;
	std::string AircraftName;
	int PauseFrames = 0;
	int TiltFrames = 60;
	float PitchInitial = 0.21f;
	float PitchFinal = 0.5f;
	float TurnRate = 0.05f;
	int RaiseRate = 1;
	float Acceleration = 0.4f;
	int Altitude = 768;
	int Damage = 200;
	int EliteDamage = -1;
	int BodyLength = 256;
	bool LazyCurve = true;
	bool CruiseMissile = false;
	float CloseEnoughFactor = 1.0f;
	std::string WarheadName;
	std::string EliteWarheadName;
	std::string TakeoffAnimName;
	std::string TrailAnimName;
	int TrailSpawnDelay = 3;
	int TrailAppearDelay = 2;
	int Inaccuracy = 0;
};

inline bool Equals_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) {
			return(false);
		}
	}
	return(true);
}

inline void Sanitize(RocketTypeEntry & e)
{
	e.PauseFrames = std::max(0, e.PauseFrames);
	e.TiltFrames = std::max(0, e.TiltFrames);
	e.PitchInitial = std::clamp(e.PitchInitial, -1.0f, 1.0f);
	e.PitchFinal = std::clamp(e.PitchFinal, -1.0f, 1.0f);
	e.TurnRate = std::max(0.001f, e.TurnRate);
	e.RaiseRate = std::max(0, e.RaiseRate);
	e.Acceleration = std::max(0.01f, e.Acceleration);
	e.Altitude = std::max(0, e.Altitude);
	e.Damage = std::max(0, e.Damage);
	e.BodyLength = std::max(0, e.BodyLength);
	e.CloseEnoughFactor = std::max(0.0f, e.CloseEnoughFactor);
	e.TrailSpawnDelay = std::max(0, e.TrailSpawnDelay);
	e.TrailAppearDelay = std::max(0, e.TrailAppearDelay);
	e.Inaccuracy = std::max(0, e.Inaccuracy);
}

struct RocketRegistry {
	std::vector<RocketTypeEntry> Entries;

	void Reset(void)
	{
		Entries.clear();
	}

	int Count(void) const
	{
		return(static_cast<int>(Entries.size()));
	}

	int Find_Or_Add(std::string const & name)
	{
		if (name.empty()) {
			return(-1);
		}
		for (std::size_t i = 0; i < Entries.size(); ++i) {
			if (Equals_Ignore_Case(Entries[i].Name, name)) {
				return(static_cast<int>(i));
			}
		}
		RocketTypeEntry entry{};
		entry.Name = name;
		Entries.push_back(entry);
		return(static_cast<int>(Entries.size() - 1));
	}

	// Returns the first RocketType associated with the named aircraft type.
	RocketTypeEntry const * Find_For_Aircraft(char const * aircraft_name) const
	{
		if (aircraft_name == nullptr || aircraft_name[0] == '\0') {
			return(nullptr);
		}
		std::string_view const target(aircraft_name);
		for (RocketTypeEntry const & entry : Entries) {
			if (!entry.AircraftName.empty() && Equals_Ignore_Case(entry.AircraftName, target)) {
				return(&entry);
			}
		}
		return(nullptr);
	}
};

struct ResolvedPayload {
	int Damage = 0;
	bool UseEliteWarhead = false;
};

inline ResolvedPayload Resolve_Payload(RocketTypeEntry const & cfg, bool spawner_is_elite, bool has_elite_warhead)
{
	int const damage = (spawner_is_elite && cfg.EliteDamage >= 0) ? cfg.EliteDamage : std::max(0, cfg.Damage);
	bool const use_elite_wh = spawner_is_elite && has_elite_warhead;
	return(ResolvedPayload{damage, use_elite_wh});
}

struct ScatterOffset {
	int DX = 0;
	int DY = 0;
};

inline ScatterOffset Compute_Inaccuracy_Offset(int inaccuracy, int rand_x, int rand_y)
{
	if (inaccuracy <= 0) {
		return(ScatterOffset{0, 0});
	}
	uint32_t const span = static_cast<uint32_t>(inaccuracy) * 2u + 1u;
	uint32_t const ux = static_cast<uint32_t>(rand_x) % span;
	uint32_t const uy = static_cast<uint32_t>(rand_y) % span;
	return(ScatterOffset{
		static_cast<int>(ux) - inaccuracy,
		static_cast<int>(uy) - inaccuracy,
	});
}

struct LaunchCoordOffset {
	int DX = 0;
	int DY = 0;
	int DZ = 0;
};

// Odd-numbered slots inside Burst>1 receive SecondSpawnOffset; all others use zero offset.
inline constexpr LaunchCoordOffset Compute_Alternating_Spawn_Offset(
	int slot_index,
	int weapon_burst,
	int second_x,
	int second_y,
	int second_z)
{
	if (weapon_burst > 1 && slot_index >= 0 && slot_index < weapon_burst && (slot_index % 2) == 1) {
		return(LaunchCoordOffset{second_x, second_y, second_z});
	}
	return(LaunchCoordOffset{0, 0, 0});
}

inline constexpr bool Can_Launch_Missile_Spawner(bool owner_is_moving, bool is_missile_spawn)
{
	return(!(is_missile_spawn && owner_is_moving));
}

// Negative Y rotation pitches the nose upward to match FlyLocomotionClass.
inline constexpr float Compute_Pitch_Matrix_Radians(float pitch_norm)
{
	float const clamped = std::clamp(pitch_norm, -1.0f, 1.0f);
	return(-clamped * (PI_F * 0.5f));
}

struct TrailCoord {
	int X = 0;
	int Y = 0;
	int Z = 0;
};

inline TrailCoord Compute_Trail_Coord(
	int pos_x,
	int pos_y,
	int pos_z,
	float heading_x,
	float heading_y,
	float pitch_norm,
	int body_length)
{
	float const clamped_pitch = std::clamp(pitch_norm, -1.0f, 1.0f);
	float const p = clamped_pitch * (PI_F * 0.5f);
	float const half_len = static_cast<float>(std::max(0, body_length)) * 0.5f;
	float const h = half_len * std::cos(p);
	float const v = half_len * std::sin(p);
	return(TrailCoord{
		pos_x - static_cast<int>(std::lround(heading_x * h)),
		pos_y - static_cast<int>(std::lround(heading_y * h)),
		pos_z - static_cast<int>(std::lround(v)),
	});
}

struct FlightState {
	FlightPhase Phase = FlightPhase::Paused;
	int PhaseTimer = 0;
	int TrailTimer = 0;
	float Pitch = 0.0f;
	float Speed = 0.0f;
	int PosX = 0;
	int PosY = 0;
	int PosZ = 0;
	int TargetX = 0;
	int TargetY = 0;
	int TargetZ = 0;
	bool SpawnedTakeoffAnim = false;
	bool HasExploded = false;
};

struct StepResult {
	bool SpawnTakeoffAnim = false;
	bool SpawnTrailAnim = false;
	bool ShouldExplode = false;
	int NewX = 0;
	int NewY = 0;
	int NewZ = 0;
	float NewPitch = 0.0f;
	float HeadingX = 1.0f;
	float HeadingY = 0.0f;
};

inline void Init_Flight(
	FlightState & st,
	RocketTypeEntry const & cfg,
	int start_x,
	int start_y,
	int start_z,
	int target_x,
	int target_y,
	int target_z)
{
	st.Phase = FlightPhase::Paused;
	st.PhaseTimer = std::max(0, cfg.PauseFrames);
	st.TrailTimer = 0;
	st.Pitch = std::clamp(cfg.PitchInitial, -1.0f, 1.0f);
	st.Speed = 0.0f;
	st.PosX = start_x;
	st.PosY = start_y;
	st.PosZ = start_z;
	st.TargetX = target_x;
	st.TargetY = target_y;
	st.TargetZ = target_z;
	st.SpawnedTakeoffAnim = false;
	st.HasExploded = false;
}

inline StepResult Step_Flight(FlightState & st, RocketTypeEntry const & cfg, int max_speed, int ground_z_here)
{
	StepResult res{};
	if (st.HasExploded || st.Phase == FlightPhase::Exploded) {
		res.NewX = st.PosX;
		res.NewY = st.PosY;
		res.NewZ = st.PosZ;
		res.NewPitch = st.Pitch;
		return(res);
	}

	float const dx = static_cast<float>(st.TargetX - st.PosX);
	float const dy = static_cast<float>(st.TargetY - st.PosY);
	float const horiz_dist = std::hypot(dx, dy);
	float const hx = (horiz_dist >= 1e-3f) ? (dx / horiz_dist) : 1.0f;
	float const hy = (horiz_dist >= 1e-3f) ? (dy / horiz_dist) : 0.0f;
	float const vmax = std::max(1.0f, static_cast<float>(max_speed));
	float const accel = std::max(0.01f, cfg.Acceleration);
	float const turn = std::max(0.001f, cfg.TurnRate);

	auto tick_trail = [&]() {
		if (st.TrailTimer <= 0) {
			res.SpawnTrailAnim = true;
			st.TrailTimer = std::max(0, cfg.TrailSpawnDelay);
		} else {
			--st.TrailTimer;
		}
	};

	auto begin_takeoff = [&]() {
		st.Pitch = std::clamp(cfg.PitchFinal, -1.0f, 1.0f);
		if (!st.SpawnedTakeoffAnim) {
			st.SpawnedTakeoffAnim = true;
			res.SpawnTakeoffAnim = true;
		}
		st.Phase = cfg.CruiseMissile ? FlightPhase::VerticalTakeOff : FlightPhase::GainingAltitude;
		st.PhaseTimer = 0;
	};

	FlightPhase const phase_before = st.Phase;
	switch (st.Phase) {
		case FlightPhase::Paused:
			if (st.PhaseTimer > 0) {
				--st.PhaseTimer;
			}
			if (st.PhaseTimer <= 0) {
				if (cfg.TiltFrames > 0) {
					st.Phase = FlightPhase::Tilting;
					st.PhaseTimer = cfg.TiltFrames;
				} else {
					begin_takeoff();
				}
			}
			break;

		case FlightPhase::Tilting: {
			if (cfg.CruiseMissile && cfg.RaiseRate > 0) {
				st.PosZ += cfg.RaiseRate;
			}
			if (st.PhaseTimer > 0) {
				--st.PhaseTimer;
			}
			int const total_tilt = std::max(1, cfg.TiltFrames);
			float const t = 1.0f - (static_cast<float>(std::max(0, st.PhaseTimer)) / static_cast<float>(total_tilt));
			float const p0 = std::clamp(cfg.PitchInitial, -1.0f, 1.0f);
			float const p1 = std::clamp(cfg.PitchFinal, -1.0f, 1.0f);
			st.Pitch = p0 + (p1 - p0) * std::clamp(t, 0.0f, 1.0f);
			if (st.PhaseTimer <= 0) {
				begin_takeoff();
			}
			break;
		}

		case FlightPhase::VerticalTakeOff: {
			st.Speed = std::min(vmax, st.Speed + accel);
			int const climb = std::max(std::max(1, cfg.RaiseRate), static_cast<int>(std::lround(st.Speed)));
			st.PosZ += climb;
			st.Pitch = 1.0f;
			tick_trail();
			if (st.PosZ >= ground_z_here + std::max(0, cfg.Altitude)
				|| horiz_dist <= std::max(64.0f, static_cast<float>(cfg.BodyLength))) {
				st.Phase = FlightPhase::Flight;
			}
			break;
		}

		case FlightPhase::GainingAltitude: {
			st.Speed = std::min(vmax, st.Speed + accel);
			float const rad = std::clamp(st.Pitch, -1.0f, 1.0f) * (PI_F * 0.5f);
			float const step_h = st.Speed * std::cos(rad);
			float const step_v = st.Speed * std::sin(rad);
			st.PosX += static_cast<int>(std::lround(hx * step_h));
			st.PosY += static_cast<int>(std::lround(hy * step_h));
			st.PosZ += static_cast<int>(std::lround(step_v));
			tick_trail();
			if (st.PosZ >= ground_z_here + std::max(0, cfg.Altitude)
				|| horiz_dist <= std::max(128.0f, static_cast<float>(cfg.BodyLength))) {
				st.Phase = FlightPhase::Flight;
			}
			break;
		}

		case FlightPhase::Flight: {
			st.Speed = std::min(vmax, st.Speed + accel);
			tick_trail();
			float const direct_pitch = std::atan2(static_cast<float>(st.TargetZ - st.PosZ), std::max(1.0f, horiz_dist)) / (PI_F * 0.5f);
			if (cfg.LazyCurve) {
				float const diff = direct_pitch - st.Pitch;
				st.Pitch += std::clamp(diff, -turn, turn);
			} else {
				float const diff = 0.0f - st.Pitch;
				st.Pitch += std::clamp(diff, -turn, turn);
			}
			st.Pitch = std::clamp(st.Pitch, -1.0f, 1.0f);
			float const rad = st.Pitch * (PI_F * 0.5f);
			float const step_h = st.Speed * std::cos(rad);
			float const step_v = st.Speed * std::sin(rad);
			st.PosX += static_cast<int>(std::lround(hx * step_h));
			st.PosY += static_cast<int>(std::lround(hy * step_h));
			st.PosZ += static_cast<int>(std::lround(step_v));

			if (cfg.LazyCurve) {
				if (st.Pitch <= 0.0f || horiz_dist <= std::max(192.0f, st.Speed * 4.0f)) {
					st.Phase = FlightPhase::ClosingIn;
				}
			} else {
				float const vert_above = std::max(1.0f, static_cast<float>(st.PosZ - st.TargetZ));
				if (horiz_dist <= vert_above * std::max(0.0f, cfg.CloseEnoughFactor)
					|| horiz_dist <= std::max(128.0f, st.Speed * 2.0f)) {
					st.Phase = FlightPhase::ClosingIn;
				}
			}
			break;
		}

		case FlightPhase::ClosingIn: {
			st.Speed = std::min(vmax, st.Speed + accel);
			tick_trail();
			float const tx = static_cast<float>(st.TargetX - st.PosX);
			float const ty = static_cast<float>(st.TargetY - st.PosY);
			float const tz = static_cast<float>(st.TargetZ - st.PosZ);
			float const dist3d = std::sqrt(tx * tx + ty * ty + tz * tz);
			st.Pitch = std::clamp(std::atan2(tz, std::max(1.0f, horiz_dist)) / (PI_F * 0.5f), -1.0f, 1.0f);
			float const hit_radius = std::max(64.0f, st.Speed + 16.0f);
			if (dist3d <= hit_radius) {
				st.PosX = st.TargetX;
				st.PosY = st.TargetY;
				st.PosZ = st.TargetZ;
				st.Phase = FlightPhase::Exploded;
				st.HasExploded = true;
				res.ShouldExplode = true;
			} else {
				float const inv = 1.0f / dist3d;
				st.PosX += static_cast<int>(std::lround(tx * inv * st.Speed));
				st.PosY += static_cast<int>(std::lround(ty * inv * st.Speed));
				st.PosZ += static_cast<int>(std::lround(tz * inv * st.Speed));
			}
			break;
		}

		default:
			break;
	}

	if (!st.HasExploded
		&& (phase_before == FlightPhase::GainingAltitude
			|| phase_before == FlightPhase::Flight
			|| phase_before == FlightPhase::ClosingIn)) {
		float const tx = static_cast<float>(st.TargetX - st.PosX);
		float const ty = static_cast<float>(st.TargetY - st.PosY);
		float const tz = static_cast<float>(st.TargetZ - st.PosZ);
		float const dist3d = std::sqrt(tx * tx + ty * ty + tz * tz);
		float const hit_radius = std::max(64.0f, st.Speed + 16.0f);
		if (dist3d <= hit_radius) {
			st.PosX = st.TargetX;
			st.PosY = st.TargetY;
			st.PosZ = st.TargetZ;
			st.Phase = FlightPhase::Exploded;
			st.HasExploded = true;
			res.ShouldExplode = true;
		} else if ((st.Phase == FlightPhase::ClosingIn || (st.Phase == FlightPhase::Flight && st.Pitch < 0.0f))
			&& st.PosZ <= ground_z_here) {
			st.PosZ = std::max(ground_z_here, st.PosZ);
			st.Phase = FlightPhase::Exploded;
			st.HasExploded = true;
			res.ShouldExplode = true;
		}
	}

	res.NewX = st.PosX;
	res.NewY = st.PosY;
	res.NewZ = st.PosZ;
	res.NewPitch = st.Pitch;
	res.HeadingX = hx;
	res.HeadingY = hy;
	return(res);
}

template<typename MissilePtr, typename TargetPtr>
struct KamikazeTable {
	struct Entry {
		MissilePtr Missile = nullptr;
		TargetPtr Target = nullptr;
		int TargetX = 0;
		int TargetY = 0;
		int TargetZ = 0;
	};

	std::vector<Entry> Entries;

	void Add(MissilePtr missile, TargetPtr target, int x, int y, int z)
	{
		if (missile == nullptr) {
			return;
		}
		for (Entry & entry : Entries) {
			if (entry.Missile == missile) {
				entry.Target = target;
				entry.TargetX = x;
				entry.TargetY = y;
				entry.TargetZ = z;
				return;
			}
		}
		Entries.push_back(Entry{missile, target, x, y, z});
	}

	bool Remove_Missile(MissilePtr missile)
	{
		for (std::size_t i = 0; i < Entries.size(); ++i) {
			if (Entries[i].Missile == missile) {
				Entries.erase(Entries.begin() + static_cast<std::ptrdiff_t>(i));
				return(true);
			}
		}
		return(false);
	}

	// Clears the detached target pointer while preserving the last valid coordinate.
	void On_Target_Detached(TargetPtr target)
	{
		if (target == nullptr) {
			return;
		}
		for (Entry & entry : Entries) {
			if (entry.Target == target) {
				entry.Target = nullptr;
			}
		}
	}

	void Clear(void)
	{
		Entries.clear();
	}

	bool Empty(void) const
	{
		return(Entries.empty());
	}

	int Count(void) const
	{
		return(static_cast<int>(Entries.size()));
	}
};

}
