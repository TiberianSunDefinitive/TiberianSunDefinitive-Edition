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

#include "movie.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "captions.h"
#include "ccfile.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "gpumovie.h"
#include "globals.h"
#include "goptions.h"
#include "gscreen.h"
#include "movies.h"
#include "movieskip.h"
#include "moviestill.h"
#include "movieview.h"
#include "mp4movie.h"
#include "session.h"
#include "vector.h"
#include "vidscale.h"
#include "video.h"
#include "viewdiag.h"
#include "conquer.h"
#include "vqa.h"

#include "vq.hh"


/// <summary>
/// Completes a half filled interpolated palette table.
/// The interpolation table is symmetric, so only one triangle of it needs to be stored on
/// disk. Use this routine to mirror the stored half across the diagonal after loading.
/// </summary>
/// <param name="interpal">Pointer to the 256 by 256 interpolation table to complete.</param>
void Rebuild_Interpolated_Palette(unsigned char * interpal)
{
	for (int y=0; y<SIZE_OF_PALETTE - 1; y++) {
		for (int x=y+1; x<SIZE_OF_PALETTE; x++) {
			*(interpal + (y*SIZE_OF_PALETTE+x)) = *(interpal + (x*SIZE_OF_PALETTE+y));
		}
	}
}


unsigned char 	* InterpolatedPalettes[100];
BOOL				PalettesRead;
unsigned			PaletteCounter;


