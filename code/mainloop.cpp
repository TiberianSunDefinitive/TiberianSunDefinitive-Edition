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

#include "always.h"

#include "mainloop.h"
#include "sidebar.h"
#include "bgfxbackend.h"
#include "renderinterp.h"
#include "frameprof.h"
#include "perfmon.h"
#include "observerzoom.h"
#include "fpscamera.h"

#include "_bench.h"
#include "_command.h"
#include "_keyboar.h"
#include "_logic.h"
#include "_map.h"
#include "_palette.h"
#include "_rules.h"
#include "_surface.h"
#include "ailog.h"
#include "_tactica.h"
#include "_timer.h"
#include "_xmouse.h"
#include "beacon.h"
#include "buildplan.h"
#include "dropmode.h"
#include "flare.h"
#include "ordermode.h"
#include "scoutorder.h"
#include "bench.h"
#include "chat.h"
#include "cheats.h"
#include "command.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "debug.h"
#include "dialog.h"
#include "dsaudio.h"
#include "dsurface.h"
#include "fog.h"
#include "globals.h"
#include "liveplay.h"
#include "goptions.h"
#include "hud.h"
#include "ion.h"
#include "ipxmgr.h"
#include "keyhold.h"
#include "language/language.h"
#include "logic.h"
#include "misc.h"
#include "mpscore.h"
#include "msgbox.h"
#include "msgloop.h"
#include "overlayhost.h"
#include "mstimer.h"
#include "netdlg.h"
#include "pcx.h"
#include "queue.h"
#include "renderjobs.h"
#include "rules.h"
#include "savemgr.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shellscore.h"
#include "playstats.h"
#include "previewfilm.h"
#include "achievements.h"
#include "shroudfx.h"
#include "spawner.h"
#include "themeplan.h"
#include "viewdiag.h"
#include "vfxdemo.h"
#include "benchplay.h"
#include "wildbench.h"
#include "menuprobe.h"
#include "shellholo.h"
#include "connect.h"
#include "stats.h"
#include "stimer.h"
#include "surface.h"
#include "tactical.h"
#include "taunt.h"
#include "theme.h"
#include "timer.h"
#include "tracker.h"
#include "moveprev.h"
#include "wdtchallengectl.h"

#include "bench.hh"
#include "special.hh"

#include <algorithm>

//
// Special module globals for recording and playback
//
int TeamEvent = 0;			// 0 = no event, 1,2,3 = team event type
int TeamNumber = 0;			// which team was selected? (1-9)

void Message_Input(KeyNumType &input);
void Sync_Delay(void);
void Multiplayer_Debug_Print(bool noframecheck);
static void Do_Record_Playback(void);

// The length of the tick being run in milliseconds, for RenderInterp; zero when ticks are not paced.
static double _TickMs = 0.0;

static LONGLONG _LastRenderCount = 0;


static LONGLONG Pace_Now(void)
{
	LARGE_INTEGER count;
	QueryPerformanceCounter(&count);
	return(count.QuadPart);
}


static double Pace_Counts_Per_Ms(void)
{
	static double _counts = 0.0;
	if (_counts <= 0.0) {
		LARGE_INTEGER freq;
		QueryPerformanceFrequency(&freq);
		_counts = static_cast<double>(freq.QuadPart) / 1000.0;
	}
	return(_counts);
}


/// <summary>
/// Fetches the shortest time between frames drawn while waiting for the next tick.
/// [Video] RenderFPS sets the rate; zero or less follows the display's refresh rate, or 60 Hz
/// when that cannot be read.
/// </summary>
/// <returns>Returns with the frame interval in milliseconds.</returns>
static double Render_Interval_Ms(void)
{
	static int _setting = -1;
	static double _interval = 1000.0 / 60.0;

	if (_setting != Options.RenderFPS) {
		_setting = Options.RenderFPS;
		int fps = _setting;
		if (fps <= 0) {
			DEVMODE mode;
			memset(&mode, 0, sizeof(mode));
			mode.dmSize = sizeof(mode);
			fps = 60;
			if (EnumDisplaySettings(NULL, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1) {
				fps = static_cast<int>(mode.dmDisplayFrequency);
			}
		}
		_interval = 1000.0 / static_cast<double>(std::max(fps, 1));
	}
	return(_interval);
}


static void Render_Pace_Mark(void)
{
	_LastRenderCount = Pace_Now();
}


// Is it time to draw another frame between ticks? Marks the frame as drawn if so.
static bool Render_Pace_Due(void)
{
	LONGLONG now = Pace_Now();
	if (static_cast<double>(now - _LastRenderCount) / Pace_Counts_Per_Ms() >= Render_Interval_Ms()) {
		_LastRenderCount = now;
		return(true);
	}
	return(false);
}


// Gives Sleep(1) a one millisecond resolution for the rest of the run, and opts out of Windows 11 timer throttling.
static void Pace_Timer_Resolution(void)
{
	static bool _done = false;
	if (!_done) {
		using SetProcessInfoFn = BOOL (WINAPI *)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);
		static SetProcessInfoFn set_info = reinterpret_cast<SetProcessInfoFn>(
			GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessInformation"));
		if (set_info != NULL) {
			#ifndef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
			#define PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION 0x4
			#endif
			PROCESS_POWER_THROTTLING_STATE state = {};
			state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
			state.ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
			state.StateMask = 0;
			set_info(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state));
		}
		timeBeginPeriod(1);
		_done = true;
	}
}


bool Stall_Render_Due(void)
{
	Pace_Timer_Resolution();
	return(Render_Pace_Due());
}


/*
 * Where the camera zoom changes what a frame costs, single player ticks keep their own schedule
 * at every speed, and a frame slower than a tick lets several ticks run before the next one is
 * drawn. Fastest has no tick length of its own: 140 is above every 1x Fastest window in the
 * 0.2.24 logs (136 at most).
 */
static double const FASTEST_TICKS_PER_SECOND = 140.0;
static int const PACED_TICKS_PER_DRAW = 4;
static double const PACED_MAX_BEHIND_MS = 250.0;

static bool _ZoomPaced = false;
static LONGLONG _PacedDue = 0;
static int _PacedUndrawn = 0;


