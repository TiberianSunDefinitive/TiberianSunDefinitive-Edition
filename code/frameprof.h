#pragma once

// Per-iteration frame profiler for the threading survey. Off unless FrameProf::Enable() is called
// (a benchmark launch does), when every Scope and Add is a single flag test. Main thread only.
// It only reads clocks and writes Debug\FRAMEPROF.TXT next to the exe; nothing in the game reads it.
// Stages nest: Map_Render contains the Gs_* and Tac_* stages, Present contains Bgfx_Frame, and the Gpu_*
// submits run inside one of them depending on the call site.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <intrin.h>

#include "mainthread.h"

namespace FrameProf {

enum Stage {
	S_Body,			// Whole Main_Loop iteration.
	S_Input,		// Map.Input .. Update_Fogged_Objects.
	S_Map_Render,	// Map.Render (draws, then presents inside it).
	S_Gs_Pre,		// GScreenClass::Render before the tactical passes.
	S_Tac_PanBg,	// Tactical pan + background passes.
	S_Draw_It,		// Sidebar, radar, power, HUD.
	S_Tac_Fg,		// Tactical foreground pass (light lists, sprite recording, weather).
	S_Ui_Draw,		// Buttons, messages, tooltip.
	S_Ui_Close,
	S_Blit_Pre,		// Blit_Display set-up before the present.
	S_Light_Begin,	// GpuLight_Begin_Frame.
	S_Cell_Light_Up,// Terrain cell light upload.
	S_Sprite_Sub,	// GpuSprite_Submit.
	S_Voxel_Sub,	// GpuVoxel_Submit.
	S_Light_Sub,	// GpuLight_Submit.
	S_Cfx_Sub,		// GpuCfx_Submit.
	S_Post_Sub,		// GpuPost_Submit.
	S_Present,		// Backend_Present (upload, quad submits, bgfx::frame, stats).
	S_Bgfx_Frame,	// bgfx::frame() alone.
	S_Bgfx_WaitRender,	// bgfx Stats::waitRender.
	S_Bgfx_WaitSubmit,	// bgfx Stats::waitSubmit.
	S_Bgfx_CpuFrame,	// bgfx Stats cpuTimeFrame (previous frame).
	S_Gpu,			// bgfx GPU time of the previous frame.
	S_Sim_Total,	// Logic.AI through the end-of-tick work.
	S_Sim_Ai,		// Logic.AI.
	S_Sim_Queue,	// Cheats .. Queue_AI.
	S_Sim_Callback,	// Call_Back.
	S_Sim_Tail,		// Sync_Delay .. RenderInterp::Capture.
	// Render preparation split (threading plan stage 0). Stages nest as noted.
	S_Shroud,		// Tactical::Render_Shroud, whole (inside S_Tac_PanBg).
	S_Shroud_Cells,	// Tactical::Draw_Shroud per-cell ShadowFrame/FogFrame walk (inside S_Shroud).
	S_Shroud_Alpha,	// AlphaShapeClass::Draw_All and Draw_In_Area into the CPU alpha buffer (inside S_Shroud).
	S_Buf_Fill,		// Depth and alpha buffer fills before the shroud pass (inside S_Tac_PanBg).
	S_Bg_Scans,		// Background cell scans: Render_Tiles .. Render_Buildings (inside S_Tac_PanBg).
	S_Terrain_Prep,	// GpuTerrain_Prepare_Tactical, whole: ground, LAT and light cell walk (inside S_Tac_Fg).
	S_Field_Update,	// Tiberium, AO and water field updates (inside S_Terrain_Prep).
	S_Field_Upload,	// Water, Tiberium and LAT field uploads (inside S_Terrain_Prep).
	S_Light_Occ,	// Gpu_Light_Update_Occluders (inside S_Tac_Fg).
	S_Sprite_Rec,	// Draw_Objects(true): sprite recording (inside S_Tac_Fg).
	S_Light_Lists,	// Glow and light list gathering up to GpuLight_End_Frame (inside S_Tac_Fg).
	S_Glow_Pixels,	// Glow, haze and post set-up after the gather (inside S_Tac_Fg).
	S_Radar,		// RadarClass::Draw_It (inside S_Draw_It).
	S_Hud,			// Hud_Draw (inside S_Draw_It).
	S_Upload,		// Frame texture uploads in the backend (inside S_Present).
	// Stage 3 preparation: the rest of the foreground pass, the object layers, HUD parts and quad submission.
	S_Fg_Prelude,	// Foreground set-up through the ground plans and placement draws (inside S_Tac_Fg).
	S_Ground_Light,	// Ground lighting block: glows and GPU ground lights (inside S_Tac_Fg).
	S_Layer_Underground,	// Draw_Objects, LAYER_UNDERGROUND (inside S_Sprite_Rec).
	S_Layer_Surface,		// Draw_Objects, LAYER_SURFACE (inside S_Sprite_Rec).
	S_Layer_Ground,			// Draw_Objects, LAYER_GROUND, with its sort and attachments (inside S_Sprite_Rec).
	S_Layer_Air,			// Draw_Objects, LAYER_AIR (inside S_Sprite_Rec).
	S_Layer_Top,			// Draw_Objects, LAYER_TOP (inside S_Sprite_Rec).
	S_Obj_Sort,		// Ground layer depth sort (inside S_Layer_Ground).
	S_Obj_Attach,	// Building attachments drawn after the ground layer (inside S_Layer_Ground).
	S_Voxel_Add,	// GpuVoxel_Add_Component: voxel model records (inside the layers).
	S_Voxel_Bake,	// GpuVoxel_Bake at the start of sprite submission (inside S_Sprite_Sub).
	S_Fg_Ui,		// Lasers, rubber band, waypoints, beacons, placement and order lines (inside S_Tac_Fg).
	S_Combat_Fx,	// CombatFX::Render (inside S_Tac_Fg).
	S_Weather,		// IonStormClass::Weather_Render (inside S_Tac_Fg).
	S_Cloud_Setup,	// Cloud and dust layer parameters (inside S_Tac_Fg).
	S_Shroudfx_Update,	// ShroudFX_Update mask rebuild (inside S_Tac_Fg).
	S_Hud_Update,	// Hud_Draw's per-frame Update_* calls (inside S_Hud).
	S_Quad_Submit,	// Backend_Submit_Present up to bgfx::frame: quads and overlay submits (inside S_Present).
	// Render thread section; zero when [Debug] RenderThread=no.
	S_Api_Wait,		// Game thread blocked in bgfx::frame() waiting for the render thread (same time as bgfx_frame).
	S_Rt_Busy,		// Render thread: bgfx submit time of the previous frame (Stats cpuTimeEnd - cpuTimeBegin).
	S_Rt_Cycle,		// Render thread: time inside renderFrame for the frames rendered since the last present, including its wait for the hand-off and the present.
	// Parts of the light lists and of the weather.
	S_Ll_Cells,		// Visible Tiberium cell walk: haze, patch lights, spore sources, motes (inside S_Light_Lists).
	S_Ll_Fx,		// Effect lights: ShaderFX, DamageFX and CliffFX Add_Lights (inside S_Light_Lists).
	S_Ll_End,		// GpuLight_End_Frame: tile binning and data staging (inside S_Light_Lists).
	S_Wx_Depth,		// Weather depth calibration (inside S_Weather).
	S_Wx_Spores,	// Spore update and emit (inside S_Weather).
	S_Wx_Atmo,		// Atmosphere particles update and emit (inside S_Weather).
	S_Sun_Maps,		// The sun shadow's height maps: noting changed ground (inside S_Light_Occ), bringing the maps up to it and their upload (inside S_Terrain_Prep).
	// The six cell and object walks of the background pass (inside S_Bg_Scans), and the terrain cell walk.
	S_Bg_Tiles,		// Render_Tiles.
	S_Bg_Fogged,	// Render_Fogged_Objects.
	S_Bg_Overlays,	// Render_Overlays.
	S_Bg_Terrain,	// Render_Terrain.
	S_Bg_TShadows,	// Render_Tile_Shadows.
	S_Bg_Buildings,	// Render_Buildings.
	S_Tp_Cells,		// The visible cell walk of GpuTerrain_Prepare_Tactical (inside S_Terrain_Prep).
	// GPU time of each bgfx view of the previous frame (bgfx's view profiler, on in a benchmark run); the views of bgfxbackend.cpp.
	S_Gv_Light,		// VIEW_LIGHT.
	S_Gv_World,		// VIEW_WORLD: the terrain.
	S_Gv_Objects,	// VIEW_OBJECTS: the sprites.
	S_Gv_Material,	// VIEW_MATERIAL.
	S_Gv_Mirror,	// VIEW_MIRROR.
	S_Gv_Ui,		// VIEW_UI_SPRITES.
	S_Gv_Show,		// VIEW_WORLD_SHOW: the world shown, water, weather, ground lights.
	S_Gv_Haze,		// VIEW_POST_HAZE.
	S_Gv_Post,		// VIEW_POST.
	S_Gv_Hdr,		// VIEW_HDR_ENERGY and the bloom chain.
	S_Gv_Overlays,	// VIEW_POST_OVERLAYS.
	S_Gv_Waves,		// VIEW_WAVES: displaced water.
	S_Gv_Other,		// Every other view (upload, zoom, prescale, present).
	// The computer players' thinking (inside S_Sim_Ai).
	S_Ai_Houses,	// HouseClass::AI of the computer houses.
	S_Ai_Teams,		// The TeamClass::AI pass over every team.
	S_Sim_Cpu,		// The game thread's own processor time in S_Sim_Total; other programs' load does not count in it.
	S_Body_Cpu,		// The same for S_Body.
	S_Zone_Reset,	// MapClass::Zone_Reset, wherever it was called from.
	// What a camera zoom makes the picture wait for.
	S_Zoom_Apply,	// Observer_Zoom_Apply: the glide and the view it resizes (inside S_Gs_Pre).
	S_Preload,		// Vehicle3D and Building3D Preload (inside S_Gs_Pre).
	S_End_Rec,		// GpuTerrain_End_Recording, whole: the sprites baked, the grass.
	S_Hd_Build,		// Pictures of HD sprites built at a density (inside S_End_Rec).
	S_Hd_Place,		// Their texels put on the page's rows (inside S_End_Rec).
	S_Hd_Room,		// Make_Room and Tidy_Pages (inside S_End_Rec).
	S_Hd_Send,		// The rows handed to the renderer (inside S_End_Rec).
	S_Grass,		// GpuGrass_Prepare (inside S_End_Rec).
	S_Blit,			// Blit_Display, whole.
	S_Rec_Ended,	// GpuSprite_Render_Ended.
	S_Sheet_Read,	// Ground pictures read for the pages (inside S_Terrain_Prep).
	S_Sheet_Send,	// and handed to the renderer (inside S_Terrain_Prep).
	S_Targets,		// Ensure_Render_Targets (inside S_Terrain_Prep).
	S_Mesh_Load,	// Models taken over from the loaders and sent to the card.
	S_Rt_Pso,		// Render thread: pipelines made since the last present.
	// Not times: what the picture was drawn with, and what was brought in for it.
	S_V_Zoom,		// The zoom shown.
	S_V_View,		// The zoom the view is sized for.
	S_V_Density,	// World supersampling.
	S_V_Hd_Kb,		// Bytes sent to the pages of sprites.
	S_V_Hd_Built,	// HD pictures built.
	S_V_Hd_Pass,	// Passes over the records beyond the first.
	S_V_Sheet_Kb,	// Bytes sent to the pages of ground pictures.
	S_V_Psos,		// Pipelines made,
	S_V_Psos_New,	// and those of them the disk cache did not have.
	S_V_Rt_Mb,		// Change of the memory of render targets,
	S_V_Tex_Mb,		// and of other textures.
	// Stage 0 multithreading gate timers.
	S_Render_Jobs,		// RenderJobs wake/join wall time at instrumented call sites.
	S_Sheet_Read_Pic,	// Sheet_Read_Picture alone (inside S_Sheet_Read).
	S_Pose_Building,	// Building3D::Draw posing and submission.
	S_Pose_Infantry,	// Combat Infantry3D draw/posing in Draw_Objects.
	S_Pose_Crowds,		// SimCrowd + GpuCrowds draw/posing (inside S_Obj_Attach).
	S_Pose_Vehicle,		// Unit/walker Vehicle3D draw/posing in Draw_Objects.
	S_Water_Build,		// Water_Depth_Build + Surf_Build_Field + WaterDisp::Set_Shore rebuilds.
	// Pop-in & streaming telemetry (All-3D + 2D Base Terrain/Water roadmap).
	S_V_View_Jumped,		// 1 on frames where camera jumped (>1 screen or bookmark/minimap jump).
	S_V_Mesh_Fallback_2D,	// 3D-eligible objects drawn as 2D fallback this picture.
	S_V_Mesh_Standin_Stage,	// 3D objects drawn with a coarse mip/LOD stand-in awaiting higher mips.
	S_V_Mesh_Miss_Wait_Max,	// Longest wait (ms) among visible 3D meshes missing their target mips.
	S_V_Mesh_Reloads,		// Previously evicted/demoted 3D meshes reloaded/re-promoted this picture.
	S_V_Sign_Standin,		// 3D signs waiting on full sheet (drawn at 128px tail or stand-in).
	S_V_Terrain_Coarse,		// Base terrain tiles drawn with coarse fallback (8-bit LUT or coarse mip).
	S_V_D3D12_Tex_Creates,	// D3D12 TextureD3D12::create calls delta this picture.
	S_V_Tex_Handles_Live,	// Live bgfx/D3D12 texture handles currently allocated.
	S_V_Invisible_3D,		// Hard 0-tolerance gate: visible 3D-eligible objects hidden while loading.
	S_Count
};

inline char const * const Names[S_Count] = {
	"body", "input", "map_render", "gs_pre", "tac_pan_bg", "draw_it", "tac_fg", "ui_draw", "ui_close", "blit_pre",
	"light_begin", "cell_light_up", "sprite_sub", "voxel_sub", "light_sub", "cfx_sub", "post_sub",
	"present", "bgfx_frame", "bgfx_wait_render", "bgfx_wait_submit", "bgfx_cpu_frame", "gpu",
	"sim_total", "sim_ai", "sim_queue", "sim_callback", "sim_tail",
	"shroud", "shroud_cells", "shroud_alpha", "buf_fill", "bg_scans", "terrain_prep", "field_update", "field_upload",
	"light_occ", "sprite_rec", "light_lists", "glow_pixels", "radar", "hud", "upload",
	"fg_prelude", "ground_light", "layer_underground", "layer_surface", "layer_ground", "layer_air", "layer_top", "obj_sort", "obj_attach",
	"voxel_add", "voxel_bake", "fg_ui", "combat_fx", "weather", "cloud_setup", "shroudfx_update", "hud_update", "quad_submit",
	"api_wait", "rt_busy", "rt_cycle",
	"ll_cells", "ll_fx", "ll_end", "wx_depth", "wx_spores", "wx_atmo", "sun_maps",
	"bg_tiles", "bg_fogged", "bg_overlays", "bg_terrain", "bg_tshadows", "bg_buildings", "tp_cells",
	"gv_light", "gv_world", "gv_objects", "gv_material", "gv_mirror", "gv_ui", "gv_show", "gv_haze", "gv_post", "gv_hdr",
	"gv_overlays", "gv_waves", "gv_other",
	"ai_houses", "ai_teams", "sim_cpu", "body_cpu", "zone_reset",
	"zoom_apply", "preload", "end_rec", "hd_build", "hd_place", "hd_room", "hd_send", "grass", "blit", "rec_ended",
	"sheet_read", "sheet_send", "targets", "mesh_load", "rt_pso",
	"v_zoom", "v_view", "v_density", "v_hd_kb", "v_hd_built", "v_hd_pass", "v_sheet_kb", "v_psos", "v_psos_new", "v_rt_mb", "v_tex_mb",
	"render_jobs", "sheet_read_pic", "pose_building", "pose_infantry", "pose_crowds", "pose_vehicle", "water_build",
	"v_view_jumped", "v_mesh_fallback_2d", "v_mesh_standin_stage", "v_mesh_miss_wait_max", "v_mesh_reloads",
	"v_sign_standin", "v_terrain_coarse", "v_d3d12_tex_creates", "v_tex_handles_live", "v_invisible_3d",
};
static_assert(sizeof(Names) / sizeof(Names[0]) == S_Count, "every stage needs a name");

using Clock = std::chrono::steady_clock;
using Row = std::array<float, S_Count>;

struct PopinStats {
	unsigned Frames = 0u;
	unsigned long long ViewJumped = 0ull;
	unsigned long long MeshFallback2D = 0ull;
	unsigned long long MeshStandinStage = 0ull;
	double MeshMissWaitMaxMs = 0.0;
	unsigned long long MeshReloads = 0ull;
	unsigned long long SignStandin = 0ull;
	unsigned long long TerrainCoarse = 0ull;
	unsigned long long D3D12TexCreates = 0ull;
	unsigned long long TexHandlesLive = 0ull;
	unsigned long long TexHandlesLiveMax = 0ull;
	unsigned long long Invisible3D = 0ull;
};

struct State {
	bool On = false;
	bool Live = false;
	bool Dumped = false;
	std::array<double, S_Count> Cur = {};
	std::array<unsigned, S_Count> CurCalls = {};
	std::vector<Row> Rows;
	std::vector<unsigned> Calls;		// S_Count entries per row.
	std::vector<float> Interval;
	std::vector<int> Frames;
	Clock::time_point LastBegin;
	bool HaveLast = false;
	std::string Path;
	std::string Note;
	bool LoadOn = false;
	Clock::time_point LoadLast;
	std::vector<std::pair<std::string, double>> LoadPhases;
	PopinStats PopinWindow;
	PopinStats PopinTotal;
};

inline State & Get() { static State s; return s; }

inline void Record_Popin(State & st, Stage s, double value)
{
	if (s < S_V_View_Jumped || s > S_V_Invisible_3D) {
		return;
	}
	auto const apply = [s, value](PopinStats & dst) {
		unsigned long long const iv = (value > 0.0) ? static_cast<unsigned long long>(value + 0.5) : 0ull;
		switch (s) {
			case S_V_View_Jumped: dst.ViewJumped += iv; break;
			case S_V_Mesh_Fallback_2D: dst.MeshFallback2D += iv; break;
			case S_V_Mesh_Standin_Stage: dst.MeshStandinStage += iv; break;
			case S_V_Mesh_Miss_Wait_Max:
				if (value > dst.MeshMissWaitMaxMs) {
					dst.MeshMissWaitMaxMs = value;
				}
				break;
			case S_V_Mesh_Reloads: dst.MeshReloads += iv; break;
			case S_V_Sign_Standin: dst.SignStandin += iv; break;
			case S_V_Terrain_Coarse: dst.TerrainCoarse += iv; break;
			case S_V_D3D12_Tex_Creates: dst.D3D12TexCreates += iv; break;
			case S_V_Tex_Handles_Live:
				dst.TexHandlesLive = iv;
				if (iv > dst.TexHandlesLiveMax) {
					dst.TexHandlesLiveMax = iv;
				}
				break;
			case S_V_Invisible_3D: dst.Invisible3D += iv; break;
			default: break;
		}
	};
	apply(st.PopinWindow);
	apply(st.PopinTotal);
}

inline void Note_Popin_Frame()
{
	MAIN_THREAD_ASSERT("FrameProf::Note_Popin_Frame");
	State & st = Get();
	st.PopinWindow.Frames++;
	st.PopinTotal.Frames++;
}

inline PopinStats Take_Popin_Window()
{
	MAIN_THREAD_ASSERT("FrameProf::Take_Popin_Window");
	State & st = Get();
	PopinStats out = st.PopinWindow;
	unsigned long long const live = st.PopinWindow.TexHandlesLive;
	st.PopinWindow = PopinStats{};
	st.PopinWindow.TexHandlesLive = live;
	st.PopinWindow.TexHandlesLiveMax = live;
	return out;
}

inline PopinStats Total_Popin()
{
	MAIN_THREAD_ASSERT("FrameProf::Total_Popin");
	return Get().PopinTotal;
}

inline void Reset_Popin()
{
	MAIN_THREAD_ASSERT("FrameProf::Reset_Popin");
	State & st = Get();
	st.PopinWindow = PopinStats{};
	st.PopinTotal = PopinStats{};
}

inline bool Is_Active() { State const & st = Get(); return st.On || st.Live; }
inline void Set_Live(bool on) { Get().Live = on; }

inline double Ms_Since(Clock::time_point const & t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

// Processor time the calling thread has used, in ticks of the time stamp counter. Unlike the clock it stands still while
// another program has the processor.
inline unsigned long long Thread_Cycles()
{
	ULONG64 cycles = 0;
	QueryThreadCycleTime(GetCurrentThread(), &cycles);
	return cycles;
}

// The counter's rate is measured from the first call on, so call it once well before the first stretch to be timed.
inline double Cycles_To_Ms(unsigned long long cycles)
{
	static Clock::time_point const began = Clock::now();
	static unsigned long long const first = __rdtsc();
	double const ms = Ms_Since(began);
	return (ms > 1.0) ? static_cast<double>(cycles) * ms / static_cast<double>(__rdtsc() - first) : 0.0;
}

// The clock while the profiler is on, the epoch otherwise, so a stretch timed with Add_Since reads
// no clock at all when it is off.
inline Clock::time_point Now() { return Is_Active() ? Clock::now() : Clock::time_point(); }

inline void Add(Stage s, double ms)
{
	MAIN_THREAD_ASSERT("FrameProf::Add");
	State & st = Get();
	if (s >= S_V_View_Jumped && s <= S_V_Invisible_3D) {
		Record_Popin(st, s, ms);
	}
	if (st.On || st.Live) {
		if (s == S_V_Mesh_Miss_Wait_Max) {
			if (ms > st.Cur[s]) {
				st.Cur[s] = ms;
			}
		} else if (s == S_V_Tex_Handles_Live) {
			st.Cur[s] = ms;
		} else {
			st.Cur[s] += ms;
		}
		st.CurCalls[s]++;
	}
}

inline void Max(Stage s, double value)
{
	MAIN_THREAD_ASSERT("FrameProf::Max");
	State & st = Get();
	if (s >= S_V_View_Jumped && s <= S_V_Invisible_3D) {
		Record_Popin(st, s, value);
	}
	if (st.On || st.Live) {
		if (value > st.Cur[s]) {
			st.Cur[s] = value;
		}
		st.CurCalls[s]++;
	}
}

inline void Set(Stage s, double value)
{
	MAIN_THREAD_ASSERT("FrameProf::Set");
	State & st = Get();
	if (s >= S_V_View_Jumped && s <= S_V_Invisible_3D) {
		Record_Popin(st, s, value);
	}
	if (st.On || st.Live) {
		st.Cur[s] = value;
		st.CurCalls[s]++;
	}
}

inline void Add_Since(Stage s, Clock::time_point const & t)
{
	if (Is_Active()) {
		Add(s, Ms_Since(t));
	}
}

struct Scope {
	Stage S;
	Clock::time_point T;
	bool Live;
	explicit Scope(Stage s) : S(s), T(), Live(Is_Active()) { if (Live) T = Clock::now(); }
	~Scope() { if (Live) Add(S, Ms_Since(T)); }
	Scope(Scope const &) = delete;
	Scope & operator=(Scope const &) = delete;
};

// Time since the previous mark, filed under the label of the phase that just ended. Off until
// Load_Begin, which the scenario loader calls.
inline void Load_Begin()
{
	MAIN_THREAD_ASSERT("FrameProf::Load_Begin");
	State & st = Get();
	st.LoadOn = true;
	st.LoadPhases.clear();
	st.LoadLast = Clock::now();
}

inline void Load_Mark(char const * ended_phase)
{
	MAIN_THREAD_ASSERT("FrameProf::Load_Mark");
	State & st = Get();
	if (!st.LoadOn) {
		return;
	}
	Clock::time_point const now = Clock::now();
	st.LoadPhases.emplace_back(ended_phase, std::chrono::duration<double, std::milli>(now - st.LoadLast).count());
	st.LoadLast = now;
}

// Ends the load that Load_Begin began: its phases in one line, for the log.
inline std::string Load_End()
{
	MAIN_THREAD_ASSERT("FrameProf::Load_End");
	State & st = Get();
	st.LoadOn = false;
	double total = 0.0;
	std::string line;
	for (auto const & phase : st.LoadPhases) {
		total += phase.second;
		if (phase.second >= 10.0) {
			line += ", " + phase.first + " " + std::to_string((int)phase.second);
		}
	}
	return(std::to_string((int)total) + " ms" + line);
}

// Times a stretch with Stop(stage), for code where a scope block would not fit.
struct Mark {
	Clock::time_point T;
	bool Live;
	Mark() : T(), Live(Is_Active()) { if (Live) T = Clock::now(); }
	void Stop(Stage s) { if (Live) { Add(s, Ms_Since(T)); Live = false; } }
};

inline void Dump()
{
	State & st = Get();
	if (!st.On || st.Rows.empty() || st.Path.empty()) {
		return;
	}
	FILE * f = fopen(st.Path.c_str(), "w");
	if (f == nullptr) {
		return;
	}
	size_t const n = st.Rows.size();
	size_t const warm = std::min<size_t>(300, n / 4);
	size_t const m = n - warm;
	fprintf(f, "FRAMEPROF iterations=%zu warmup_skipped=%zu steady=%zu %s\n", n, warm, m, st.Note.c_str());
	// Steady-state summary: per-iteration mean, p50, p99 and max; per-call mean; calls per iteration.
	fprintf(f, "stage,iter_mean_ms,iter_p50_ms,iter_p99_ms,iter_max_ms,call_mean_ms,calls_per_iter,pct_of_interval\n");
	double interval_sum = 0.0;
	for (size_t i = warm; i < n; ++i) {
		interval_sum += st.Interval[i];
	}
	std::vector<float> v(m);
	for (int s = 0; s < S_Count; ++s) {
		double sum = 0.0;
		double calls = 0.0;
		for (size_t i = warm; i < n; ++i) {
			v[i - warm] = st.Rows[i][s];
			sum += st.Rows[i][s];
			calls += st.Calls[i * S_Count + s];
		}
		std::sort(v.begin(), v.end());
		fprintf(f, "%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.1f\n", Names[s], sum / m, v[m / 2], v[std::min(m - 1, m * 99 / 100)], v[m - 1],
			calls > 0 ? sum / calls : 0.0, calls / m, interval_sum > 0 ? 100.0 * sum / interval_sum : 0.0);
	}
	{
		for (size_t i = warm; i < n; ++i) {
			v[i - warm] = st.Interval[i];
		}
		std::sort(v.begin(), v.end());
		fprintf(f, "interval,%.4f,%.4f,%.4f,%.4f,0,0,100.0\n", interval_sum / m, v[m / 2], v[std::min(m - 1, m * 99 / 100)], v[m - 1]);
	}
	// Worst steady iterations by body time, with every stage.
	std::vector<size_t> idx;
	for (size_t i = warm; i < n; ++i) {
		idx.push_back(i);
	}
	std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return st.Rows[a][S_Body] > st.Rows[b][S_Body]; });
	fprintf(f, "worst_iterations (by body ms)\n");
	for (size_t k = 0; k < std::min<size_t>(5, idx.size()); ++k) {
		size_t const i = idx[k];
		fprintf(f, "iter=%zu frame=%d interval=%.3f", i, st.Frames[i], st.Interval[i]);
		for (int s = 0; s < S_Count; ++s) {
			fprintf(f, " %s=%.3f", Names[s], st.Rows[i][s]);
		}
		fprintf(f, "\n");
	}
	if (!st.LoadPhases.empty()) {
		double total = 0.0;
		fprintf(f, "load_phases\nphase,ms\n");
		for (auto const & phase : st.LoadPhases) {
			fprintf(f, "%s,%.3f\n", phase.first.c_str(), phase.second);
			total += phase.second;
		}
		fprintf(f, "load_total,%.3f\n", total);
	}
	fprintf(f, "csv\niter,frame,interval");
	for (int s = 0; s < S_Count; ++s) {
		fprintf(f, ",%s", Names[s]);
	}
	fprintf(f, "\n");
	for (size_t i = 0; i < n; ++i) {
		fprintf(f, "%zu,%d,%.3f", i, st.Frames[i], st.Interval[i]);
		for (int s = 0; s < S_Count; ++s) {
			fprintf(f, ",%.3f", st.Rows[i][s]);
		}
		fprintf(f, "\n");
	}
	fclose(f);
}