/***********************************************************************************************
 * Play_Movie -- Plays a VQ movie.                                                             *
 *                                                                                             *
 *    Use this routine to play a VQ movie. It will dispatch the specified movie to the         *
 *    VQ player. The routine will not return until the movie has finished playing.             *
 *                                                                                             *
 * INPUT:   name  -- The name of the movie file (sans ".VQA").                                 *
 *                                                                                             *
 *          theme -- The identifier for an optional theme that should be played in the         *
 *                   background while this VQ plays.                                           *
 *                                                                                             *
 *          clrscrn -- 'true' if to clear the screen when the movie is over                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/19/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
namespace {

std::vector<std::string> _MovieLog;

void Movie_Log_Add(char const * name)
{
	if (name == NULL || *name == '\0') return;
	if (!_MovieLog.empty() && stricmp(_MovieLog.back().c_str(), name) == 0) return;
	_MovieLog.push_back(name);
	if (_MovieLog.size() > 8) _MovieLog.erase(_MovieLog.begin());
}

}


std::vector<std::string> const & Movie_Log(void)
{
	return(_MovieLog);
}


void Movie_Log_Clear(void)
{
	_MovieLog.clear();
}


void Movie_Log_Set(std::vector<std::string> const & movies)
{
	_MovieLog = movies;
}


namespace {

// Receives colour mode 4 VQA frames for GPU reconstruction, restoration, and optional parity checks.
class MovieRawSink : public VqaRawSink
{
	public:
		void On_Raw_Frame(VqaRawFrame const & frame) override
		{
			GpuMovie_Submit(frame);
		}
};

MovieRawSink _MovieRawSink;
bool _ParityActive = false;
bool _ParityListRun = false;
bool _AllowSmall = false;

bool Movie_Parity_Exit_Wanted(void)
{
	static int setting = -1;
	if (setting < 0) {
		setting = ConfigINI.Get_Bool("Debug", "MovieParityExit", false) ? 1 : 0;
	}
	return(setting == 1);
}

static bool Movie_File_Available(char const * name)
{
	return(CCFileClass(name).Is_Available() || (!Movie_Parity_Wanted() && Mp4Movie_Available(name)));
}

static DSurface * Prepare_Offscreen_Surface(VQHandle * vqa)
{
	if (vqa == NULL || HiddenSurface == NULL) {
		return(NULL);
	}
	if (vqa->InitialRect.Width <= HiddenSurface->Get_Width() && vqa->InitialRect.Height <= HiddenSurface->Get_Height()) {
		return(NULL);
	}
	DSurface * offscreen = new DSurface(vqa->InitialRect.Width, vqa->InitialRect.Height);
	if (offscreen == NULL || offscreen->Bytes_Per_Pixel() <= 0) {
		delete offscreen;
		return(NULL);
	}
	vqa->DrawSurface = offscreen;
	vqa->VQA->Set_Draw_Buffer(NULL, offscreen->Stride() / offscreen->Bytes_Per_Pixel(), offscreen->Get_Height());
	return(offscreen);
}

}	// namespace


bool Movie_Is_Available(char const * name)
{
	if (name == NULL || name[0] == '\0') {
		return(false);
	}
	return(Movie_File_Available(name));
}


bool Movie_Parity_Wanted(void)
{
	static int setting = -1;
	if (setting < 0) {
		setting = ConfigINI.Get_Bool("Debug", "MovieParity", false) ? 1 : 0;
	}
	return(setting == 1);
}


void Movie_Allow_Small(bool allow)
{
	_AllowSmall = allow;
}


/// <summary>
/// Set while [Debug] MovieParityPlay plays several movies: only its own end exits the process.
/// </summary>
void Movie_Parity_List_Run(bool on)
{
	_ParityListRun = on;
}


/// <summary>
/// Lets bgfx finish the read-backs of a parity run, so the summary line reaches the log.
/// </summary>
void Movie_Parity_Drain(void)
{
	for (int i = 0; i < 600 && GpuMovie_Busy(); i++) {
		Video_Present();
		Sleep(5);
	}
}


/// <summary>
/// Ends the process after a parity run, the way the CRC trap does.
/// </summary>
void Movie_Parity_Exit(void)
{
	DebugString("[MOVIE_PARITY] exiting\n");
	Emergency_Exit();
	exit(EXIT_SUCCESS);
}


void Movie_Parity_Frame_Done(Surface & surface, Rect const & rect)
{
	if (!_ParityActive || surface.Bytes_Per_Pixel() != 2 || rect.Width <= 0 || rect.Height <= 0) {
		return;
	}

	uint16_t const * pixels = (uint16_t const *)surface.Lock(Point2D(rect.X, rect.Y));
	if (pixels != NULL) {
		GpuMovie_Parity_Frame(pixels, surface.Stride() / 2, rect.Width, rect.Height, DSurface::Get_Primary_Color_Mode() == COLORMODE_555);
		surface.Unlock();
	}
}


void Play_Movie(char const * name, ThemeType theme, bool clrscrn_after, bool stretch, bool clrscrn_before)
{
	// Outside a campaign, movies play only when the launch file asked for them.
	if (Session.Type != GAME_NORMAL && !Session.PlayMovies) {
		return;
	}

	// Opened ahead of the local skip and file tests so the other machines count this movie even if skipped or missing here.
	MovieSkip::Playback playback(name);

	if (Viewdiag_Skip_Movies() && !_ParityListRun) {
		DebugString("[VIEWDIAG] skip_movie name=%s\n", name != NULL ? name : "");
		return;
	}

	// Skip startup logos and intro movies cleanly when intro is disabled for instant launch
	if (name != NULL) {
		bool is_intro = (stricmp(name, "WWLOGO.VQA") == 0 || stricmp(name, "WWLOGO") == 0 ||
		                 stricmp(name, "STARTUP.VQA") == 0 || stricmp(name, "STARTUP") == 0 ||
		                 stricmp(name, "FS_TITLE.VQA") == 0 || stricmp(name, "FS_TITLE") == 0 ||
		                 stricmp(name, "EVA.VQA") == 0 || stricmp(name, "EVA") == 0);
		if (is_intro && Options.SkipIntro && !_ParityListRun) {
			return;
		}
	}

	if (!Movie_File_Available(name)) {
		DebugString("Movie %s is not available.\n", name);
		return;
	}

	Movie_Log_Add(name);
	Keyboard->Clear();

	VQHandle * vqa = Movie_Create(name, HiddenSurface, Rect(0,0,0,0), Rect(0,0,0,0), int(Options.SoundVolume * 255.0), 1);
	if (vqa == NULL) {
		DebugString("Movie %s could not be opened.\n", name);
	}

	if (vqa != NULL) {

		if (vqa->VQA->Get_VQA_Width() < 320 && vqa->VQA->Get_VQA_Height() < 200 && !Movie_Parity_Wanted() && !_AllowSmall) {
			Movie_Destroy(vqa);
			delete vqa;
			return;
		}

		DSurface * offscreen = Prepare_Offscreen_Surface(vqa);

		bool dostretch = (stretch == true && Options.StretchMovies == true);

		if (DSurface::AllowStretchBlits == true && dostretch == true && vqa->InitialRect.Is_Valid()) {
			vqa->StretchRect = Video_Calculate_FMV_Rect(vqa->InitialRect.Width, vqa->InitialRect.Height, VisibleRect.Width, VisibleRect.Height, Options.MovieShape);
			DebugString("Stretching movie %dx%d (%s) -> %dx%d at (%d, %d)\n",
				vqa->InitialRect.Width, vqa->InitialRect.Height,
				MovieView::Shape_Name(Options.MovieShape),
				vqa->StretchRect.Width, vqa->StretchRect.Height,
				vqa->StretchRect.X, vqa->StretchRect.Y);
		}

		/*
		**	Prepare to play a movie. First hide the mouse and stop any score that is playing.
		**	While the score (if any) is fading to silence, fade the palette to black as well.
		**	When the palette has finished fading, wait until the score has finished fading
		**	before launching the movie.
		*/
		// The screen around a movie that does not cover the display has to be cleared too.
		if (clrscrn_before || vqa->StretchRect != VisibleRect) {
			HiddenSurface->Fill(0);
			Update_Visible_Surface(HiddenSurface);
		}

		// The other machines wait for this one, so the movie runs on without the window's focus.
		if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
			vqa->VQA->Set_Pause_On_Focus_Loss(false);
		}

		// Full-screen GPU movie decoding, restoration, and presentation (colour mode 4 raw path
		// with RGBA fallback for MP4 replacements and legacy VQA modes).
		bool const is_vqa4 = !vqa->VQA->Is_Mp4() && vqa->VQA->Get_Desired_Color_Mode() == 4;
		bool const parity = Movie_Parity_Wanted() && !_ParityActive && is_vqa4;
		bool const gpu_movie = (Video_Movie_Available() || parity)
			&& GpuMovie_Begin(name, vqa->VQA->Get_VQA_Width(), vqa->VQA->Get_VQA_Height(), parity);
		if (gpu_movie && is_vqa4) {
			vqa->VQA->Set_Raw_Sink(&_MovieRawSink);
		}
		if (gpu_movie && parity) {
			_ParityActive = true;
		}
		if (gpu_movie) {
			Caption_Movie_Reset_Overlay();
			DebugString("[GPU_MOVIE] %s %dx%d -> %dx%d mode=%s filter=%s shape=%s\n",
				name != NULL ? name : "",
				vqa->VQA->Get_VQA_Width(), vqa->VQA->Get_VQA_Height(),
				vqa->StretchRect.Width, vqa->StretchRect.Height,
				is_vqa4 ? "vqa4" : "fallback",
				MovieView::Filter_Name(Options.MovieFilter),
				MovieView::Shape_Name(Options.MovieShape));
		}

		// The clearest frame is kept as the movie's still, for the mission briefing screen.
		Movie_Still_Begin(name);
		Movie_Play(vqa, true, theme, false);
		Movie_Still_End();

		if (gpu_movie) {
			Video_Movie_Stop();
			Caption_Movie_Reset_Overlay();
			if (parity) {
				_ParityActive = false;
			}
			vqa->VQA->Set_Raw_Sink(NULL);
			GpuMovie_End();
			if (parity && Movie_Parity_Exit_Wanted() && !_ParityListRun) {
				Movie_Parity_Drain();
				Movie_Parity_Exit();
			}
		}

		Movie_Destroy(vqa);
		delete vqa;
		delete offscreen;

		/*
		**	Presume that the screen is left in a garbage state as well as the palette
		**	being in an unknown condition. Recover from this by clearing the screen and
		**	forcing the palette to black.
		*/
		if (clrscrn_after == true) {
			HiddenSurface->Fill(0);
			Update_Visible_Surface(HiddenSurface);
		}

		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		Keyboard->Clear();
	}
}