// Local pacing only: replays, benchmark runs and network games keep their own pacing.
static bool Zoom_Paced(void)
{
	return((Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH)
		&& !Session.Play && Spawner_Benchmark_Frames() <= 0 && Observer_Zoom_Allowed());
}


// SystemTimerClass, which times the unpaced speeds 1 to 6, counts 16 ms, so speed 1 stays 62.5 ticks a second.
static double Paced_Tick_Ms(void)
{
	return((Options.GameSpeed > 0) ? Options.GameSpeed * 16.0 : 1000.0 / FASTEST_TICKS_PER_SECOND);
}


// Should the tick about to run be drawn first? False while the paced schedule is a tick behind.
static bool Paced_Draw_Due(void)
{
	// The preview recorder draws every picture itself.
	if (PreviewFilm::Running) {
		return(false);
	}
	int const every = Viewdiag_Draw_Every();
	if (every > 1) {
		return((Frame % every) == 0 || (Frame & 127) == 0);
	}
	// Every 128th tick is drawn: the BENCH window lines are written by that draw.
	if (!_ZoomPaced || _PacedDue == 0 || (Frame & 127) == 0) {
		_PacedUndrawn = 0;
		return(true);
	}
	double const late_ms = static_cast<double>(Pace_Now() - _PacedDue) / Pace_Counts_Per_Ms();
	if (late_ms >= _TickMs && late_ms <= PACED_MAX_BEHIND_MS && _PacedUndrawn < PACED_TICKS_PER_DRAW - 1) {
		_PacedUndrawn++;
		return(false);
	}
	_PacedUndrawn = 0;
	return(true);
}


/// <summary>
/// Captures the visible screen to a movie sequence.
/// This routine grabs the client area of the game window into an off screen surface
/// each time it is called, and when the sequence is full it writes the whole thing out
/// as numbered PCX files. It is a debugging aid and does nothing unless motion capture
/// has been switched on.
/// </summary>
/// <remarks>Call this routine once per frame -- one call captures one frame of the
/// sequence.</remarks>
void Motion_Capture(void)
{
	if (Debug_MotionCapture) {
		static Surface ** _array = NULL;
		static int _sequence = 0;
		static int _seqsize = Rule->MovieTime * TICKS_PER_MINUTE;

		if (_array == NULL) {
			_array = new Surface * [_seqsize];
			memset(_array, '\0', _seqsize * sizeof(Surface*));
		}

		if (_array == NULL) {
			Debug_MotionCapture = false;
		}

		Rect rect = VisibleSurface->Get_Rect();

		/// Compensate for screen shake
		if (Map.ScreenX != 0 || Map.ScreenY != 0) {
			if (Map.ScreenX > 0) {
				rect.X += Map.ScreenX;
				rect.Width -= Map.ScreenX;
			} else if (Map.ScreenX < 0) {
				rect.Width += Map.ScreenX;
			}
			if (Map.ScreenY > 0) {
				rect.Y += Map.ScreenY;
				rect.Height -= Map.ScreenY;
			} else if (Map.ScreenY < 0) {
				rect.Height += Map.ScreenY;
			}
		}

		if (_sequence < _seqsize) {
			if (_array[_sequence] == NULL) {
				_array[_sequence] = new BSurface(rect.Width, rect.Height, 2);
			}

			if (_array[_sequence] != NULL) {
				_array[_sequence]->Blit_From(Rect(0, 0, rect.Width, rect.Height), *VisibleSurface, rect);
			}
			_sequence++;

		} else {
			Debug_MotionCapture = false;

			DSurface temp_page(rect.Width, rect.Height);

			for (int index = 0; index < _sequence; index++) {
				char filename[30];
				sprintf(filename, "cap%04d.pcx", index);
				CCFileClass file(filename);
				temp_page.Blit_From(*_array[index], false, true);
				Write_PCX_File(file, temp_page, & GamePalette);
			}

			_sequence = 0;
		}
	}
}


/// <summary>
/// Handles the game losing the input focus.
/// This routine parks the main loop while another application holds the focus, pumping
/// the Windows message queue so that the game can be restored. A network game cannot
/// afford to stall, so it pumps the queue once and lets play carry on regardless.
/// </summary>
static void Check_For_Focus_Loss(void)
{
	while (!GameInFocus) {
		if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
			Sleep(500);
			Windows_Message_Handler();
		} else {
			Sleep(10);
			Windows_Message_Handler();
			break;
		}
	}
	return;
}

static bool Should_Render_Current_Frame(bool is_network_session)
{
	bool const visible = (MainWindow != NULL && IsWindowVisible(MainWindow) != FALSE);
	bool const minimized = (MainWindow != NULL && IsIconic(MainWindow) != FALSE);
	return(NetFocus_Should_Render(GameInFocus, is_network_session, visible, minimized));
}


bool InMainLoop = false;


// One drawn frame while the map editor holds time (liveplay.h): what Sync_Delay does between two ticks, and no tick after it.
static void Held_Pass(void)
{
	Pace_Timer_Resolution();
	Call_Back();
	while (GameInFocus && SpecialDialog == SDLG_NONE && !Render_Pace_Due()) {
		Sleep(1);
	}
	if (GameActive && GameInFocus && SpecialDialog == SDLG_NONE) {
		KeyNumType input = KN_NONE;
		int x, y;
		Map.Input(input, x, y);
		Keyboard_Process(input);

		// Main_Loop does both of these in every tick. The minimap takes no order while the flag is set; a release still
		// queued has to find it so.
		if (Keyboard->Check() == KN_NONE) {
			drag_select_aborted = false;
		}
		Session.Messages.Manage();
		TacticalMap->AI();
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		RenderJobs::Scope jobs;
		Map.Render();
	}
	Sleep(1);
}


