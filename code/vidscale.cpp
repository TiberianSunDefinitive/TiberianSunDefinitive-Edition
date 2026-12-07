/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "vidscale.h"

#include "dsurface.h"
#include "rect.h"
#include "surface.h"
#include "video.h"
#include "win.h"
#include "spawner.h"

#include <algorithm>
#include <cmath>
#include <cstring>


/// <summary>
/// Is the frame drawn at some size or position other than the window's own?
/// </summary>
/// <returns>bool; Do window positions need converting before the game sees them?</returns>
bool Video_Scaling_Active(void)
{
	VideoScaleInfo const & scale = Video_Get_Scale_Info();

	return(scale.DestX != 0 || scale.DestY != 0 || scale.DestWidth != scale.GameWidth || scale.DestHeight != scale.GameHeight);
}


/// <summary>
/// Converts a position in the window's client area into one in the frame.
/// A position on one of the letterbox bars lands outside the frame rather than being
/// pulled onto its edge.
/// </summary>
/// <param name="point">The position to convert in place.</param>
void Window_Point_To_Game(POINT & point)
{
	VideoScaleInfo const & scale = Video_Get_Scale_Info();

	if (scale.DestWidth > 0 && scale.DestHeight > 0) {
		point.x = (LONG)floor((point.x - scale.DestX) * (double)scale.GameWidth / (double)scale.DestWidth);
		point.y = (LONG)floor((point.y - scale.DestY) * (double)scale.GameHeight / (double)scale.DestHeight);
	}
}


/// <summary>
/// Converts a position in the frame into one in the window's client area.
/// </summary>
/// <param name="point">The position to convert in place. It comes back at the top left
/// corner of the area the frame pixel covers on screen.</param>
void Game_Point_To_Window(POINT & point)
{
	VideoScaleInfo const & scale = Video_Get_Scale_Info();

	if (scale.GameWidth > 0 && scale.GameHeight > 0) {
		point.x = scale.DestX + (LONG)floor(point.x * (double)scale.DestWidth / (double)scale.GameWidth);
		point.y = scale.DestY + (LONG)floor(point.y * (double)scale.DestHeight / (double)scale.GameHeight);
	}
}


/// <summary>
/// Converts a position on the desktop into one in the frame.
/// </summary>
/// <param name="point">The position to convert in place.</param>
void Screen_Point_To_Game(POINT & point)
{
	ScreenToClient(MainWindow, &point);
	Window_Point_To_Game(point);
}


/// <summary>
/// Converts a position in the frame into one on the desktop.
/// </summary>
/// <param name="point">The position to convert in place.</param>
void Game_Point_To_Screen(POINT & point)
{
	Game_Point_To_Window(point);
	ClientToScreen(MainWindow, &point);
}


/// <summary>
/// Pulls a position onto the frame if it lies outside it.
/// </summary>
/// <param name="point">The position to clamp in place.</param>
void Clamp_To_Game(POINT & point)
{
	VideoScaleInfo const & scale = Video_Get_Scale_Info();

	if (point.x < 0) point.x = 0;
	if (point.y < 0) point.y = 0;
	if (scale.GameWidth > 0 && point.x >= scale.GameWidth) point.x = scale.GameWidth - 1;
	if (scale.GameHeight > 0 && point.y >= scale.GameHeight) point.y = scale.GameHeight - 1;
}


BOOL Win_Get_Cursor_Pos(POINT * point)
{
	if (Spawner_Background()) {
		RECT client;
		POINT centre = {0, 0};
		if (MainWindow != NULL && GetClientRect(MainWindow, &client)) {
			centre.x = (client.right - client.left) / 2;
			centre.y = (client.bottom - client.top) / 2;
			ClientToScreen(MainWindow, &centre);
		}
		*point = centre;
		return(TRUE);
	}
	return(GetCursorPos(point));
}


/// <summary>
/// Fetches where the cursor is, in the frame.
/// </summary>
/// <param name="window">A dialog control to report the position relative to, or NULL for
/// the frame itself. The controls sit at positions in the frame rather than in the
/// window, so their own client coordinates are frame coordinates too.</param>
/// <param name="point">Receives the position, pulled onto the frame.</param>
void Get_Logical_Cursor_Pos(HWND window, POINT & point)
{
	Win_Get_Cursor_Pos(&point);
	Screen_Point_To_Game(point);
	Clamp_To_Game(point);

	if (window != NULL && window != MainWindow) {
		RECT window_rect;
		GetWindowRect(window, &window_rect);

		POINT origin;
		origin.x = 0;
		origin.y = 0;
		ClientToScreen(MainWindow, &origin);

		point.x -= window_rect.left - origin.x;
		point.y -= window_rect.top - origin.y;
	}
}


