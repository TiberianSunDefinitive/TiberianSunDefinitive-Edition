// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>

class Coord;

namespace VfxDemo {

constexpr int CAPACITY = 32;
constexpr int LIGHTS = 8;
constexpr int MARK_LIFE = 12;
constexpr float SCALE = 1.5f;

struct Sample {
	float X, Y, Age, Size;
};

constexpr int MAX_TRACES = 128;
struct Trace { Sample Path; float Age, Kind; };

struct Presentation {
	int Biome;
	bool Cover;
	float Time, Flash, OriginX, OriginY;
	int Count, TraceCount, Mask;
	Sample Strike;
	float Palette[4][4];
	float Radius[CAPACITY], Pressure[CAPACITY];
	Trace Traces[MAX_TRACES];
	Sample Hits[CAPACITY];
	float Seeds[CAPACITY];
	int Materials[CAPACITY];
};

extern Presentation Picture;
extern bool WeatherStudy;
extern bool Plume;
extern int FilmSamples;
extern float FilmBehind;
void Film_Sample(int sample);
Coord Gas_Previous(int id, Coord const & current);
int Gas_Age(int id);
struct GasSpill {
	float Front, Tail, Speed;
};
bool Gas_Spill(int id, float alpha, GasSpill & spill);
void Reset_Cover();
bool Begin_Cover(int width, int height, float const * proj, uint16_t & view, uint16_t & depth);
struct GroundPoint { float X, Y, U, V, Depth; };
extern std::vector<GroundPoint> Wave[CAPACITY];
void Trail(Coord const & from, Coord const & to, int kind);
void Impact(Coord const & where, int strength);

namespace ChemFluid {
	constexpr int NX = 64;
	constexpr int NY = 64;
	constexpr int NZ = 24;
	constexpr int TILES_X = 6;
	constexpr int TILES_Y = 4;
	constexpr int DOM_W = NX * TILES_X;            // 384
	constexpr int DOM_H = NY * TILES_Y;            // 256
	constexpr int MAX_DOMAINS = 2;
	constexpr int ATLAS_W = DOM_W * MAX_DOMAINS;   // 768
	constexpr int ATLAS_H = DOM_H;                 // 256
	constexpr int MAX_SOURCES = 16;
	constexpr int STEPS_PER_SEC = 30;
	constexpr int MAX_STEPS_FRAME = 2;
	constexpr int VIEWS_PER_STEP = 16;
	constexpr int TOTAL_VIEWS = MAX_STEPS_FRAME * VIEWS_PER_STEP; // 32
	constexpr float CELL_LEP = 256.0f;
	constexpr float LEVEL_LEP = 104.0f;
	constexpr float VOX_XY_LEP = 128.0f;           // 0.5 cell/vox -> 32x32 cells
	constexpr float VOX_Z_LEP = 52.0f;             // 0.5 level/vox -> 12 levels
	constexpr float Z_PX_PER_LEP = 12.0f / 104.0f; // 0.115384615f
	constexpr float ISO_TILE_W = 48.0f;
	constexpr float ISO_TILE_H = 24.0f;
	constexpr float BRIDGE_LEP = 416.0f;

	inline void Atlas_Slice_Origin(int slot, int iz, int & ox, int & oy) {
		int cz = (iz < 0) ? 0 : (iz >= NZ ? NZ - 1 : iz);
		ox = slot * DOM_W + (cz % TILES_X) * NX;
		oy = (cz / TILES_X) * NY;
	}
	inline void Clamp_Sample_XY(float vx, float vy, float & cx, float & cy) {
		cx = (vx < 0.5f) ? 0.5f : (vx > float(NX) - 0.5f ? float(NX) - 0.5f : vx);
		cy = (vy < 0.5f) ? 0.5f : (vy > float(NY) - 0.5f ? float(NY) - 0.5f : vy);
	}
	inline void Iso_Project(float wx_lep, float wy_lep, float wz_lep, float & px_abs, float & py_abs) {
		px_abs = (wx_lep - wy_lep) * (ISO_TILE_W * 0.5f / CELL_LEP);
		py_abs = (wx_lep + wy_lep) * (ISO_TILE_H * 0.5f / CELL_LEP) - wz_lep * Z_PX_PER_LEP;
	}
	inline void Iso_Ray_World_XY(float px_abs, float py_abs, float wz_lep, float & wx_lep, float & wy_lep) {
		float const py_z0 = py_abs + wz_lep * Z_PX_PER_LEP;
		float const a = px_abs / ISO_TILE_W;
		float const b = py_z0 / ISO_TILE_H;
		wx_lep = (a + b) * CELL_LEP;
		wy_lep = (b - a) * CELL_LEP;
	}
	inline float Depth_Key(float wy_view, float wz_lep) {
		return 32768.0f - (wy_view + wz_lep * Z_PX_PER_LEP);
	}
	inline bool Cluster_Span_Fits(int min_cx, int min_cy, int max_cx, int max_cy, int max_span = 28) {
		return (max_cx - min_cx) < max_span && (max_cy - min_cy) < max_span;
	}
	inline void Vox_Normal_Encode(float nx, float ny, float nz, uint8_t & g, uint8_t & b, uint8_t & a) {
		auto enc = [](float v) -> uint8_t {
			float c = (v < -1.0f) ? -1.0f : (v > 1.0f ? 1.0f : v);
			int q = int((0.5f + 0.5f * c) * 255.0f + 0.5f);
			return uint8_t((q < 0) ? 0 : (q > 255 ? 255 : q));
		};
		g = enc(nx); b = enc(ny); a = enc(nz);
	}
	inline float Climb_Step(float current_z, float target_z, float max_step_lep) {
		float d = target_z - current_z;
		if (d <= 0.0f) return target_z;
		float step = d * 0.24f;
		if (step > max_step_lep) step = max_step_lep;
		if (step < 6.0f) step = d;
		return (current_z + step > target_z) ? target_z : current_z + step;
	}
}

struct ChemSource {
	float Vx, Vy, Vz;
	float VelX, VelY, VelZ;
	float AgeSec;
	float LifeLeft;
	float Heat;
	float Updraft;
	float Seed;
	float Strength;
	bool Active;
	bool DirectRelease;
};

struct ChemDomain {
	bool Active;
	int OriginCellX, OriginCellY, OriginLevelZ;
	int ShiftVx, ShiftVy, ShiftVz;
	uint32_t SolidVersion;
	std::vector<uint8_t> SolidRGBA; // DOM_W * DOM_H * 4
	int SourceCount;
	ChemSource Sources[ChemFluid::MAX_SOURCES];
	float MinVx, MinVy, MinVz, MaxVx, MaxVy, MaxVz;
	bool ResetFluid;
};

struct ChemFrame {
	bool Enabled;
	double GameSeconds;
	float TacPixelX, TacPixelY;
	float WorldW, WorldH;
	float WindX, WindY, WindSpeed, WindStorm;
	float SunX, SunY, SunZ; // unit vector in voxel space (x east, y south, z up)
	float NightDarkness;
	float ShadeR, ShadeG, ShadeB;
	float BaseR, BaseG, BaseB;
	int ActiveDomains;
	ChemDomain Domains[ChemFluid::MAX_DOMAINS];
};

extern bool FluidSim;
extern bool RainSim;
void Capture_Gas();
void Clear_Gas();
void Prepare_Chem_Frame();
ChemFrame & Get_Chem_Frame();
void Set_Chem_Look(float sun_x, float sun_y, float sun_z, float shade_r, float shade_g, float shade_b, float base_r, float base_g, float base_b, float night_dark);
bool Gas_In_Fluid(int id);

namespace RainPhysics {
	constexpr int LIGHT_GRID_W = 64;
	constexpr int LIGHT_GRID_H = 36;
	constexpr int MAX_LIGHTS = 64;
	constexpr int MAX_IMPULSES = 16;
	constexpr int MAX_SHEET_IMPULSES = 8;
	constexpr float SHUTTER_SEC = 0.025f;
	constexpr int MAX_RAIN_VERTS = 131072; // 32,768 quads max (chunked <= 4096 quads/submit)