/***********************************************************************************************
 * Main_Loop -- This is the main game loop (as a single loop).                                 *
 *                                                                                             *
 *    This function will perform one game loop.                                                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Should the game end?                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/01/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool Main_Loop(void)
{
	KeyNumType	input;					// Player input.
	int x;
	int y;
	int framedelay;

	//Mono_Set_Cursor(0,0);

	if (!GameActive) {return(!GameActive);}

	// A background test run that has been closed ends the game here, as a benchmark ends itself.
	if (Spawner_Background_Quit()) {
		DebugString("BENCH_ABORTED frame=%d (closed)\n", static_cast<int>(Frame));
		GameActive = false;
		return(true);
	}

	InMainLoop = true;

	/*
	**	Call the focus loss handler
	*/
	#if 0
	Check_For_Focus_Loss();
	#else
	bool const solo_focus_pause = (!GameInFocus || Overlay_Wants_Pause())
		&& (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH)
		&& Scen != NULL && Scen->ElapsedTimer.Is_Active();
	if (solo_focus_pause) {
		Scen->ElapsedTimer.Stop();
	}
	while (!GameInFocus || (Overlay_Wants_Pause() && (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH))) {
		if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
			Sleep(16);
			Windows_Message_Handler();
		} else {
			Windows_Message_Handler();
			break;
		}
	}
	if (solo_focus_pause && Scen != NULL) {
		Scen->ElapsedTimer.Start();
	}
	#endif

	if (LivePlay::Active() && LivePlay::Hold_Tick()) {
		if (GameActive) {
			Held_Pass();
		}
		InMainLoop = false;
		return !GameActive;
	}

	/*
	**	Sync-bug trapping code
	*/
	if (Frame >= Session.TrapFrame) {
		Session.Trap_Object();
	}

	//
	// Initialize our AI processing timer
	//
	Session.ProcessTimer = timeGetTime();/// TickCount;

	if (Session.TrapCheckHeap) {
		Debug_Trap_Check_Heap = true;
	}

#ifdef _DEBUG

	/*
	**	Update the running status debug display.
	*/
	Self_Regulate();