struct AtExit {
	~AtExit() { Dump(); }
};

inline void Enable(char const * note)
{
	MAIN_THREAD_ASSERT("FrameProf::Enable");
	State & st = Get();
	if (st.On) {
		return;
	}
	char exe[MAX_PATH] = {};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string dir(exe);
	size_t const cut = dir.find_last_of("\\/");
	dir = (cut == std::string::npos) ? std::string() : dir.substr(0, cut + 1);
	st.Path = dir + "Debug\\FRAMEPROF.TXT";
	st.Note = note;
	st.Rows.reserve(8192);
	st.Calls.reserve(8192 * S_Count);
	st.On = true;
	static AtExit at_exit;
}

inline void Begin_Iteration(int frame)
{
	MAIN_THREAD_ASSERT("FrameProf::Begin_Iteration");
	State & st = Get();
	if (!st.On && !st.Live) {
		return;
	}
	st.Cur.fill(0.0);
	st.CurCalls.fill(0);
	if (!st.On) {
		return;
	}
	auto const now = Clock::now();
	st.Interval.push_back(st.HaveLast ? static_cast<float>(std::chrono::duration<double, std::milli>(now - st.LastBegin).count()) : 0.0f);
	st.LastBegin = now;
	st.HaveLast = true;
	st.Frames.push_back(frame);
}

inline void End_Iteration()
{
	MAIN_THREAD_ASSERT("FrameProf::End_Iteration");
	State & st = Get();
	if (!st.On || st.Interval.size() != st.Frames.size() || st.Interval.size() == st.Rows.size()) {
		return;
	}
	Row r;
	for (int s = 0; s < S_Count; ++s) {
		r[s] = static_cast<float>(st.Cur[s]);
		st.Calls.push_back(st.CurCalls[s]);
	}
	st.Rows.push_back(r);
	// Not while it runs: writing the file takes as long as ten pictures. What a crash leaves is the log.
}

}	// namespace FrameProf