	inline float Terminal_Speed_Mps(float diameter_mm) {
		float const d = std::clamp(diameter_mm, 0.2f, 6.0f);
		return std::clamp(9.65f - 10.3f * std::exp(-0.6f * d), 1.2f, 9.2f);
	}
	inline float Relax_Tau_Sec(float diameter_mm) {
		float const d = std::clamp(diameter_mm, 0.35f, 4.5f);
		float const u = (d - 0.35f) / (4.5f - 0.35f);
		return std::clamp(0.045f + 0.575f * u * u, 0.04f, 0.65f);
	}
	inline float Log_Shear(float height_lep) {
		float const h = std::max(0.0f, height_lep);
		return std::clamp(0.58f + 0.42f * std::log1p(h / 180.0f) / std::log1p(1200.0f / 180.0f), 0.56f, 1.18f);
	}
	inline void Gust_Field(float wx_lep, float wy_lep, float drift_along, float drift_across,
		float wind_e, float wind_n, float time_s, float storm_k, uint32_t seed,
		float & out_speed_mul, float & out_veer_rad, float & out_curtain_k)
	{
		float const dxl = wind_e;
		float const dyl = -wind_n;
		float const along = wx_lep * dxl + wy_lep * dyl - drift_along;
		float const across = -wx_lep * dyl + wy_lep * dxl - drift_across;
		float const s0 = float(seed & 1023u) * 0.006135923f;
		float const s1 = float((seed >> 10) & 1023u) * 0.006135923f;
		float const s2 = float((seed >> 20) & 1023u) * 0.006135923f;
		float const p1 = along * 0.0026f + across * 0.0005f + time_s * 0.28f + s0;
		float const p2 = across * 0.0052f - along * 0.0011f + time_s * 0.19f + s1;
		float const p3 = along * 0.0068f + across * 0.0085f + time_s * 0.65f + s2;
		float const w1 = 0.5f + 0.5f * std::sin(p1);
		float const w2 = 0.5f + 0.5f * std::sin(p2 + 0.6f * std::sin(p1 * 0.7f));
		float const w3 = 0.5f + 0.5f * std::sin(p3);
		float const g = std::clamp(0.50f * w1 + 0.32f * w2 + 0.18f * w3, 0.0f, 1.0f);
		float const gust01 = g * g * (3.0f - 2.0f * g);
		float const sk = std::clamp(storm_k, 0.0f, 1.0f);
		out_speed_mul = 0.72f + (0.68f + 0.16f * sk) * gust01;
		out_veer_rad = (0.14f + 0.18f * sk) * (std::sin(p2) * 0.65f + std::sin(p3) * 0.35f);
		out_curtain_k = 0.42f + 0.93f * gust01;
	}
	inline float Rain_Shadow_Factor(float height_diff_lep, float dist_lep, float slant_ratio) {
		if (height_diff_lep <= 24.0f || dist_lep <= 0.0f) return 1.0f;
		float const reach = height_diff_lep * std::max(slant_ratio, 0.05f);
		if (dist_lep >= reach) return 1.0f;
		float const edge = std::clamp((reach - dist_lep) / std::max(reach * 0.35f, 96.0f), 0.0f, 1.0f);
		return 1.0f - 0.82f * edge * edge * (3.0f - 2.0f * edge);
	}
	inline void Shutter_Streak(float vx_px, float vy_px, float shutter_s, float min_len, float max_len,
		float & out_len, float & out_energy_gain)
	{
		float const spd = std::hypot(vx_px, vy_px);
		float const raw = spd * std::max(shutter_s, 0.001f);
		out_len = std::clamp(raw, min_len, max_len);
		constexpr float REF_LEN = 18.0f;
		out_energy_gain = std::clamp(std::pow(REF_LEN / std::max(out_len, 4.0f), 0.42f), 0.48f, 1.45f);
	}
	inline void Blast_Impulse_At(float dx_lep, float dy_lep, float dz_lep, float age_s, float radius_lep, float strength,
		float & out_vx, float & out_vy, float & out_vz)
	{
		out_vx = out_vy = out_vz = 0.0f;
		if (age_s < 0.0f || radius_lep <= 1.0f || strength <= 0.0f) return;
		float const dist = std::sqrt(dx_lep * dx_lep + dy_lep * dy_lep + dz_lep * dz_lep * 0.5f);
		float const front = radius_lep * (1.0f - std::exp(-age_s * 5.2f));
		float const band = std::max(radius_lep * 0.36f, 160.0f);
		float const d = (dist - front) / band;
		float const shell = std::exp(-d * d) * std::exp(-age_s * 1.9f);
		if (shell <= 0.01f || dist < 1.0f) return;
		float const push = strength * shell;
		float const inv = 1.0f / dist;
		out_vx = dx_lep * inv * push;
		out_vy = dy_lep * inv * push;
		out_vz = (0.35f + 0.45f * std::max(0.0f, dz_lep * inv)) * push;
	}
}

struct RainLight {
	float WX, WY, WZ, Reach;
	float R, G, B;
	bool Flash;
};

struct RainImpulse {
	float WX, WY, WZ;
	float Age, MaxAge, Radius, Strength;
	bool Swirl;
};

struct RainVert {
	float X, Y, U, V;
	float K0, K1, K2, K3;
	float R, G, B, A;
};

struct RainFrame {
	bool Enabled;
	double GameSeconds;
	float Precip;
	float WindE, WindN, WindSpeed, WindStorm;
	float DriftAlong, DriftAcross;
	uint32_t Seed;
	float BaseR, BaseG, BaseB, NightDark;
	float SheetAlphaMax, UnitProtect;
	float FlashX, FlashY, FlashEnv, FlashRadius;
	float FlashR, FlashG, FlashB;
	float TacPixelX, TacPixelY, WorldW, WorldH, DepthBias;
	float ZPixPerLep;
	int OccSide;
	bool OccReady;
	bool FlipOrigin;
	int ImpulseCount;
	float ImpPos[RainPhysics::MAX_SHEET_IMPULSES][4];
	std::vector<float> LightGrid; // LIGHT_GRID_W * LIGHT_GRID_H * 4
	bool LightGridDirty;
	std::vector<RainVert> AlphaVerts;
	std::vector<RainVert> AddVerts;
};

void Clear_Rain();
void Begin_Rain_Lights();
void Record_Rain_Light(float wx, float wy, float wz, float reach, float r, float g, float b, bool flash);
void Record_Rain_Impulse(Coord const & where, int strength, bool swirl = false);
void Prepare_Rain_Frame(double game_s, float precip, float wind_e, float wind_n, float wind_speed, float wind_storm,
	float drift_along, float drift_across, uint32_t seed,
	float base_r, float base_g, float base_b, float night_dark,
	float flash_x, float flash_y, float flash_env, float flash_radius,
	float flash_r, float flash_g, float flash_b,
	float tac_px, float tac_py, float world_w, float world_h, float depth_bias, float zpix,
	int occ_side, bool occ_ready);
int Get_Rain_Impulses(RainImpulse const * & out_impulses);
RainFrame & Get_Rain_Frame();
std::vector<RainVert> & Rain_Alpha_Verts();
std::vector<RainVert> & Rain_Add_Verts();

enum WaterImpactRegime : uint8_t {
	WATER_IMP_SMALL_ARMS = 0, // MG bullets, rifle rounds, light shrapnel: oblique whip-jet, micro-beads, capillary rings
	WATER_IMP_ORDNANCE   = 1, // Rockets, tank shells, mortars: tilted Edgerton crown + Worthington spire + dispersive train
	WATER_IMP_HEAVY      = 2, // Heavy artillery, large warheads, superweapons: radial blast skirt + towering aerated column
	WATER_IMP_BLUFF      = 3, // Bridge slabs, debris, ragdoll infantry, sinking units, ice-break: thick collar + rebound boil
};

namespace WaterPhysics {
	constexpr int MAX_CASCADES = 32;
	constexpr int MAX_WATER_LIGHTS = 12;
	constexpr int MAX_WATER_IMPACTS = 48;
	constexpr int MAX_SHADER_IMPACTS = 16;
	constexpr int MAX_WATER_VERTS = 65536;
	constexpr int SIM_N = 256;
	constexpr float SIM_TEXELS_PER_CELL = 4.0f;
	constexpr int SIM_VIEWS = 7;
	constexpr float F0_WATER = 0.02f;
	constexpr float GRAVITY_LEP_S2 = 980.0f;
	constexpr float MAX_GERSTNER_STEEPNESS = 0.78f;