/// <summary>
/// Calculates the FMV display rectangle that preserves the 4:3 theatrical aspect ratio.
/// Tiberian Sun VQA movies (320x200 or 640x400) were produced for 4:3 CRT displays with non-square
/// pixels. On modern widescreen (16:9, 16:10, 21:9) and 4K displays with square pixels, stretching
/// directly by pixel dimensions distorts actors horizontally.
/// This routine maps them into a centered 4:3 rectangle with proper pillarboxing or letterboxing.
/// </summary>
/// <param name="movie_width">Width of the source movie in pixels.</param>
/// <param name="movie_height">Height of the source movie in pixels.</param>
/// <param name="screen_width">Width of the screen canvas.</param>
/// <param name="screen_height">Height of the screen canvas.</param>
/// <returns>Rect; Centered destination rectangle preserving 4:3 theatrical aspect ratio.</returns>
Rect Video_Calculate_FMV_Rect(int movie_width, int movie_height, int screen_width, int screen_height)
{
	if (movie_width <= 0 || movie_height <= 0 || screen_width <= 0 || screen_height <= 0) {
		return Rect(0, 0, 0, 0);
	}

	// Standard theatrical aspect ratio for Tiberian Sun VQA cinematics
	double target_dar = 4.0 / 3.0;

	// Respect explicit non-standard / widescreen movies
	double src_aspect = (double)movie_width / (double)movie_height;
	if (std::abs(src_aspect - 1.6) > 0.05 && std::abs(src_aspect - (4.0 / 3.0)) > 0.05) {
		target_dar = src_aspect;
	}

	double screen_aspect = (double)screen_width / (double)screen_height;
	int dest_w = 0;
	int dest_h = 0;

	if (screen_aspect > target_dar) {
		// Screen is wider than 4:3 (e.g. 16:9, 16:10, 21:9 widescreen) -> Pillarbox (bars on left/right)
		dest_h = screen_height;
		dest_w = (int)std::floor((double)dest_h * target_dar + 0.5);
		if (dest_w > screen_width) dest_w = screen_width;
		if (dest_w % 2 != 0) dest_w--; // Align to even boundary
	} else {
		// Screen is taller than 4:3 (e.g. 5:4 1280x1024) -> Letterbox (bars on top/bottom)
		dest_w = screen_width;
		dest_h = (int)std::floor((double)dest_w / target_dar + 0.5);
		if (dest_h > screen_height) dest_h = screen_height;
		if (dest_h % 2 != 0) dest_h--;
	}

	int dest_x = (screen_width - dest_w) / 2;
	int dest_y = (screen_height - dest_h) / 2;

	return Rect(dest_x, dest_y, dest_w, dest_h);
}