/// <summary>
/// Plays a VQ movie with none of the usual trimmings.
/// This is the plain variant of Play_Movie -- the screen is blanked, the movie runs at the
/// default volume, and no stretching is attempted. A missing movie is quietly ignored.
/// </summary>
/// <param name="name">The name of the movie file, including the ".VQA" extension.</param>
/// <param name="theme">The optional theme to play behind the movie.</param>
void _Play_Movie(char const * name, ThemeType theme)
{
	// Skip startup logos and intro movies cleanly when intro is disabled for instant launch
	if (name != NULL) {
		bool is_intro = (stricmp(name, "WWLOGO.VQA") == 0 || stricmp(name, "WWLOGO") == 0 ||
		                 stricmp(name, "STARTUP.VQA") == 0 || stricmp(name, "STARTUP") == 0 ||
		                 stricmp(name, "FS_TITLE.VQA") == 0 || stricmp(name, "FS_TITLE") == 0 ||
		                 stricmp(name, "EVA.VQA") == 0 || stricmp(name, "EVA") == 0);
		if (is_intro && Options.SkipIntro) {
			return;
		}
	}

	bool notavailable = !Movie_File_Available(name);
	if (!notavailable) {
		HiddenSurface->Fill(0);
		Update_Visible_Surface(HiddenSurface);
		Keyboard->Clear();
		VQHandle * vqa = Movie_Create(name, HiddenSurface, Rect(0,0,0,0), Rect(0,0,0,0), -1, true);
		if (vqa != NULL) {
			DSurface * offscreen = Prepare_Offscreen_Surface(vqa);
			if (DSurface::AllowStretchBlits == true && vqa->InitialRect.Is_Valid() &&
			    (VisibleRect.Width != vqa->InitialRect.Width || VisibleRect.Height != vqa->InitialRect.Height)) {
				vqa->StretchRect = Video_Calculate_FMV_Rect(vqa->InitialRect.Width, vqa->InitialRect.Height, VisibleRect.Width, VisibleRect.Height, Options.MovieShape);
			}
			bool const is_vqa4 = !vqa->VQA->Is_Mp4() && vqa->VQA->Get_Desired_Color_Mode() == 4;
			bool const gpu_movie = Video_Movie_Available()
				&& GpuMovie_Begin(name, vqa->VQA->Get_VQA_Width(), vqa->VQA->Get_VQA_Height(), false);
			if (gpu_movie && is_vqa4) {
				vqa->VQA->Set_Raw_Sink(&_MovieRawSink);
			}
			if (gpu_movie) {
				Caption_Movie_Reset_Overlay();
			}
			Movie_Play(vqa, true, theme, true);
			if (gpu_movie) {
				Video_Movie_Stop();
				Caption_Movie_Reset_Overlay();
				vqa->VQA->Set_Raw_Sink(NULL);
				GpuMovie_End();
			}
			Movie_Destroy(vqa);
			delete vqa;
			delete offscreen;
			Keyboard->Clear();
		}
	}
}


