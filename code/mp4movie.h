/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Plays MP4 video replacements (e.g. cutscenes\Rerender\<NAME>.mp4) through the VQAClass interface
// using Windows Media Foundation for H.264/AAC decoding and DirectSound for synced audio.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

/// <summary>
/// Resolves a replacement MP4 file matching a VQA movie name (e.g. "GDI01_SB.VQA" ->
/// "<root>\cutscenes\Rerender\GDI01_SB.mp4"), or returns an empty string when none exists.
/// </summary>
std::wstring Mp4Movie_Find_Path(char const * name);

/// <summary>
/// Returns true if a replacement MP4 exists for the named movie.
/// </summary>
bool Mp4Movie_Available(char const * name);

class Mp4MoviePlayer
{
	public:
		Mp4MoviePlayer(void);
		~Mp4MoviePlayer(void);

		Mp4MoviePlayer(Mp4MoviePlayer const &) = delete;
		Mp4MoviePlayer & operator = (Mp4MoviePlayer const &) = delete;

		bool Open(std::wstring const & path, int volume, bool allow_audio);
		struct Nv12Frame {
			std::vector<uint8_t> Planes;
			int Width = 0;
			int Height = 0;
			bool Bt709 = true;
			bool FullRange = false;
			double Seconds = 0.0;
		};

		bool Open_Nv12(std::wstring const & path, int volume, bool allow_audio);
		bool Walk_Nv12(Nv12Frame & frame, bool & finished);
		void Close(void);
		bool Reset(void);
		bool Seek_To_Frame(int frame);

		int Width(void) const;
		int Height(void) const;
		int Frame_Rate(void) const;
		int Total_Frames(void) const;
		int Current_Frame(void) const;

		void Set_Volume(int volume);
		void Set_Draw_Target(int buffer_stride_px, int buffer_height, int x_offset, int y_offset, int primary_color_mode);

		void Pause(void);
		void Resume(void);
		bool Is_Paused(void) const;

		// Steps playback clock, pumps audio, and renders the due frame via lock/unlock callbacks.
		// Returns true when a new frame was written, and sets `finished` once video and audio end.
		typedef void * (*LockFn)(void *);
		typedef bool (*UnlockFn)(void *);
		typedef void (*DrawFn)(void *);
		bool Walk(LockFn lock_cb, UnlockFn unlock_cb, DrawFn draw_cb, void * user, bool & finished);

	private:
		bool Step(LockFn lock_cb, UnlockFn unlock_cb, DrawFn draw_cb, void * user, Nv12Frame * frame, bool & finished);
		struct Impl;
		Impl * Pimpl;
};