	inline void Ground_To_Cell_Flow(float gx, float gy, float & out_cx, float & out_cy) {
		float const x = std::isfinite(gx) ? gx : 0.0f;
		float const y = std::isfinite(gy) ? gy : 0.0f;
		out_cx = (x + y) * 0.70710678f;
		out_cy = (y - x) * 0.70710678f;
	}

	inline void Cell_To_Ground_Flow(float cx, float cy, float & out_gx, float & out_gy) {
		float const x = std::isfinite(cx) ? cx : 0.0f;
		float const y = std::isfinite(cy) ? cy : 0.0f;
		out_gx = (x - y) * 0.70710678f;
		out_gy = (x + y) * 0.70710678f;
	}

	inline float Dispersion_Omega(float k, float depth_cells) {
		float const kk = std::isfinite(k) ? std::max(k, 1.0e-5f) : 1.0e-5f;
		float const dc = std::isfinite(depth_cells) ? std::max(depth_cells, 0.05f) : 0.05f;
		float const d = dc * 28.0f;
		return std::sqrt(std::max(1.0e-5f, 9.81f * kk * std::tanh(kk * d)));
	}

	inline void Shoal_Factors(float depth_cells, float & out_k_mul, float & out_amp_mul) {
		auto smoothstep = [](float e0, float e1, float x) -> float {
			float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		};
		float const d = std::isfinite(depth_cells) ? std::max(depth_cells, 0.0f) : 0.0f;
		// Wavelength compresses in shallows (up to 1.45x as d -> 0.15) and relaxes to 1.0x for d >= 2.0.
		out_k_mul = 1.45f - 0.45f * smoothstep(0.15f, 2.0f, d);
		// Crests steepen toward d ~ 0.35 (peak 1.32x) then damp smoothly to 0.15x at shoreline d = 0.0.
		if (d < 0.35f) {
			out_amp_mul = 0.15f + (1.32f - 0.15f) * smoothstep(0.0f, 0.35f, d);
		} else {
			out_amp_mul = 1.32f - (1.32f - 1.0f) * smoothstep(0.35f, 2.0f, d);
		}
	}

	inline float Fetch_Amplitude(float body_class, float wind01, float sea_state) {
		float const bc = std::isfinite(body_class) ? std::clamp(body_class, 0.0f, 1.0f) : 0.0f;
		float const w = std::isfinite(wind01) ? std::clamp(wind01, 0.0f, 1.0f) : 0.0f;
		float const ss = std::isfinite(sea_state) ? std::clamp(sea_state, 0.0f, 1.5f) : 0.0f;
		float const fetch = 0.18f + 0.82f * bc;
		float const drive = 0.32f + 0.34f * w + 0.34f * ss;
		return std::clamp(0.30f + 1.35f * fetch * drive, 0.30f, 1.65f);
	}

	inline float Fetch_Chop(float body_class, float wind01, float sea_state) {
		float const bc = std::isfinite(body_class) ? std::clamp(body_class, 0.0f, 1.0f) : 0.0f;
		float const w = std::isfinite(wind01) ? std::clamp(wind01, 0.0f, 1.0f) : 0.0f;
		float const ss = std::isfinite(sea_state) ? std::clamp(sea_state, 0.0f, 1.5f) : 0.0f;
		float const fetch = 0.28f + 0.72f * bc;
		float const drive = 0.35f + 0.35f * w + 0.30f * ss;
		return std::clamp(0.25f + 0.75f * fetch * drive, 0.25f, 1.0f);
	}

	inline void Gerstner_Sample(float gx, float gy, float time_s, float wind_x, float wind_y,
		float depth_cells, float fetch_amp, float sea_state,
		float & out_eta, float & out_dx, float & out_dy, float & out_jacobian)
	{
		// Shared 6-band directional trochoidal spectrum (matches GLSL conceptually).
		static constexpr float ANGLE[6]       = { 0.00f, 0.31f, -0.44f, 0.78f, -0.92f, 1.35f };
		static constexpr float K0[6]          = { 0.42f, 0.67f,  1.03f, 1.58f,  2.41f, 3.65f };
		static constexpr float A0[6]          = { 0.40f, 0.24f,  0.16f, 0.10f,  0.06f, 0.04f };
		static constexpr float STEEP_SHARE[6] = { 0.30f, 0.22f,  0.17f, 0.13f,  0.10f, 0.08f };
		static constexpr float PHASE0[6]      = { 0.00f, 1.70f,  3.10f, 4.60f,  2.30f, 5.20f };

		float const x = std::isfinite(gx) ? gx : 0.0f;
		float const y = std::isfinite(gy) ? gy : 0.0f;
		float const t = std::isfinite(time_s) ? time_s : 0.0f;
		float wx = std::isfinite(wind_x) ? wind_x : 0.0f;
		float wy = std::isfinite(wind_y) ? wind_y : 0.0f;
		float const wlen = std::hypot(wx, wy);
		if (wlen < 1.0e-4f) {
			wx = 0.70710678f;
			wy = 0.70710678f;
		} else {
			wx /= wlen;
			wy /= wlen;
		}

		float k_mul = 1.0f;
		float amp_mul = 1.0f;
		Shoal_Factors(depth_cells, k_mul, amp_mul);

		float const famp = std::isfinite(fetch_amp) ? std::clamp(fetch_amp, 0.0f, 2.0f) : 0.30f;
		float const ss = std::isfinite(sea_state) ? std::clamp(sea_state, 0.0f, 1.5f) : 0.0f;
		float const sea01 = std::min(ss, 1.0f);
		float const sea_amp = 0.55f + 0.45f * sea01 + 0.20f * std::max(ss - 1.0f, 0.0f);
		float const base_amp = 0.24f * famp * sea_amp * amp_mul;
		float const steep_target = std::min(MAX_GERSTNER_STEEPNESS,
			(0.36f + 0.36f * sea01) * std::clamp(famp, 0.25f, 1.35f) * amp_mul);

		float steep[6] = {};
		float steep_sum = 0.0f;
		for (int i = 0; i < 6; ++i) {
			steep[i] = steep_target * STEEP_SHARE[i];
			steep_sum += steep[i];
		}
		if (steep_sum > MAX_GERSTNER_STEEPNESS && steep_sum > 1.0e-5f) {
			float const cap_scale = MAX_GERSTNER_STEEPNESS / steep_sum;
			for (int i = 0; i < 6; ++i) {
				steep[i] *= cap_scale;
			}
		}

		float eta = 0.0f;
		float dx = 0.0f;
		float dy = 0.0f;
		float jxx = 1.0f;
		float jyy = 1.0f;
		float jxy = 0.0f;
		for (int i = 0; i < 6; ++i) {
			float const ca = std::cos(ANGLE[i]);
			float const sa = std::sin(ANGLE[i]);
			float const dir_x = wx * ca - wy * sa;
			float const dir_y = wx * sa + wy * ca;
			float const k = K0[i] * k_mul;
			// Constant deep-water reference frequency per band so phase never shears over bathymetry.
			float const omega = Dispersion_Omega(K0[i], 2.0f);
			float const amp = base_amp * A0[i];
			float const qa = (k > 1.0e-5f) ? (steep[i] / k) : 0.0f;
			float const theta = k * (dir_x * x + dir_y * y) - omega * t + PHASE0[i];
			float const s = std::sin(theta);
			float const c = std::cos(theta);
			eta += amp * s;
			dx += qa * dir_x * c;
			dy += qa * dir_y * c;
			float const dsk = steep[i] * s;
			jxx -= dsk * dir_x * dir_x;
			jyy -= dsk * dir_y * dir_y;
			jxy -= dsk * dir_x * dir_y;
		}
		out_eta = eta;
		out_dx = dx;
		out_dy = dy;
		out_jacobian = jxx * jyy - jxy * jxy;
	}