#endif

	BStart(BENCH_GAME_FRAME);
	PerfMon::Register_Main_Thread();
	static int s_last_perf_frame = -1;
	if (s_last_perf_frame < 0 || Frame < s_last_perf_frame || (Frame == 0 && s_last_perf_frame != 0)) {
		PerfMon::On_Match_Start(Scen != NULL ? Scen->ScenarioName : "");
	}
	s_last_perf_frame = Frame;
	FrameProf::Set_Live(PerfMon::Wants_Live_Stage_Prof());
	if (Spawner_Benchmark_Frames() > 0) {
		FrameProf::Enable("GPU world view profile");
	}
	FrameProf::Begin_Iteration(Frame);
	FrameProf::Clock::time_point const prof_body = FrameProf::Now();
	unsigned long long const cpu_body = FrameProf::Is_Active() ? FrameProf::Thread_Cycles() : 0;
	FrameProf::Clock::time_point prof_at = prof_body;

	/*
	**	If there is no theme playing, but it looks like one is required, then start one
	**	playing. This is usually the symptom of there being no transition score.
	*/
	if (Audio_Available() && ThemePlan::Should_Auto_Queue_Music(Theme.What_Is_Playing(), Theme.Queued_Song(), Theme.List_Ended())) {
		ThemeType const storm = IonStormClass::Is_Ion_Storm_Active() ? Theme.Playlist_Theme("IONSTORM") : THEME_NONE;
		Theme.Queue_Song(storm != THEME_NONE ? storm : THEME_PICK_ANOTHER);
	}

	/*
	**	Setup the timer so that the Main_Loop function processes at the correct rate.
	*/
	_ZoomPaced = false;
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH &&
		Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {

		//
		// In playback mode, run as fast as possible.
		//
		if (Session.Play) {
			FrameTimer = 0;
			_TickMs = 0.0;
		} else {
			framedelay = TIMER_SECOND / Session.DesiredFrameRate;
			FrameTimer = framedelay;
			framedelay = 1000 / Session.DesiredFrameRate;
			NetFrameTimer = framedelay;

			int worst_latency = 0;
			if (Session.Type == GAME_INTERNET) {
				for (int i = 0; i < Ipx.Num_Connections(); i++) {
					if (worst_latency < Session.PlayerLatency[i]) {
						worst_latency = Session.PlayerLatency[i];
					}
				}
				int const lead = worst_latency - static_cast<int>(Session.FrameSendRate);
				if (lead >= 1) {
					NetFrameTimer = NetFrameTimer + 3;
				}
			}

			// NetFrameTimer counts milliseconds and was set just above, so it still holds the whole tick.
			_TickMs = static_cast<double>(NetFrameTimer());
		}
	} else {
		FrameTimer = Options.GameSpeed;

		/*
		 * FrameTimer counts 60ths of a second. GameSpeed 0 leaves the simulation unpaced, with
		 * no frames drawn between ticks, so there is nothing to interpolate, unless Zoom_Paced
		 * puts every speed on its own schedule.
		 */
		_ZoomPaced = Zoom_Paced();
		if (_ZoomPaced) {
			_TickMs = Paced_Tick_Ms();
		} else {
			_TickMs = (Options.GameSpeed > 0) ? Options.GameSpeed * 1000.0 / TIMER_SECOND : 0.0;
		}
	}
	if (!_ZoomPaced) {
		_PacedDue = 0;
	}
	if (PreviewFilm::Running) {
		_TickMs = PreviewFilm::Tick_Ms();
	}
	RenderInterp::Mark_Tick_Start();

	/*
	**	Update the display, unless we're inside a dialog.
	*/
	if (!Session.Play) {
		bool const is_network_session = (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH);
		if (SpecialDialog == SDLG_NONE && Should_Render_Current_Frame(is_network_session)) {
			if (NetFocus_Accept_Input(GameInFocus)) {
				Map.Input(input, x, y);

				/*
				 * A benchmark run takes no keys, so a stray press cannot steer it; Escape ends it.
				 */
				if (input && Spawner_Benchmark_Frames() > 0 && !KeyHold_Probe_Lets_Through((unsigned)input)) {
					KeyNumType plain = KeyNumType(input & ~(WWKEY_SHIFT_BIT|WWKEY_ALT_BIT|WWKEY_CTRL_BIT|WWKEY_VK_BIT));
					if (plain == KN_ESC) {
						DebugString("BENCH_ABORTED frame=%d (Escape)\n", static_cast<int>(Frame));
						GameActive = false;
					}
					input = KN_NONE;
				}

				if (input) {
					Keyboard_Process(input);
				}
			}
			if (Session.ShowInternetDebug) {
				Multiplayer_Debug_Print(false);
			}
			if ((Frame & 7) == 7 && Session.Type == GAME_INTERNET) {
				Ipx.Store_Stats();
			}
			Update_Fogged_Objects();
			FrameProf::Add_Since(FrameProf::S_Input, prof_at);
			if (Paced_Draw_Due() || ScreenCapture_Wants_Render()) {
				FrameProf::Scope prof_render(FrameProf::S_Map_Render);
				RenderJobs::Scope jobs;
				Render_Pace_Mark();
				if (VfxDemo::FilmSamples > 1) {
					for (int i = 0; i < VfxDemo::FilmSamples; ++i) {
						VfxDemo::Film_Sample(i);
						Map.Render();
					}
				} else {
					Map.Render();
				}
			}
		}
	}

	drag_select_aborted = false;

	/*
	**	Save map's position & selected objects, if we're recording the game.
	*/
	if (Session.Record || Session.Play) {
		Do_Record_Playback();
	}

	/*
	**	Sort the map's ground layer by y-coordinate value.  This is done
	**	outside the IsToRedraw check, for the purposes of game sync'ing
	**	between machines; this way, all machines will sort the Map's
	**	layer in the same way, and any processing done that's based on
	**	the order of this layer will remain in sync.
	*/
	DisplayClass::Layer[LAYER_GROUND].Sort();

	/*
	**	AI logic operations are performed here.
	*/
	FrameProf::Clock::time_point const prof_sim = FrameProf::Now();
	unsigned long long const cpu_sim = FrameProf::Is_Active() ? FrameProf::Thread_Cycles() : 0;
	Logic.AI();
	FrameProf::Add_Since(FrameProf::S_Sim_Ai, prof_sim);
	prof_at = FrameProf::Now();

	/*
	**	Manage the inter-player message list.  If Manage() returns true, it means
	**	a message has expired & been removed, and the entire map must be updated.
	*/
	Session.Messages.Manage();

	//
	// Measure how long it took to process the AI
	//
	Session.ProcessTicks += std::min<int>(1000, (timeGetTime() - Session.ProcessTimer)); // (TickCount - Session.ProcessTimer)
	Session.ProcessFrames++;

	// The options screen's cheats reach the match as a recorded event.
	Cheats::Request_From_Options();

	// Orbital Drop: launches the first wave by itself where the pre-match bay cannot be shown.
	Drop_Bay_Request_Ready();

	// The Scout order sends its units' next legs, as ordinary move events, before the frame's events go out.
	Scout_Order_AI();

	/*
	**	Process all commands that are ready to be processed.
	*/
	Queue_AI();
	FrameProf::Add_Since(FrameProf::S_Sim_Queue, prof_at);

	prof_at = FrameProf::Now();
	Call_Back();
	FrameProf::Add_Since(FrameProf::S_Sim_Callback, prof_at);
	prof_at = FrameProf::Now();

	int const bench_frames = Spawner_Benchmark_Frames();
	static unsigned int bench_start_time = 0;
	static int bench_start_frame = 0;
	unsigned int const bench_now = (bench_frames > 0) ? timeGetTime() : 0;
	if (bench_frames > 0 && bench_start_time == 0) {
		bench_start_time = bench_now;
		bench_start_frame = Frame;
	}

	bool done = false;
	if (LivePlay::Active()) LivePlay::Check_Outcome();
	if (PlayerWins || PlayerLoses || PlayerRestarts || PlayerAborts) {
		Unlock_Scenario_Input();
		AI_Log_Match_End();
		PerfMon::On_Match_End();
		s_last_perf_frame = -1;

		/*
		**	Check for player wins or loses according to global event flag.
		*/
		if (PlayerWins || PlayerLoses) {
			bool const won = PlayerWins;
			if (bench_frames > 0) {
				unsigned int elapsed = bench_now - bench_start_time;
				double avgfps = elapsed > 0 ? (double)(Frame - bench_start_frame) * 1000.0 / (double)elapsed : 0.0;
				DebugString("BENCH_DONE frames=%d avgfps=%.2f elapsed_ms=%u ended=%s\n",
					Frame, avgfps, elapsed, won ? "campaign_win" : "campaign_loss");
				Benchplay_Log_Memory("end");
				if (Spawner_Frame_Checksum()) {
					Net_Bundle_Log("end");
				}
				PlayerWins = false;
				PlayerLoses = false;
				PlayerRestarts = false;
				PlayerAborts = false;
				GameActive = false;
				done = true;
			} else if (won) {
				if (Session.Type == GAME_INTERNET && !GameStatisticsPacketSent && !PlayerPtr->IsObserver) {
					if (WestwoodOnline_Tournament) {
						Session.SawGameCompletion = true;
					}
					Register_Game_End_Time();
					Send_Statistics_Packet();		// Player just won.
				}
				PlayerLoses = false;
				PlayerWins = false;
				PlayerRestarts = false;
				PlayerAborts = false;
				Do_Win();
				done = true;
			} else {
				if (Session.Type == GAME_INTERNET && !GameStatisticsPacketSent && !PlayerPtr->IsObserver) {
					if (WestwoodOnline_Tournament) {
						Session.SawGameCompletion = true;
					}
					Register_Game_End_Time();
					Send_Statistics_Packet();		// Player just lost.
				}
				PlayerWins = false;
				PlayerLoses = false;
				PlayerRestarts = false;
				PlayerAborts = false;
				Do_Lose();
				done = true;
			}
		}
	}

	if (!done) {
		if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH && TournamentTime > 0 && TournamentTimer == 0) {
			if (Single_Score_Presentation(PlayerPtr)) {
				PlayerPtr->Flag_To_Win();
			} else {
				PlayerPtr->Flag_To_Lose();
			}
		}

		if (PlayerRestarts) {
			PlayerWins = false;
			PlayerLoses = false;
			PlayerRestarts = false;
			PlayerAborts = false;
			Do_Restart();
			done = true;
		} else if (PlayerAborts) {
			PlayerWins = false;
			PlayerLoses = false;
			PlayerRestarts = false;
			PlayerAborts = false;
			Do_Abort();
			done = true;
		}
	}

	if (!done) {
		/*
		**	The frame logic has been completed. Increment the frame
		**	counter.
		*/
		Frame++;
		Shell_Score_Sample();
		// The normal unrated path rolls back achievement progress by rewriting the profile.
		// A sandbox never opens that record in the first place.
		if (!LivePlay::Active()) Achievements_Match_Sample();
		WDT_Challenge_Sample();
		Play_Stats_Arm();

		// Render-only record of where everything ended up; the simulation never reads it.
		RenderInterp::Capture(Frame, _TickMs);

#ifdef _DEBUG
		/*
		**	Is there a memory trasher altering the map??
		*/
		if (Debug_Check_Map) {
			if (!Map.Validate()) {
				if (WWMessageBox().Process (TXT_MAP_ERROR, TXT_STOP, TXT_CONTINUE)==0) {
					GameActive = 0;
				}
				Map.Validate();		// give debugger a chance to catch it
			}
		}
#endif

		Sync_Delay();
		Process_Deferred_Deletion();
		if (!LivePlay::Active()) SaveManager.Service();
		FrameProf::Add_Since(FrameProf::S_Sim_Tail, prof_at);

		/*
		 * A benchmark launch ends itself after the frames it asked for by clearing GameActive,
		 * so the loop returns without a score screen or dialog waiting on a click.
		 */
		Viewdiag_Tick();
		Benchplay_Tick();
		Wildbench_Tick();
		Menuprobe_Tick();
		Holo_Shot_Match_Tick();	// test only: HoloShotSet=p2cmatch (queue/w2/holopages-2520.md)
		Holo_Shot_Briefing_Tick();	// test only: HoloShotSet=s3001 (queue/w2/wave-3000.md)
		KeyHold_Tick();
		if (bench_frames > 0) {
			if (Frame >= bench_frames || Viewdiag_Play_Over()) {
				unsigned int elapsed = bench_now - bench_start_time;
				double avgfps = elapsed > 0 ? (double)(Frame - bench_start_frame) * 1000.0 / (double)elapsed : 0.0;
				DebugString("BENCH_DONE frames=%d avgfps=%.2f elapsed_ms=%u\n", Frame, avgfps, elapsed);
				Benchplay_Log_Memory("end");
				// A harness match that runs out of frames gets the match summary a decided match gets.
				AI_Log_Match_End();
				PerfMon::On_Match_End();
				s_last_perf_frame = -1;
				if (Spawner_Frame_Checksum()) {
					Net_Bundle_Log("end");
				}
				GameActive = false;
			}
		}
	}

	BEnd(BENCH_GAME_FRAME);
	FrameProf::Add_Since(FrameProf::S_Sim_Total, prof_sim);
	FrameProf::Add_Since(FrameProf::S_Body, prof_body);
	if (FrameProf::Is_Active()) {
		unsigned long long const cpu_now = FrameProf::Thread_Cycles();
		FrameProf::Add(FrameProf::S_Sim_Cpu, FrameProf::Cycles_To_Ms(cpu_now - cpu_sim));
		FrameProf::Add(FrameProf::S_Body_Cpu, FrameProf::Cycles_To_Ms(cpu_now - cpu_body));
	}
	if (PerfMon::Is_Active()) {
		PerfMon::SimTickInput pm_sim;
		pm_sim.SimFrame = Frame;
		pm_sim.TargetTickMs = _TickMs;
		pm_sim.StageCur = &FrameProf::Get().Cur;
		pm_sim.InfantryCount = Infantry.Count();
		pm_sim.UnitCount = Units.Count();
		pm_sim.BuildingCount = Buildings.Count();
		pm_sim.AircraftCount = Aircraft.Count();
		pm_sim.BulletCount = Bullets.Count();
		pm_sim.AnimCount = Anims.Count();
		pm_sim.ParticleCount = ParticleSystems.Count();
		pm_sim.EntitiesTotal = pm_sim.InfantryCount + pm_sim.UnitCount + pm_sim.BuildingCount
			+ pm_sim.AircraftCount + pm_sim.BulletCount + pm_sim.AnimCount + pm_sim.ParticleCount;
		pm_sim.ScenarioName = (Scen != NULL) ? Scen->ScenarioName : "";
		PerfMon::On_Sim_Tick(pm_sim);
	}
	FrameProf::End_Iteration();

	InMainLoop = false;

	return(!GameActive);
}