/// <summary>
/// High-performance software smooth bilinear filtering for 16-bit RGB surfaces (RGB 565 / RGB 555).
/// Interpolates pixels smoothly across scaling steps so upscaled cinematics remain clean and cinematic.
/// </summary>
static void Video_Scale_Smooth_Software_16Bit(
	unsigned short * dest_pixels, int dest_stride, int dest_w, int dest_h,
	unsigned short const * src_pixels, int src_stride, int src_w, int src_h,
	bool is_565)
{
	if (dest_pixels == NULL || src_pixels == NULL || dest_w <= 0 || dest_h <= 0 || src_w <= 0 || src_h <= 0) {
		return;
	}

	int dest_pitch_pixels = dest_stride / 2;
	int src_pitch_pixels = src_stride / 2;

	for (int dy = 0; dy < dest_h; dy++) {
		// Calculate source vertical floating coordinate
		double sy = ((double)dy + 0.5) * ((double)src_h / (double)dest_h) - 0.5;
		if (sy < 0.0) sy = 0.0;
		if (sy > (double)(src_h - 1)) sy = (double)(src_h - 1);

		int y0 = (int)sy;
		int y1 = (y0 + 1 < src_h) ? y0 + 1 : y0;
		int fy = (int)((sy - (double)y0) * 256.0); // 8-bit fixed point weight
		int ify = 256 - fy;

		unsigned short const * src_row0 = src_pixels + y0 * src_pitch_pixels;
		unsigned short const * src_row1 = src_pixels + y1 * src_pitch_pixels;
		unsigned short * dest_row = dest_pixels + dy * dest_pitch_pixels;

		for (int dx = 0; dx < dest_w; dx++) {
			double sx = ((double)dx + 0.5) * ((double)src_w / (double)dest_w) - 0.5;
			if (sx < 0.0) sx = 0.0;
			if (sx > (double)(src_w - 1)) sx = (double)(src_w - 1);

			int x0 = (int)sx;
			int x1 = (x0 + 1 < src_w) ? x0 + 1 : x0;
			int fx = (int)((sx - (double)x0) * 256.0);
			int ifx = 256 - fx;

			unsigned short p00 = src_row0[x0];
			unsigned short p10 = src_row0[x1];
			unsigned short p01 = src_row1[x0];
			unsigned short p11 = src_row1[x1];

			if (is_565) {
				// RGB 565: 5-6-5 bits
				int r00 = (p00 >> 11) & 0x1F; int g00 = (p00 >> 5) & 0x3F; int b00 = p00 & 0x1F;
				int r10 = (p10 >> 11) & 0x1F; int g10 = (p10 >> 5) & 0x3F; int b10 = p10 & 0x1F;
				int r01 = (p01 >> 11) & 0x1F; int g01 = (p01 >> 5) & 0x3F; int b01 = p01 & 0x1F;
				int r11 = (p11 >> 11) & 0x1F; int g11 = (p11 >> 5) & 0x3F; int b11 = p11 & 0x1F;

				int r_top = (r00 * ifx + r10 * fx) >> 8;
				int g_top = (g00 * ifx + g10 * fx) >> 8;
				int b_top = (b00 * ifx + b10 * fx) >> 8;

				int r_bot = (r01 * ifx + r11 * fx) >> 8;
				int g_bot = (g01 * ifx + g11 * fx) >> 8;
				int b_bot = (b01 * ifx + b11 * fx) >> 8;

				int r = (r_top * ify + r_bot * fy) >> 8;
				int g = (g_top * ify + g_bot * fy) >> 8;
				int b = (b_top * ify + b_bot * fy) >> 8;

				dest_row[dx] = (unsigned short)(((r & 0x1F) << 11) | ((g & 0x3F) << 5) | (b & 0x1F));
			} else {
				// RGB 555: 5-5-5 bits
				int r00 = (p00 >> 10) & 0x1F; int g00 = (p00 >> 5) & 0x1F; int b00 = p00 & 0x1F;
				int r10 = (p10 >> 10) & 0x1F; int g10 = (p10 >> 5) & 0x1F; int b10 = p10 & 0x1F;
				int r01 = (p01 >> 10) & 0x1F; int g01 = (p01 >> 5) & 0x1F; int b01 = p01 & 0x1F;
				int r11 = (p11 >> 10) & 0x1F; int g11 = (p11 >> 5) & 0x1F; int b11 = p11 & 0x1F;

				int r_top = (r00 * ifx + r10 * fx) >> 8;
				int g_top = (g00 * ifx + g10 * fx) >> 8;
				int b_top = (b00 * ifx + b10 * fx) >> 8;

				int r_bot = (r01 * ifx + r11 * fx) >> 8;
				int g_bot = (g01 * ifx + g11 * fx) >> 8;
				int b_bot = (b01 * ifx + b11 * fx) >> 8;

				int r = (r_top * ify + r_bot * fy) >> 8;
				int g = (g_top * ify + g_bot * fy) >> 8;
				int b = (b_top * ify + b_bot * fy) >> 8;

				dest_row[dx] = (unsigned short)(((r & 0x1F) << 10) | ((g & 0x1F) << 5) | (b & 0x1F));
			}
		}
	}
}


/// <summary>
/// Performs high-quality smooth scaling from source surface to destination surface.
/// Uses GDI halftone / hardware stretching when available, or high-quality bilinear filtering.
/// </summary>
/// <param name="dest">Destination surface to scale into.</param>
/// <param name="destrect">Target display rectangle.</param>
/// <param name="src">Source surface containing the movie frame.</param>
/// <param name="srcrect">Source rectangle.</param>
/// <returns>bool; True if smoothly scaled, false if failed.</returns>
bool Video_Scale_Smooth(Surface & dest, Rect const & destrect, Surface const & src, Rect const & srcrect)
{
	if (!destrect.Is_Valid() || !srcrect.Is_Valid()) {
		return false;
	}

	if (destrect.Width == srcrect.Width && destrect.Height == srcrect.Height) {
		return dest.Blit_From(destrect, src, srcrect);
	}

	// When both surfaces are GDI-backed DSurfaces, DSurface::Blit_From will use SetStretchBltMode HALFTONE
	if (dest.Is_GDI_Backed() && src.Is_GDI_Backed()) {
		return dest.Blit_From(destrect, src, srcrect);
	}

	// Software bilinear / smooth scaling fallback for direct memory buffers
	if (dest.Bytes_Per_Pixel() == 2 && src.Bytes_Per_Pixel() == 2) {
		void * dbuf = dest.Lock(destrect.TopLeft);
		void * sbuf = const_cast<Surface&>(src).Lock(srcrect.TopLeft);
		if (dbuf != NULL && sbuf != NULL) {
			Video_Scale_Smooth_Software_16Bit(
				(unsigned short *)dbuf, dest.Stride(), destrect.Width, destrect.Height,
				(unsigned short const *)sbuf, src.Stride(), srcrect.Width, srcrect.Height,
				Video_Frame_Is_565()
			);
			const_cast<Surface&>(src).Unlock();
			dest.Unlock();
			Video_Mark_Dirty();
			return true;
		}
		if (sbuf != NULL) const_cast<Surface&>(src).Unlock();
		if (dbuf != NULL) dest.Unlock();
	}

	return dest.Blit_From(destrect, src, srcrect);
}