	inline void Beer_Lambert(float depth_cells, float turbidity, float & out_tr, float & out_tg, float & out_tb) {
		float const d = std::isfinite(depth_cells) ? std::max(depth_cells, 0.0f) : 0.0f;
		float const t = std::isfinite(turbidity) ? std::max(turbidity, 0.0f) : 0.0f;
		float const dt = d * (1.0f + t);
		out_tr = std::exp(-1.35f * dt);
		out_tg = std::exp(-0.52f * dt);
		out_tb = std::exp(-0.28f * dt);
	}

	inline float Schlick_Fresnel(float ndotv) {
		float const n = std::isfinite(ndotv) ? std::clamp(ndotv, 0.0f, 1.0f) : 0.0f;
		float const c = 1.0f - n;
		float const c2 = c * c;
		return F0_WATER + (1.0f - F0_WATER) * (c2 * c2 * c);
	}

	inline float Waterfall_Velocity(float s01, float drop_lep, float v0) {
		float const s = std::isfinite(s01) ? std::clamp(s01, 0.0f, 1.0f) : 0.0f;
		float const h = std::isfinite(drop_lep) ? std::max(drop_lep, 0.0f) : 0.0f;
		float const u0 = std::isfinite(v0) ? v0 : 0.0f;
		return std::sqrt(u0 * u0 + 2.0f * GRAVITY_LEP_S2 * s * h);
	}

	inline float Froude_Rapids(float flow_speed, float half_width_cells, float wet01, bool is_wslope) {
		float const spd = std::isfinite(flow_speed) ? std::max(flow_speed, 0.0f) : 0.0f;
		float const hw = std::isfinite(half_width_cells) ? std::max(half_width_cells, 0.25f) : 2.5f;
		float const wet = std::isfinite(wet01) ? std::clamp(wet01, 0.0f, 1.0f) : 0.0f;
		float const venturi = (hw <= 2.5f) ? (1.0f + 0.55f * (1.0f - std::clamp((hw - 0.5f) / 2.0f, 0.0f, 1.0f))) : 1.0f;
		float const depth_proxy = std::clamp(0.35f + 0.18f * hw, 0.35f, 1.40f);
		float const fr = (spd * venturi) / std::sqrt(9.81f * depth_proxy);
		float const runoff = 1.0f + 0.35f * wet;
		float const raw = std::clamp(fr * 0.65f * runoff, 0.0f, 1.0f);
		return is_wslope ? std::max(raw, 0.85f) : raw;
	}

	inline float Light_Pillar_Weight(float dx_px, float dy_px, float nx, float ny, float reach_px) {
		if (!std::isfinite(dx_px) || !std::isfinite(dy_px) || !std::isfinite(reach_px) || reach_px <= 1.0e-3f) {
			return 0.0f;
		}
		float const wnx = std::isfinite(nx) ? std::clamp(nx, -1.0f, 1.0f) : 0.0f;
		float const wny = std::isfinite(ny) ? std::clamp(ny, -1.0f, 1.0f) : 0.0f;
		float const r = reach_px;
		float const ay = dy_px / r;
		float v_fall = 0.0f;
		if (dy_px >= 0.0f) {
			float const t = std::clamp(ay, 0.0f, 1.6f);
			v_fall = std::exp(-t * t * 1.45f) * std::clamp(1.0f - std::max(0.0f, ay - 0.85f) / 0.75f, 0.0f, 1.0f);
		} else {
			float const t = (-dy_px) / std::max(r * 0.22f, 1.0e-3f);
			v_fall = std::exp(-t * t * 3.2f);
		}
		if (v_fall <= 1.0e-5f) return 0.0f;
		float const spread = std::max(0.0f, std::min(ay, 1.5f));
		float const half_w = std::max(r * (0.065f + 0.095f * spread), 1.5f);
		float const shear_x = wnx * half_w * 1.65f + wny * half_w * 0.35f;
		float const lx = (dx_px - shear_x) / half_w;
		float const h_fall = std::exp(-lx * lx * 1.35f);
		float const ripple_break = std::clamp(1.0f - 0.42f * std::min(1.0f, std::fabs(wny) * 1.35f + std::fabs(wnx) * 0.65f), 0.35f, 1.0f);
		return std::clamp(v_fall * h_fall * ripple_break, 0.0f, 1.0f);
	}

	inline float Brink_Drawdown_Depth(float chan_depth, float brink01) {
		float const d = std::isfinite(chan_depth) ? std::max(chan_depth, 0.05f) : 0.05f;
		float const b = std::isfinite(brink01) ? std::clamp(brink01, 0.0f, 1.0f) : 0.0f;
		return std::max(0.45f * d, d * (1.0f - 0.35f * std::pow(b, 1.8f)));
	}

	inline float Nappe_Thinning(float tau, float drop_factor) {
		float const t = (std::isfinite(tau) && tau > 0.0f) ? tau : 0.0f;
		float const df = (std::isfinite(drop_factor) && drop_factor > 0.0f) ? drop_factor : 0.0f;
		return 1.0f / std::sqrt(1.0f + df * t * t);
	}

	inline float Biphasic_Foam_Decay(float foam, float speed_cells_s) {
		float const f = std::isfinite(foam) ? std::max(foam, 0.0f) : 0.0f;
		float const s = std::isfinite(speed_cells_s) ? std::max(speed_cells_s, 0.0f) : 0.0f;
		float const flow_r = std::lerp(0.30f, 0.20f, std::clamp((s - 0.4f) / 1.8f, 0.0f, 1.0f));
		float const core_k = std::clamp((f - 0.55f) / 0.50f, 0.0f, 1.0f);
		return std::lerp(flow_r, 0.62f, core_k);
	}

	inline uint8_t Pack_Tier_Byte(bool is_fluid, bool is_active_fall, int height) {
		if (is_active_fall) {
			return uint8_t(128 + std::clamp(height, 0, 126) + 1);
		}
		if (is_fluid) {
			return uint8_t(std::clamp(height, 0, 125) + 1);
		}
		return 0u;
	}

	inline float Jonswap_Band_Gain(float k0, float kp, float gamma_eff) {
		float const kk = std::isfinite(k0) ? std::max(k0, 1.0e-4f) : 1.0e-4f;
		float const p = std::isfinite(kp) ? std::max(kp, 1.0e-4f) : 1.0e-4f;
		float const g = std::isfinite(gamma_eff) ? std::max(gamma_eff, 0.0f) : 0.0f;
		float const r = p / kk;
		float const dk = kk - p;
		float const sigma = 0.38f * p;
		return std::sqrt(std::exp(-0.625f * r * r) * (1.0f + g * std::exp(-(dk * dk) / (2.0f * sigma * sigma))));
	}

	inline float Wave_Current_Steepness(float u_along, float c0) {
		float const u = std::isfinite(u_along) ? u_along : 0.0f;
		float const c = std::isfinite(c0) ? std::max(c0, 0.1f) : 0.1f;
		float const mu = std::clamp(-u / c, -0.45f, 0.62f);
		return 1.0f / std::max(1.0f - 0.92f * mu, 0.38f);
	}