void Ingame_Menu_Dialog(void);

void Toggle_Visual_Mode(void)
{
}


/***********************************************************************************************
 * Handle_Keyboard -- Processes custom HUD navigation and tactical mode hotkeys.               *
 *                                                                                             *
 * INPUT:   input -- The keyboard input code.                                                  *
 *                                                                                             *
 * OUTPUT:  bool; Was the key handled?                                                         *
 *=============================================================================================*/
bool Handle_Keyboard(KeyNumType input)
{
	KeyNumType plain = KeyNumType(input & ~(WWKEY_SHIFT_BIT|WWKEY_ALT_BIT|WWKEY_CTRL_BIT|WWKEY_VK_BIT));

	if ((input & (WWKEY_CTRL_BIT | WWKEY_ALT_BIT)) == (WWKEY_CTRL_BIT | WWKEY_ALT_BIT) && !(input & WWKEY_SHIFT_BIT) && plain == KN_S) {
		ShroudFX_Toggle_Debug_Overlay();
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
		return true;
	}

	return false;
}


/***********************************************************************************************
 * Keyboard_Process -- Processes the tactical map input codes.                                 *
 *                                                                                             *
 *    This routine is used to process the input codes while the player                         *
 *    has the tactical map displayed. It handles all the keys that                             *
 *    are appropriate to that mode.                                                            *
 *                                                                                             *
 * INPUT:   input -- Input code as returned from Input_Num().                                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/21/1992 JLB : Created.                                                                 *
 *   07/04/1995 JLB : Handles team and map control hotkeys.                                    *
 *=============================================================================================*/