/// <summary>
/// Plays a VQ movie.
/// This routine is the convenient form that takes a movie identifier rather than a filename.
/// A movie identifier of VQ_NONE is quietly ignored.
/// </summary>
void Play_Movie(VQType vq, ThemeType theme, bool clrscrn, bool stretch)
{
	static char _buf[64];
	// A map can name a movie the list does not hold; that is no movie, not a read past the list.
	if (vq >= 0 && vq < Movies.Count()) {
		snprintf(_buf, sizeof(_buf), "%s.VQA", Movies[vq]);
		Play_Movie(_buf, theme, clrscrn, stretch, true);
	}
}


/// <summary>
/// Plays a movie on the sidebar.
/// This routine queues the movie up to play within the sidebar surface while the game
/// carries on around it. A missing movie is quietly ignored, and so is a game outside a
/// campaign unless the launch file asked for movies.
/// </summary>
/// <param name="name">The name of the movie file, including the ".VQA" extension.</param>
void Play_Ingame_Movie(const char * name)
{
	bool notavailable = !Movie_File_Available(name);
	if (!notavailable && (Session.Type == GAME_NORMAL || Session.PlayMovies)) {
		VQHandle * vqa = Movie_Create(name, SidebarSurface, Rect(0,0,0,0), SidebarSurface->Get_Rect(), int(Options.SoundVolume * 255.0), false);
		if (vqa != NULL) {
			Movie_Queue_Ingame(vqa);
		}
	}
}


/// <summary>
/// Plays a movie on the sidebar.
/// This routine is the convenient form that takes a movie identifier rather than a filename.
/// A movie identifier of VQ_NONE is quietly ignored.
/// </summary>
void Play_Ingame_Movie(VQType vq)
{
	static char _buf[64];
	// A map can name a movie the list does not hold; that is no movie, not a read past the list.
	if (vq >= 0 && vq < Movies.Count()) {
		snprintf(_buf, sizeof(_buf), "%s.VQA", Movies[vq]);
		Play_Ingame_Movie(_buf);
	}
}


/// <summary>
/// Shuts down any in game movies that are playing.
/// This routine tears down every queued sidebar movie and releases it. Call it whenever the
/// sidebar is going away or the scenario is ending.
/// </summary>
void Stop_Ingame_Movie(void)
{
	for (int i = 0; i < IngameVQ.Count(); i++) {
		VQHandle * vqa = IngameVQ[i];
		if (vqa != NULL) {
			Movie_Destroy(vqa);
			delete vqa;
		}
	}

	IngameVQ.Clear();
	Caption_Radar_End();
	Radar_Movie_Volume_Reset();
}


/// <summary>
/// Suspends or resumes the in game movie.
/// Use this routine when the game itself is being suspended, so that the sidebar movie does
/// not run on while everything else is stopped.
/// </summary>
/// <param name="pause">Should the movie be suspended rather than resumed?</param>
void Pause_Ingame_Movie(bool pause)
{
	if (Has_Ingame_Movies()) {
		VQHandle * vqa = IngameVQ[0];
		if (pause == true) {
			Movie_Pause(vqa);
			DebugString("IngameVQ Pause\n");
		} else {
			Movie_Resume(vqa);
			DebugString("IngameVQ Resume\n");
		}
	}
}


/// <summary>
/// Is there an in game movie playing on the sidebar?
/// </summary>
/// <returns>bool; Is at least one in game movie queued up?</returns>
bool Has_Ingame_Movies(void)
{
	return(IngameVQ.Count() > 0);
}