	struct SplashProfile {
		float LifeSec;          // Total active lifetime (s)
		float CrownDurSec;      // Stage 1 crown/skirt duration T_cr (s)
		float CrownR0Lep;       // Initial cavity/crown radius R_0 (lep)
		float CrownRMaxLep;     // Peak crown outer radius R_max (lep)
		float CrownHeightLep;   // Peak crown wall height H_cr (lep)
		float FlareRad;         // Peak outward rim flare angle (rad)
		int   CuspCount;        // Rayleigh-Plateau rim cusp count N_cusp
		float AxisTiltRad;      // Oblique entry downrange tilt (rad)
		float AzSkew;           // Azimuthal crown height skew (gamma_skew * beta)
		float CollapseDelaySec; // Cavity pinch-off delay t_collapse (s)
		float JetDurSec;        // Stage 2 Worthington spire/column duration T_jet (s)
		float JetHeightLep;     // Peak central jet/column height H_jet (lep)
		float JetRadiusLep;     // Jet base half-width R_jet0 (lep)
		float BubbleStartSec;   // Stage 3 subsurface bubble dome start time (s)
		float BubbleDurSec;     // Stage 3 subsurface bubble dome duration (s)
		float BubbleRadiusLep;  // Max bubble dome / silt halo radius (lep)
		float WaveLeadSpeed;    // Effective depth-adjusted lead group speed c_1 * c_depth (lep/s)
		float WaveTrailSpeed;   // Effective depth-adjusted trailing speed c_2 * c_depth (lep/s)
		float WaveK1;           // Lead gravity wavenumber k_1 (rad/lep)
		float WaveK2;           // Trailing gravity-capillary wavenumber k_2 (rad/lep)
		float WaveAmp;          // Surface normal slope amplitude
		float SimVelPush;       // PASS 4 radial velocity impulse J_v
		float SimEtaHeave;      // PASS 4 cavity/boil heave J_eta
		float SimFoamInject;    // PASS 4 buoyant foam injection J_foam
		float MudFraction;      // Shallow bed sediment entrainment s_mud in [0, 1]
		float DepthWaveScale;   // c_depth = sqrt(tanh(max(d, 0.06) * 1.65)) in [0.314, 1.0]
	};