void Keyboard_Process(KeyNumType & input)
{
	/*
	**	Don't do anything if there is not keyboard event.
	*/
	if (input == KN_NONE) {
		return;
	}

	if (LivePlay::Search_Focused()) {
		int const code = int(input & 0xFF);
		if ((input & KN_BUTTON) == 0 && code != VK_LBUTTON && code != VK_RBUTTON && code != VK_MBUTTON) {
			if ((input & KN_RLSE_BIT) == 0) {
				LivePlay::Search_Key(input);
			}
			input = KN_NONE;
			return;
		}
	}

	// A scripted input lock blocks beacons, hotkeys and HUD modes; chat still runs and only
	// the bound "Options" command (or unbound Escape) may open the options menu.
	if (Scen != NULL && Scen->IsInputLocked && !LivePlay::Editing()) {
		Message_Input(input);
		if (input == KN_NONE) {
			return;
		}
		if (LivePlay::Active() && !Session.Messages.Is_Edit() && LivePlay::Take_Key(input)) {
			input = KN_NONE;
			return;
		}
		KeyNumType plain = KeyNumType(input & ~(WWKEY_SHIFT_BIT|WWKEY_ALT_BIT|WWKEY_CTRL_BIT|WWKEY_VK_BIT));
		const CommandClass * cmd = HotkeyCommands[input];
		const CommandClass * options_cmd = Find_Command("Options");
		bool const is_options = (cmd != NULL && cmd == options_cmd);
		if (InputLock_Should_Execute(true, cmd != NULL, is_options, plain == KN_ESC)) {
			if (is_options) {
				cmd->Execute();
			} else {
				Queue_Options();
			}
		}
		input = KN_NONE;
		return;
	}

	/*
	**	FPS perspective view intercepts its modal navigation and exit keys before tactical commands.
	*/
	if (FpsCamera::Active() && !Session.Messages.Is_Edit() && FpsCamera::Handle_Key(input)) {
		input = KN_NONE;
		return;
	}

	/*
	**	Team beacons take their keys first: Escape, Delete and Enter while placing or holding
	**	one, and every key while a beacon's label is being typed (beacon.h).
	*/
	if (Beacon_Keyboard(input)) {
		input = KN_NONE;
		return;
	}

	// Escape leaves Orbital Drop landing zone mode (dropmode.h).
	if (Drop_LZ_Keyboard(input)) {
		input = KN_NONE;
		return;
	}
	if (Flare::Keyboard(input)) {
		input = KN_NONE;
		return;
	}

	/*
	**	Escape drops a held group move order (moveprev.h). It goes ahead of the order modes: a
	**	latched attack-move or reverse arms the preview too, and taking Escape for the mode first
	**	would leave the shown order to be given at the release.
	*/
	if (MovePreview::Keyboard(input)) {
		input = KN_NONE;
		return;
	}

	// Escape leaves a latched order mode such as attack-move (ordermode.h) before it opens the options.
	if (Order_Mode_Keyboard(input)) {
		input = KN_NONE;
		return;
	}

	// The map editor has a few keys of its own (liveplay.h), and those are never a command.
	if (LivePlay::Active() && !Session.Messages.Is_Edit() && LivePlay::Take_Key(input)) {
		input = KN_NONE;
		return;
	}

	/*
	**	A key bound to a taunt sends it here, ahead of the function keys a network game uses
	**	to open a line to one player (taunt.h).
	*/
	if (Taunt_Keyboard(input)) {
		input = KN_NONE;
		return;
	}

	/*
	**	For network, process user input for inter-player messages.
	*/
	Message_Input(input);

	if (input == KN_NONE) {
		return;
	}

	/*
	**	Process custom sidebar HUD tabs and tactical hotkeys.
	*/
	if (Handle_Keyboard(input)) {
		input = KN_NONE;
		return;
	}

	/*
	**	The VK_BIT must be stripped from the "plain" value of the key so that a comparison to
	**	KN_1, for example, will yield TRUE if in fact the "1" key was pressed.
	*/
	KeyNumType plain = KeyNumType(input & ~(WWKEY_SHIFT_BIT|WWKEY_ALT_BIT|WWKEY_CTRL_BIT|WWKEY_VK_BIT));
	KeyNumType key = KeyNumType(input /*& ~WWKEY_VK_BIT*/);

	const CommandClass * cmd = HotkeyCommands[key];

	if (cmd != NULL) {

		KeyHold_Note_Command((unsigned)key, cmd);
		cmd->Execute();

	} else {

		/*
		**	Brings up the options dialog box.
		*/
		if (plain == KN_ESC) {
			Queue_Options();
		}

#ifdef _DEBUG
		if (Debug_Flag) {
			switch (int(input)) {
				case int(int(KN_M) | int(KN_SHIFT_BIT)):
				case int(int(KN_M) | int(KN_ALT_BIT)):
				case int(int(KN_M) | int(KN_CTRL_BIT)):
					for (int h = 0; h < Houses.Count(); h++) {
						Houses[h]->Refund_Money(10000);
					}
					break;

				default:
					break;
			}
		}

		if (Debug_Playtest && input == (KN_W|KN_ALT_BIT)) {
			PlayerPtr->Blockage = false;
			PlayerPtr->Flag_To_Win();
		}

		if ((Debug_Flag || Debug_Playtest) && plain == KN_F4) {
			if (Session.Type == GAME_NORMAL) {
				Debug_Unshroud = (Debug_Unshroud == false);
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
		}

		if (Debug_Flag && input == KN_SLASH) {
			if (Session.Type != GAME_NORMAL) {
				SpecialDialog = SDLG_SPECIAL;
				input = KN_NONE;
			} else {
				Ingame_Menu_Dialog();
			}
		}

		if (input != 0 && Debug_Flag && input && (input & KN_RLSE_BIT) == 0) {
			Debug_Key(input);
		}
#endif

	}
}


/***********************************************************************************************
 * Sync_Delay -- Forces the game into a 15 FPS rate.                                           *
 *                                                                                             *
 *    This routine will wait until the timer for the current frame has expired before          *
 *    returning. It is called at the end of every game loop in order to force the game loop    *
 *    to run at a fixed rate.                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine will delay an amount of time according to the game speed setting.  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/04/1995 JLB : Created.                                                                 *
 *   03/06/1995 JLB : Fixed.                                                                   *
 *=============================================================================================*/
void Sync_Delay(void)
{
	/*
	**	Accumulate the number of 'spare' ticks that are frittered away here.
	*/
	SpareTicks += FrameTimer;

	/*
	 * Frames drawn while waiting are what RenderInterp fills in between ticks. They are held to
	 * [Video] RenderFPS, and the wait sleeps rather than spins. A single player benchmark run
	 * never waits, so it stays unpaced and draws once per tick, in Main_Loop.
	 */
	Pace_Timer_Resolution();
	bool benchmark = Spawner_Benchmark_Frames() > 0;

	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		while (NetFrameTimer) {
			Call_Back();
			if (SpecialDialog == SDLG_NONE && Should_Render_Current_Frame(true)) {
				if (NetFrameTimer > 10 && Render_Pace_Due()) {
					if (NetFocus_Accept_Input(GameInFocus)) {
						KeyNumType input = KN_NONE;
						int x, y;
						Map.Input(input, x, y);
						Keyboard_Process(input);
					}
					TacticalMap->AI();
					RenderJobs::Scope jobs;
					Map.Render();
				}
				if (!NetFrameTimer()) {
					break;
				}
			}
			Sleep(1);
		}
	} else if (_ZoomPaced) {
		// The next tick is due one tick after the last one was due, so a late tick is made up; far behind, the schedule restarts.
		double const counts_per_ms = Pace_Counts_Per_Ms();
		LONGLONG now = Pace_Now();
		if (_PacedDue == 0 || static_cast<double>(now - _PacedDue) / counts_per_ms > PACED_MAX_BEHIND_MS) {
			_PacedDue = now;
		}
		_PacedDue += static_cast<LONGLONG>(counts_per_ms * _TickMs);
		while (now < _PacedDue) {
			Call_Back();
			if (SpecialDialog == SDLG_NONE && GameInFocus == true && Render_Pace_Due()) {
				KeyNumType input = KN_NONE;
				int x, y;
				Map.Input(input, x, y);
				Keyboard_Process(input);
				TacticalMap->AI();
				RenderJobs::Scope jobs;
				Map.Render();
			}
			now = Pace_Now();
			if (now < _PacedDue) {
				Sleep(1);
				now = Pace_Now();
			}
		}
	} else if (!benchmark) {
		while (FrameTimer) {
			Call_Back();
			if (SpecialDialog == SDLG_NONE && GameInFocus == true) {
				KeyNumType input = KN_NONE;
				int x, y;
				if (Render_Pace_Due()) {
					Map.Input(input, x, y);
					Keyboard_Process(input);
					TacticalMap->AI();
					RenderJobs::Scope jobs;
					Map.Render();
				}
				if (!FrameTimer) {
					break;
				}
			}
			if (GameInFocus || (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH)) {
				Sleep(1);
			} else {
				Sleep(16 * FrameTimer);
			}
		}
	}

	static CDTimerClass<SystemTimerClass> fps_timer;
	if (!fps_timer) {
		LastFramesPerSecond = FramesThisSecond;
		FramesThisSecond = 0;
		TotalFrames += LastFramesPerSecond;
		SecondsPassed++;
		if (TotalFrames > 0x7FFFFFFF) {
			TotalFrames = 0;
			SecondsPassed = 0;
		}
		fps_timer = TIMER_SECOND;
	}
}


/***********************************************************************************************
 * Message_Input -- allows inter-player message input processing                               *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      input      key value                                                                   *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/22/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
//#pragma off (unreferenced)
void Message_Input(KeyNumType &input)
{
	int rc;
	KeyNumType copy_input;

	/*
	**	Check keyboard input for a request to send a message.
	**	The 'to' argument for Add_Edit is prefixed to the message buffer; the
	**	message buffer is big enough for the 'to' field plus MAX_MESSAGE_LENGTH.
	**	To send the message, calling Get_Edit_Buf retrieves the buffer minus the
	**	'to' portion.  At the other end, the buffer allocated to display the
	**	message must be MAX_MESSAGE_LENGTH plus the size of "From: xxx (house)".
	*/
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH && input >= KN_F1 && input < (KN_F1 + Session.MaxPlayers) && !Session.Messages.Is_Edit()) {
		if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
			/*
			**	For a network game:
			**	F1-F7 = "To <name> (house):" (only allowed if we're not in ObiWan mode)
			**	F8 = "To All:"
			*/
			if (input==(KN_F1 + Session.MaxPlayers - 1)) {
				Chat_Begin(ChatScopeType::Everyone);
			} else if ((input - KN_F1) < Ipx.Num_Connections()) {
				Chat_Begin(ChatScopeType::Player, Ipx.Connection_ID(input - KN_F1));
			}
		}
	}

	/*
	**	Process message-system input; send the message out if RETURN is hit.
	*/
	copy_input = input;
	rc = Session.Messages.Input(input);

	/*
	**	If a single character has been added to an edit buffer, update the display.
	*/
	if (rc == 1 && Session.Type != GAME_NORMAL) {
		Map.Flag_To_Redraw();
	}

	/*
	**	If backspace was hit, redraw the map.  If the edit message was removed,
	**	the map must be force-drawn, since it won't be able to compute the
	**	cells to redraw; otherwise, let the map compute the cells to redraw,
	**	by not force-drawing it, but just setting the IsToRedraw bit.
	*/
	if (rc==2 && Session.Type != GAME_NORMAL) {
		if (copy_input==KN_ESC) {
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
		} else {
			Map.Flag_To_Redraw();
		}
	}

	/*
	**	Send a message
	*/
	if ((rc==3 || rc==4) && Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
			if (rc==3) {
				Chat_Send(Session.Messages.Get_Edit_Buf());
			} else {
				Chat_Send(Session.Messages.Get_Overflow_Buf());
				Session.Messages.Clear_Overflow_Buf();
			}
		}

		/*
		**	Tell the map to completely update itself, since a message is now missing.
		*/
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
}
//#pragma on (unreferenced)