	inline float Impact_Smoothstep(float e0, float e1, float x) {
		if (!std::isfinite(x) || !std::isfinite(e0) || !std::isfinite(e1) || e1 <= e0) {
			return 0.0f;
		}
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	inline void Impact_Shallow_Factors(float depth_cells, float energy01,
		float & out_jet_mul, float & out_spread_mul, float & out_elev_mul,
		float & out_mud01, float & out_wave_speed_mul)
	{
		float const d = std::isfinite(depth_cells) ? std::max(depth_cells, 0.0f) : 0.0f;
		float const e = std::isfinite(energy01) ? std::clamp(energy01, 0.0f, 1.0f) : 0.5f;
		float const phi = Impact_Smoothstep(0.05f, 0.58f, d);
		out_jet_mul = 0.12f + 0.88f * std::pow(phi, 1.95f);
		out_spread_mul = 1.0f + 0.64f * (1.0f - phi);
		out_elev_mul = 0.50f + 0.50f * phi;
		float const mud_depth = 1.0f - Impact_Smoothstep(0.05f, 0.54f, d);
		float const mud_curve = std::pow(mud_depth, 0.68f);
		out_mud01 = std::clamp(mud_curve * (0.76f + 0.24f * e), 0.0f, 1.0f);
		out_wave_speed_mul = std::sqrt(std::tanh(std::max(d, 0.06f) * 1.65f));
	}

	inline void Impact_Obliquity(float vx, float vy, float vz,
		float & out_dir_x, float & out_dir_y, float & out_beta)
	{
		float const fx = std::isfinite(vx) ? vx : 0.0f;
		float const fy = std::isfinite(vy) ? vy : 0.0f;
		float const fz = std::isfinite(vz) ? vz : 0.0f;
		float const vh = std::hypot(fx, fy);
		float const vdn = std::max(-fz, 1.0f);
		if (vh <= 1.0e-3f) {
			out_dir_x = 0.0f;
			out_dir_y = 0.0f;
			out_beta = 0.0f;
			return;
		}
		out_dir_x = fx / vh;
		out_dir_y = fy / vh;
		out_beta = std::clamp(vh / std::hypot(vh, vdn), 0.0f, 0.94f);
	}

	inline float Impact_Cavity_Collapse_Sec(float cav_radius_lep, float depth_cells, float c_col = 1.05f) {
		float const rc = (std::isfinite(cav_radius_lep) && cav_radius_lep > 1.0f) ? cav_radius_lep : 1.0f;
		float const d = std::isfinite(depth_cells) ? std::max(depth_cells, 0.0f) : 0.0f;
		float const cc = (std::isfinite(c_col) && c_col > 0.0f) ? c_col : 1.05f;
		float const phi = Impact_Smoothstep(0.05f, 0.65f, d);
		float const raw = cc * std::sqrt(rc / GRAVITY_LEP_S2) * (0.65f + 0.35f * phi);
		return std::clamp(raw, 0.04f, 0.85f);
	}

	inline void Impact_Crown_State(float age_s, float crown_dur_s, float r0_lep, float rmax_lep, float hmax_lep,
		float & out_r_lep, float & out_h_lep, float & out_cusp01)
	{
		float const r0 = std::isfinite(r0_lep) ? std::max(r0_lep, 0.0f) : 0.0f;
		float const rmax = std::isfinite(rmax_lep) ? std::max(rmax_lep, r0) : r0;
		float const hmax = std::isfinite(hmax_lep) ? std::max(hmax_lep, 0.0f) : 0.0f;
		if (!std::isfinite(age_s) || !std::isfinite(crown_dur_s) || crown_dur_s <= 1.0e-4f || age_s <= 0.0f) {
			out_r_lep = r0;
			out_h_lep = 0.0f;
			out_cusp01 = 0.0f;
			return;
		}
		if (age_s >= crown_dur_s * (1.0f - 1.0e-5f)) {
			out_r_lep = rmax;
			out_h_lep = 0.0f;
			out_cusp01 = 0.0f;
			return;
		}
		float const tau = std::clamp(age_s / crown_dur_s, 0.0f, 1.0f);
		constexpr float kEps0 = 0.04f;
		constexpr float kSqrtEps = 0.2f;
		constexpr float kSpan = 0.8198039f; // sqrt(1.04) - sqrt(0.04)
		float const sr = std::clamp((std::sqrt(tau + kEps0) - kSqrtEps) / kSpan, 0.0f, 1.0f);
		out_r_lep = r0 + (rmax - r0) * sr;
		constexpr float kNormH = 0.368816f; // (0.52/1.57)^0.52 * (1.05/1.57)^1.05
		float const fh = std::pow(tau, 0.52f) * std::pow(1.0f - tau, 1.05f) / kNormH;
		out_h_lep = hmax * std::clamp(fh, 0.0f, 1.0f);
		out_cusp01 = Impact_Smoothstep(0.08f, 0.42f, tau) * (1.0f - 0.35f * Impact_Smoothstep(0.75f, 1.0f, tau));
	}

	inline void Impact_Worthington_State(float age_s, float delay_s, float jet_dur_s, float hmax_lep, float r0_lep,
		float & out_h_lep, float & out_base_r_lep, float & out_apical01)
	{
		out_h_lep = 0.0f;
		out_base_r_lep = 0.0f;
		out_apical01 = 0.0f;
		if (!std::isfinite(age_s) || !std::isfinite(delay_s) || !std::isfinite(jet_dur_s) || jet_dur_s <= 1.0e-4f) {
			return;
		}
		float const dt = age_s - delay_s;
		if (dt <= 0.0f || dt >= jet_dur_s * (1.0f - 1.0e-5f)) {
			return;
		}
		float const hmax = std::isfinite(hmax_lep) ? std::max(hmax_lep, 0.0f) : 0.0f;
		float const r0 = std::isfinite(r0_lep) ? std::max(r0_lep, 0.0f) : 0.0f;
		float const tau = std::clamp(dt / jet_dur_s, 0.0f, 1.0f);
		constexpr float kNormJ = 0.348495f; // (0.62/1.57)^0.62 * (0.95/1.57)^0.95
		float const fj = std::pow(tau, 0.62f) * std::pow(1.0f - tau, 0.95f) / kNormJ;
		out_h_lep = hmax * std::clamp(fj, 0.0f, 1.0f);
		out_base_r_lep = r0 * (0.75f + 0.45f * tau);
		out_apical01 = Impact_Smoothstep(0.18f, 0.42f, tau) * (1.0f - Impact_Smoothstep(0.55f, 0.85f, tau));
	}

	inline float Impact_Effective_Height(float age_s, float crown_dur_s, float crown_hmax_lep,
		float delay_s, float jet_dur_s, float jet_hmax_lep)
	{
		float cr_r = 0.0f, cr_h = 0.0f, cr_c = 0.0f;
		float jt_h = 0.0f, jt_r = 0.0f, jt_a = 0.0f;
		Impact_Crown_State(age_s, crown_dur_s, 0.0f, 0.0f, crown_hmax_lep, cr_r, cr_h, cr_c);
		Impact_Worthington_State(age_s, delay_s, jet_dur_s, jet_hmax_lep, 0.0f, jt_h, jt_r, jt_a);
		return std::max(cr_h, jt_h);
	}

	inline void Impact_Drag_Ballistic(float t_s, float vx0, float vy0, float vz0,
		float wind_x, float wind_y, float drag_tau_s,
		float & out_dx, float & out_dy, float & out_dz,
		float & out_vx, float & out_vy, float & out_vz)
	{
		float const t = (std::isfinite(t_s) && t_s > 0.0f) ? t_s : 0.0f;
		float const ivx = std::isfinite(vx0) ? vx0 : 0.0f;
		float const ivy = std::isfinite(vy0) ? vy0 : 0.0f;
		float const ivz = std::isfinite(vz0) ? vz0 : 0.0f;
		float const wx = std::isfinite(wind_x) ? wind_x : 0.0f;
		float const wy = std::isfinite(wind_y) ? wind_y : 0.0f;
		float const tau = (std::isfinite(drag_tau_s) && drag_tau_s > 0.05f) ? drag_tau_s : 0.05f;
		float const u = t / tau;
		float const e = std::exp(-u);
		// Use expm1 for numerical precision at large tau (vacuum ballistic limit).
		float const k = (u < 1.0e-3f) ? (t * (1.0f - 0.5f * u + (u * u) / 6.0f)) : (tau * (1.0f - e));
		float const z_grav = (u < 1.0e-3f) ? (-0.5f * GRAVITY_LEP_S2 * t * t * (1.0f - u / 3.0f))
			: (GRAVITY_LEP_S2 * tau * (k - t));
		out_dx = wx * t + (ivx - wx) * k;
		out_dy = wy * t + (ivy - wy) * k;
		out_dz = ivz * k + z_grav;
		out_vx = wx + (ivx - wx) * e;
		out_vy = wy + (ivy - wy) * e;
		out_vz = ivz * e - GRAVITY_LEP_S2 * k;
	}

	inline void Impact_Wave_Packet_Slope(float dist_lep, float age_s, float max_age_s, float r0_lep,
		float c1, float c2, float k1, float k2, float amp, float dir_dot_r, float beta,
		float & out_eta, float & out_slope_r)
	{
		out_eta = 0.0f;
		out_slope_r = 0.0f;
		if (!std::isfinite(dist_lep) || !std::isfinite(age_s) || !std::isfinite(max_age_s) || !std::isfinite(amp)) {
			return;
		}
		if (age_s < 0.0f || max_age_s <= 1.0e-4f || age_s >= max_age_s || dist_lep < 0.0f || amp <= 0.0f) {
			return;
		}
		float const r0 = (std::isfinite(r0_lep) && r0_lep > 1.0f) ? r0_lep : 12.0f;
		float const spd1 = (std::isfinite(c1) && c1 > 1.0f) ? c1 : 120.0f;
		float const spd2 = (std::isfinite(c2) && c2 > 1.0f) ? c2 : (0.58f * spd1);
		float const kk1 = (std::isfinite(k1) && k1 > 1.0e-4f) ? k1 : 0.068f;
		float const kk2 = (std::isfinite(k2) && k2 > 1.0e-4f) ? k2 : 0.118f;
		float const dd = std::isfinite(dir_dot_r) ? std::clamp(dir_dot_r, -1.0f, 1.0f) : 0.0f;
		float const b = std::isfinite(beta) ? std::clamp(beta, 0.0f, 0.94f) : 0.0f;

		float const r1 = r0 + spd1 * age_s;
		float const w1 = std::max(r0 * 0.72f, 18.0f) + 0.14f * spd1 * age_s;
		if (dist_lep > r1 + 3.8f * w1) {
			return;
		}

		float const life_fade = std::clamp(1.0f - age_s / max_age_s, 0.0f, 1.0f);
		float const spread = 1.0f / std::sqrt(1.0f + std::max(dist_lep - r0, 0.0f) / std::max(r0 * 4.5f, 64.0f));
		float const dir_mul = 1.0f + 0.42f * b * dd;
		float const base_gain = amp * life_fade * life_fade * spread * dir_mul;

		// Band 1: Long lead gravity swell (low viscous damping, dominant leading crest).
		float const dr1 = dist_lep - r1;
		float const env1 = std::exp(-0.5f * (dr1 * dr1) / (w1 * w1))
			* std::exp(-age_s / std::max(max_age_s * 0.90f, 0.15f));
		if (env1 > 1.0e-4f) {
			float const phi1 = kk1 * dr1 - 0.45f * kk1 * spd1 * age_s;
			float const cphi1 = std::cos(phi1);
			float const sphi1 = std::sin(phi1);
			float const a1 = base_gain * env1;
			out_eta += a1 * cphi1;
			out_slope_r += -a1 * (kk1 * sphi1 + (dr1 / (w1 * w1)) * cphi1);
		}

		// Band 2: Trailing shorter chirped gravity-capillary packet (stronger viscous damping at high k).
		float const r2 = r0 + spd2 * age_s;
		float const w2 = std::max(r0 * 0.85f, 20.0f) + 0.24f * spd2 * age_s;
		float const dr2 = dist_lep - r2;
		float const env2 = std::exp(-0.5f * (dr2 * dr2) / (w2 * w2))
			* std::exp(-age_s / std::max(max_age_s * 0.68f, 0.15f))
			* std::clamp(age_s / 0.12f, 0.0f, 1.0f);
		if (env2 > 1.0e-4f) {
			float const xi_span = std::max(2.2f * w2, 1.0f);
			float const dr2_c = std::clamp(dr2, -xi_span, 0.5f * xi_span);
			float const phi2 = kk2 * (dr2 - 0.275f * (dr2_c * dr2_c) / xi_span - 0.50f * spd2 * age_s);
			float const k_loc = kk2 * (1.0f - 0.55f * (dr2_c / xi_span));
			float const cphi2 = std::cos(phi2);
			float const sphi2 = std::sin(phi2);
			float const a2 = base_gain * 0.42f * env2;
			out_eta += a2 * cphi2;
			out_slope_r += -a2 * (k_loc * sphi2 + (dr2 / (w2 * w2)) * cphi2);
		}
	}

	inline WaterImpactRegime Classify_Impact_Regime(int strength, bool is_falling_bluff,
		bool is_explosion, float speed_lep_s = 0.0f)
	{
		if (is_falling_bluff) return WATER_IMP_BLUFF;
		if (strength >= 95 || (is_explosion && strength >= 70)) return WATER_IMP_HEAVY;
		if (strength < 22 && !is_explosion) return WATER_IMP_SMALL_ARMS;
		if (strength <= 42 && !is_explosion && std::isfinite(speed_lep_s) && speed_lep_s >= 1400.0f) {
			return WATER_IMP_SMALL_ARMS;
		}
		return WATER_IMP_ORDNANCE;
	}

	inline SplashProfile Build_Splash_Profile(WaterImpactRegime regime, float strength, float depth_cells,
		float vx, float vy, float vz, float obj_radius_lep = 0.0f)
	{
		float const s_raw = std::isfinite(strength) ? std::clamp(strength, 0.15f, 2.2f) : 0.7f;
		float const s_scale = std::pow(std::clamp(s_raw, 0.25f, 2.2f), 0.42f);
		float const d = std::isfinite(depth_cells) ? std::max(depth_cells, 0.0f) : 1.0f;
		float const energy01 = std::clamp((s_raw - 0.15f) / 1.85f, 0.0f, 1.0f);

		float jet_mul = 1.0f, spread_mul = 1.0f, elev_mul = 1.0f, mud01 = 0.0f, wave_c_mul = 1.0f;
		Impact_Shallow_Factors(d, energy01, jet_mul, spread_mul, elev_mul, mud01, wave_c_mul);
		float const phi = Impact_Smoothstep(0.05f, 0.58f, d);

		float dir_x = 0.0f, dir_y = 0.0f, beta = 0.0f;
		Impact_Obliquity(vx, vy, vz, dir_x, dir_y, beta);
		(void)dir_x;
		(void)dir_y;

		SplashProfile p{};
		float cav_r = 44.0f;
		float c_col = 0.90f;
		float k_tilt = 0.35f;
		float g_skew = 0.48f;
		float base_flare_deg = 32.0f;
		float base_cusps = 12.0f;
		float base_c1 = 270.0f;
		float base_c2 = 158.0f;

		switch (regime) {
		case WATER_IMP_SMALL_ARMS:
			p.LifeSec         = std::clamp(0.52f * (0.86f + 0.16f * s_scale), 0.38f, 0.65f);
			p.CrownDurSec     = 0.28f * (0.88f + 0.14f * s_scale);
			p.CrownR0Lep      = 5.0f * s_scale;
			p.CrownRMaxLep    = 32.0f * s_scale;
			p.CrownHeightLep  = 82.0f * s_scale;
			base_flare_deg    = 16.0f;
			base_cusps        = 4.0f;
			k_tilt            = 0.68f;
			g_skew            = 0.92f;
			cav_r             = 12.0f * s_scale;
			c_col             = 0.50f;
			p.JetDurSec       = 0.28f;
			p.JetHeightLep    = 92.0f * s_scale;
			p.JetRadiusLep    = 11.0f * s_scale;
			p.BubbleStartSec  = 0.0f;
			p.BubbleDurSec    = 0.0f;
			p.BubbleRadiusLep = 0.0f;
			base_c1           = 190.0f;
			base_c2           = 122.0f;
			p.WaveK1          = 0.115f;
			p.WaveK2          = 0.165f;
			p.WaveAmp         = 0.50f * s_scale;
			p.SimVelPush      = 2.6f * s_scale;
			p.SimEtaHeave     = 0.30f * s_scale;
			p.SimFoamInject   = 0.22f * s_scale;
			break;

		case WATER_IMP_HEAVY:
			p.LifeSec         = std::clamp(4.10f * (0.86f + 0.16f * s_scale), 3.40f, 4.90f);
			p.CrownDurSec     = 0.76f * (0.90f + 0.12f * s_scale);
			p.CrownR0Lep      = 58.0f * s_scale;
			p.CrownRMaxLep    = 240.0f * s_scale;
			p.CrownHeightLep  = 245.0f * s_scale;
			base_flare_deg    = 40.0f;
			base_cusps        = 15.0f;
			k_tilt            = 0.14f;
			g_skew            = 0.18f;
			cav_r             = 120.0f * s_scale;
			c_col             = 0.16f;
			p.JetDurSec       = 1.65f * (0.90f + 0.12f * s_scale);
			p.JetHeightLep    = 640.0f * s_scale;
			p.JetRadiusLep    = 100.0f * s_scale;
			p.BubbleStartSec  = 0.20f;
			p.BubbleDurSec    = 3.25f;
			p.BubbleRadiusLep = 210.0f * s_scale;
			base_c1           = 355.0f;
			base_c2           = 205.0f;
			p.WaveK1          = 0.042f;
			p.WaveK2          = 0.082f;
			p.WaveAmp         = 1.75f * s_scale;
			p.SimVelPush      = 20.0f * s_scale;
			p.SimEtaHeave     = 2.40f * s_scale;
			p.SimFoamInject   = 1.45f * s_scale;
			break;

		case WATER_IMP_BLUFF: {
			float const obj_mul = (std::isfinite(obj_radius_lep) && obj_radius_lep > 1.0f)
				? std::clamp(obj_radius_lep / 52.0f, 0.65f, 1.85f) : 1.0f;
			float const obj_h = std::sqrt(obj_mul);
			p.LifeSec         = std::clamp(3.45f * (0.86f + 0.16f * s_scale), 2.75f, 4.30f);
			p.CrownDurSec     = 0.80f * (0.90f + 0.12f * s_scale);
			p.CrownR0Lep      = 46.0f * s_scale * obj_mul;
			p.CrownRMaxLep    = 190.0f * s_scale * obj_mul;
			p.CrownHeightLep  = 185.0f * s_scale * obj_h;
			base_flare_deg    = 30.0f;
			base_cusps        = 10.0f;
			k_tilt            = 0.40f;
			g_skew            = 0.55f;
			cav_r             = 120.0f * s_scale * obj_mul;
			c_col             = 1.02f;
			p.JetDurSec       = 1.30f * (0.90f + 0.12f * s_scale);
			p.JetHeightLep    = 225.0f * s_scale * obj_h;
			p.JetRadiusLep    = 94.0f * s_scale * obj_mul;
			p.BubbleStartSec  = 0.40f;
			p.BubbleDurSec    = 2.75f;
			p.BubbleRadiusLep = 170.0f * s_scale * obj_mul;
			base_c1           = 295.0f;
			base_c2           = 172.0f;
			p.WaveK1          = 0.052f;
			p.WaveK2          = 0.095f;
			p.WaveAmp         = 1.35f * s_scale;
			p.SimVelPush      = 14.5f * s_scale;
			p.SimEtaHeave     = 1.80f * s_scale;
			p.SimFoamInject   = 1.30f * s_scale;
			break;
		}

		case WATER_IMP_ORDNANCE:
		default:
			p.LifeSec         = std::clamp(2.40f * (0.88f + 0.14f * s_scale), 1.95f, 2.85f);
			p.CrownDurSec     = 0.54f * (0.90f + 0.12f * s_scale);
			p.CrownR0Lep      = 26.0f * s_scale;
			p.CrownRMaxLep    = 112.0f * s_scale;
			p.CrownHeightLep  = 165.0f * s_scale;
			base_flare_deg    = 32.0f;
			base_cusps        = 11.0f;
			k_tilt            = 0.35f;
			g_skew            = 0.48f;
			cav_r             = 44.0f * s_scale;
			c_col             = 0.90f;
			p.JetDurSec       = 1.08f * (0.90f + 0.12f * s_scale);
			p.JetHeightLep    = 355.0f * s_scale;
			p.JetRadiusLep    = 46.0f * s_scale;
			p.BubbleStartSec  = 0.28f;
			p.BubbleDurSec    = 1.75f;
			p.BubbleRadiusLep = 98.0f * s_scale;
			base_c1           = 275.0f;
			base_c2           = 160.0f;
			p.WaveK1          = 0.068f;
			p.WaveK2          = 0.118f;
			p.WaveAmp         = 1.12f * s_scale;
			p.SimVelPush      = 11.0f * s_scale;
			p.SimEtaHeave     = 1.30f * s_scale;
			p.SimFoamInject   = 0.95f * s_scale;
			break;
		}

		// Apply continuous shallow / mud-bank transform (Regime 5).
		p.LifeSec          *= (0.78f + 0.22f * phi);
		p.CrownDurSec      *= (0.90f + 0.10f * phi);
		p.CrownR0Lep       *= (1.0f + 0.05f * (1.0f - phi));
		p.CrownRMaxLep     *= spread_mul;
		p.CrownHeightLep   *= elev_mul;
		p.FlareRad          = (base_flare_deg + 18.0f * (1.0f - phi)) * 0.0174532925f;
		p.CuspCount         = std::clamp(int(std::lround(base_cusps - 2.0f * (1.0f - phi))), 3, 20);
		float const shallow_obliq = 1.0f + 0.15f * (1.0f - phi);
		p.AxisTiltRad       = k_tilt * std::asin(beta) * shallow_obliq;
		p.AzSkew            = std::clamp(g_skew * beta * shallow_obliq, 0.0f, 0.85f);
		p.CollapseDelaySec  = Impact_Cavity_Collapse_Sec(cav_r, d, c_col);
		p.JetDurSec        *= (0.55f + 0.45f * phi);
		p.JetHeightLep     *= jet_mul;
		p.JetRadiusLep     *= (1.0f + 0.35f * (1.0f - phi));
		if (mud01 > 0.18f) {
			// Shallow mud/silt halo emerges quickly even for SmallArms on muddy banks.
			p.BubbleStartSec  = (p.BubbleDurSec > 0.0f) ? std::min(p.BubbleStartSec, 0.12f) : 0.06f;
			p.BubbleDurSec    = std::max(p.BubbleDurSec, 0.95f * mud01);
			p.BubbleRadiusLep = std::max(p.BubbleRadiusLep * 1.25f, p.CrownRMaxLep * 1.15f);
		}
		p.WaveLeadSpeed     = base_c1 * wave_c_mul;
		p.WaveTrailSpeed    = base_c2 * wave_c_mul;
		float const shoal_k = 1.0f + 0.35f * (1.0f - phi);
		p.WaveK1           *= shoal_k;
		p.WaveK2           *= shoal_k;
		p.WaveAmp          *= (0.45f + 0.55f * phi);
		p.SimEtaHeave      *= (0.55f + 0.45f * phi);
		p.MudFraction       = mud01;
		p.DepthWaveScale    = wave_c_mul;
		return p;
	}
}

struct WaterCascade {
	float LipX0, LipY0, LipX1, LipY1;
	float FootX0, FootY0, FootX1, FootY1;
	float TopZ, FootZ, DirX, DirY;
	float WidthCells;
	uint32_t Seed;
	bool IsSnow;
};

struct WaterLight {
	float WX, WY, WZ, Reach;
	float R, G, B, Strength;
};

struct WaterImpactDesc {
	uint64_t SourceKey = 0u;           // 0 = one-shot, nonzero = per-anim/object dedup key
	float WX = 0.0f, WY = 0.0f, WZ = 0.0f;
	float VelX = 0.0f, VelY = 0.0f, VelZ = 0.0f; // leptons/sec (VelZ <= 0 downward)
	float Strength = 0.7f;             // normalized regime-local scale [0.15..2.2]
	float FootprintLep = 0.0f;         // optional object/crater footprint radius (lep), 0 = regime default
	float InitialAgeSec = 0.0f;        // nonzero if first captured mid-anim
	WaterImpactRegime Regime = WATER_IMP_ORDNANCE;
	bool HasVelocity = false;
	bool AllowMerge = true;
};

struct WaterImpact {
	uint64_t SourceKey = 0u;
	uint32_t Seed = 0u;                // immutable per-impact seed (never sort-index dependent)
	float WX = 0.0f, WY = 0.0f, WZ = 0.0f;
	float Age = 0.0f, MaxAge = 0.0f;
	float Radius = 0.0f;               // peak crown outer radius R_max (lep)
	float Strength = 0.0f;
	float FootprintLep = 0.0f;         // initial cavity/rim radius R_0 (lep)
	float SkewCellX = 0.0f, SkewCellY = 0.0f; // cell-axis skew dir * obliquity01 (|skew| <= 0.94)
	float DepthCells = 1.0f;           // local water depth dFine (cells)
	float WaveSpeedLepS = 0.0f;        // baked c1 * c_depth(DepthCells) (lep/s, shear-free)
	float TCollapse = 0.0f;            // cavity collapse delay (s)
	float CrownDur = 0.0f;             // Stage 1 crown/skirt duration (s)
	float CrownMaxH = 0.0f;            // Stage 1 peak crown height (lep)
	float JetDur = 0.0f;               // Stage 2 Worthington spire/column duration (s)
	float JetMaxH = 0.0f;              // Stage 2 peak central spire/column height (lep)
	float JetRadius = 0.0f;            // Stage 2 jet base half-width (lep)
	float BubbleStart = 0.0f;          // Stage 3 subsurface bubble/silt start (s)
	float BubbleDur = 0.0f;            // Stage 3 subsurface bubble/silt duration (s)
	float BubbleRadius = 0.0f;         // Stage 3 bubble dome max radius (lep)
	float FlareRad = 0.0f;             // crown outward flare angle (rad)
	float AxisTiltRad = 0.0f;          // oblique axis tilt (rad)
	float AzSkew = 0.0f;               // azimuthal crown height bias (gamma_skew * beta)
	float SiltK = 0.0f;                // shallow mud/sediment fraction [0..1]
	int   CuspCount = 12;              // Rayleigh-Plateau rim cusps
	WaterImpactRegime Regime = WATER_IMP_ORDNANCE;
};

struct WaterVert {
	float X, Y, U, V;
	float K0, K1, K2, K3;
	float R, G, B, A;
};
static_assert(sizeof(WaterVert) == 48u, "WaterVert layout must be 48 bytes");

struct WaterFrame {
	bool Enabled = false;
	double GameSeconds = 0.0;
	float WaterClock = 0.0f, FlowClock = 0.0f;
	float WindX = 0.70710678f, WindY = 0.70710678f, Wind = 0.0f;
	float SeaState = 0.0f, SeaOffset = 0.0f;
	float Wet = 0.0f, Rain = 0.0f, Night = 0.0f, Ion = 0.0f, Flash = 0.0f, LowSun = 0.0f;
	bool SnowTheatre = false;
	float StormTint[3] = { 0.55f, 0.45f, 1.0f };
	float SkyRel[3] = { 1.0f, 1.0f, 1.0f };
	float SunRel[3] = { 1.0f, 1.0f, 1.0f };
	float SunDir[3] = { -0.501f, -0.751f, 0.431f };
	float MoonDir[3] = { 0.3f, -0.7f, 0.6f };
	float MoonStrength = 0.0f, SunUp = 1.0f;
	float ShallowTint[3] = { 1.06f, 1.14f, 1.04f };
	float DeepTint[3] = { 0.78f, 0.88f, 1.06f };
	float BedTint[3] = { 0.40f, 0.36f, 0.25f };
	float TacPixelX = 0.0f, TacPixelY = 0.0f, WorldW = 0.0f, WorldH = 0.0f;
	float DepthBias = 0.0f, ZPixPerLep = 0.115384615f;
	float ShownX = 0.0f, ShownY = 0.0f, ShownW = 1.0f, ShownH = 1.0f;
	int FieldSide = 0;
	bool OccReady = false;
	int HydroSide = 0;
	uint32_t HydroVersion = 0;
	std::vector<uint8_t> HydroRGBA;     // Dual-band N x 2N x 4 (top Hydro0, bottom Hydro1)
	std::vector<uint8_t> TierRGBA;      // N x N x 4 (R=tierByte, GB=16-bit 4x4 submask, A=plungeJetAngle)
	std::vector<uint8_t> FineDepthRG;   // SIM_N x SIM_N x 2 (R=4x _DepthFine/4.0, G=4x waterShare)
	uint32_t FineDepthVersion = 0;
	int SimOriginCellX = 0;
	int SimOriginCellY = 0;
	int SimShiftTexX = 0;
	int SimShiftTexY = 0;
	float SimDt = 0.0f;
	bool SimReset = true;
	int LightCount = 0;
	WaterLight Lights[WaterPhysics::MAX_WATER_LIGHTS] = {};
	int ImpactCount = 0;
	WaterImpact Impacts[WaterPhysics::MAX_WATER_IMPACTS] = {};
	std::vector<WaterVert> FallVerts;
	std::vector<WaterVert> SprayVerts;
};

extern bool WaterSim;
void Clear_Water();
void Record_Water_Impact(Coord const & where, int strength);
void Record_Water_Impact_Ex(WaterImpactDesc const & desc);
bool Has_Recent_Water_Impact(Coord const & where, float radius_lep, float max_age_s);
void Prepare_Water_Frame(double game_s, float water_clock, float flow_clock, float wind_x, float wind_y, float wind,
	float sea_state, float sea_offset, float wet, float rain, float night, float ion, float flash, float low_sun,
	bool snow_theatre, float const storm_tint[3], float const sky_rel[3], float const sun_rel[3],
	float const sun_dir[3], float const moon_dir[3], float moon_strength, float sun_up,
	float const shallow_tint[3], float const deep_tint[3], float const bed_tint[3],
	float tac_px, float tac_py, float world_w, float world_h, float depth_bias, float zpix,
	float shown_x, float shown_y, float shown_w, float shown_h, int field_side, bool occ_ready);
WaterFrame & Get_Water_Frame();
std::vector<WaterVert> & Water_Fall_Verts();
std::vector<WaterVert> & Water_Spray_Verts();

}