/// <summary>
/// Draws the network statistics overlay.
/// This routine prints the frame counter, frame rate, latency and processing figures
/// across the bottom of the screen, and then lets the connection manager add its own
/// per-connection display. It is used while debugging a multiplayer game and does
/// nothing at all in a single player game.
/// </summary>
/// <param name="noframecheck">Should the display be drawn regardless of the frame
/// counter?</param>
void Multiplayer_Debug_Print(bool noframecheck)
{
	if (!noframecheck && (Frame & 7) != 7) {
		return;
	}

	if (Session.Type == GAME_NORMAL) {
		return;
	}

	Hide_Mouse();

	VisibleSurface->Fill_Rect(Rect(0, 400, 639, 80), 0);

	char buffer[256];

	sprintf(buffer, "Frame : %d", Frame);
	Fancy_Text_Print(buffer, *VisibleSurface, VisibleSurface->Get_Rect(), Point2D(0, 402), Fetch_Scheme_By_Name("Grey"), 0, (TextPrintType)(TPF_EFNT | TPF_NOSHADOW));

	sprintf(buffer, "FPS : %d", LastFramesPerSecond);
	Fancy_Text_Print(buffer, *VisibleSurface, VisibleSurface->Get_Rect(), Point2D(0, 410), Fetch_Scheme_By_Name("Grey"), 0, (TextPrintType)(TPF_EFNT | TPF_NOSHADOW));

	sprintf(buffer, "MaxAhead : %d", Session.MaxAhead);
	Fancy_Text_Print(buffer, *VisibleSurface, VisibleSurface->Get_Rect(), Point2D(0, 418), Fetch_Scheme_By_Name("Grey"), 0, (TextPrintType)(TPF_EFNT | TPF_NOSHADOW));

	sprintf(buffer, "Resp Time : %d ms", (int)(Ipx.Response_Time() * 1000) / TIMER_SECOND);
	Fancy_Text_Print(buffer, *VisibleSurface, VisibleSurface->Get_Rect(), Point2D(0, 426), Fetch_Scheme_By_Name("Grey"), 0, (TextPrintType)(TPF_EFNT | TPF_NOSHADOW));

	sprintf(buffer, "Req fps : %d", Session.DesiredFrameRate);
	Fancy_Text_Print(buffer, *VisibleSurface, VisibleSurface->Get_Rect(), Point2D(0, 434), Fetch_Scheme_By_Name("Grey"), 0, (TextPrintType)(TPF_EFNT | TPF_NOSHADOW));

	sprintf(buffer, "Process : %d", Session.Players[0]->Player.ProcessTime);
	Fancy_Text_Print(buffer, *VisibleSurface, VisibleSurface->Get_Rect(), Point2D(0, 442), Fetch_Scheme_By_Name("Grey"), 0, (TextPrintType)(TPF_EFNT | TPF_NOSHADOW));

	Ipx.Multiplayer_Debug_Print();

	Show_Mouse();
}


/***********************************************************************************************
 * Do_Record_Playback -- handles saving/loading map pos & current object                       *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/15/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
static void Do_Record_Playback(void)
{
	int count;
	int tgt;
	int i;
	Point2D coord;
	ObjectClass * obj;
	unsigned int sum;
	unsigned int sum2;
	unsigned int ltgt;

	/*
	**	Record a game
	*/
	if (Session.Record) {

		/*
		**	Save the map's location
		*/
		coord = TacticalMap->Get_Tactical_Position();
		Session.RecordFile.Write(&coord, sizeof(coord));

		/*
		**	Save the current object list count
		*/
		count = CurrentObject.Count();
		Session.RecordFile.Write(&count, sizeof(count));

		/*
		**	Save a CRC of the selected-object list.
		*/
		sum = 0;
		for (i = 0; i < count; i++) {
			ltgt = TargetClass(CurrentObject[i]).Encode();
			sum += ltgt;
		}
		Session.RecordFile.Write (&sum, sizeof(sum));

		/*
		**	Save all selected objects.
		*/
		for (i = 0; i < count; i++) {
			tgt = TargetClass(CurrentObject[i]).Encode();
			Session.RecordFile.Write (&tgt, sizeof(tgt));
		}

		//
		// Save team-selection and formation events
		//
		Session.RecordFile.Write (&TeamEvent, sizeof(TeamEvent));
		Session.RecordFile.Write (&TeamNumber, sizeof(TeamNumber));
		TeamEvent = 0;
		TeamNumber = 0;
	}

	/*
	**	Play back a game ("attract" mode)
	*/
	if (Session.Play) {

		/*
		**	Read & set the map's location.
		*/
		if (Session.RecordFile.Read(&coord, sizeof(coord))==sizeof(coord)) {
			TacticalMap->Set_Tactical_Position(coord);
		}

		if (Session.RecordFile.Read(&count, sizeof(count))==sizeof(count)) {
			/*
			**	Compute a CRC of the current object-selection list.
			*/
			sum = 0;
			for (i = 0; i < CurrentObject.Count(); i++) {
				ltgt = TargetClass(CurrentObject[i]).Encode();
				sum += ltgt;
			}

			/*
			**	Load the CRC of the objects on disk; if it doesn't match, select
			**	all objects as they're loaded.
			*/
			Session.RecordFile.Read (&sum2, sizeof(sum2));
			if (sum2 != sum) {
				Unselect_All();
			}

			AllowVoice = true;

			for (i = 0; i < count; i++) {
				if (Session.RecordFile.Read (&tgt, sizeof(tgt))==sizeof(tgt)) {
					TargetClass tmp;
					tmp.Decode(tgt);
					obj = tmp.As_Object();
					if (obj && (sum2 != sum)) {
						obj->Select();
						AllowVoice = false;
					}
				}
			}

			AllowVoice = true;

		}

		//
		// Save team-selection and formation events
		//
		Session.RecordFile.Read (&TeamEvent, sizeof(TeamEvent));
		Session.RecordFile.Read (&TeamNumber, sizeof(TeamNumber));

		/*
		**	The map isn't drawn in playback mode, so draw it here.
		*/
		Map.Flag_To_Redraw();
		Map.Render();
	}
}
