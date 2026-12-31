/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "imagefile.h"
#include "screencaplogic.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_Text(char const * rel_path)
{
	std::string full = std::string(SOURCE_ROOT) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

std::uint32_t Read_U32(std::vector<std::uint8_t> const & buf, std::size_t off)
{
	return(static_cast<std::uint32_t>(buf[off])
		| (static_cast<std::uint32_t>(buf[off + 1]) << 8)
		| (static_cast<std::uint32_t>(buf[off + 2]) << 16)
		| (static_cast<std::uint32_t>(buf[off + 3]) << 24));
}

std::uint16_t Read_U16(std::vector<std::uint8_t> const & buf, std::size_t off)
{
	return(static_cast<std::uint16_t>(buf[off])
		| (static_cast<std::uint16_t>(buf[off + 1]) << 8));
}

void Test_Timestamp_Naming(void)
{
	using namespace ScreenCapLogic;
	Timestamp const ts = {2026, 12, 30, 5, 7, 9};
	Check(Format_Timestamp_Name(ts, 0) == "2026-12-30_05-07-09.png",
		"timestamp screenshot name formats YYYY-MM-DD_HH-MM-SS.png");
	Check(Format_Timestamp_Name(ts, 1) == "2026-12-30_05-07-09_01.png",
		"same-second collision 1 adds _01 suffix");
	Check(Format_Timestamp_Name(ts, 12) == "2026-12-30_05-07-09_12.png",
		"same-second collision 12 adds _12 suffix");
	Check(Format_Timestamp_Name(ts, 100) == "2026-12-30_05-07-09_100.png",
		"collision suffix continues past 99 without hard cap");

	std::set<std::string> taken = {
		"2026-12-30_05-07-09.png",
		"2026-12-30_05-07-09_01.png",
		"2026-12-30_05-07-09_02.png",
	};
	std::string const picked = Pick_Timestamp_Name(ts, [&](std::string const & name) {
		return(taken.count(name) != 0);
	});
	Check(picked == "2026-12-30_05-07-09_03.png",
		"Pick_Timestamp_Name skips disk/pending collisions in same second");
	Check(Pick_Timestamp_Name(ts, [](std::string const &) { return(true); }, 3).empty(),
		"Pick_Timestamp_Name returns empty when max attempts exhausted");

	Timestamp const now_ts = Image_Current_Local_Timestamp();
	Check(now_ts.Year >= 2020 && now_ts.Month >= 1 && now_ts.Month <= 12
		&& now_ts.Day >= 1 && now_ts.Day <= 31
		&& now_ts.Hour >= 0 && now_ts.Hour <= 23
		&& now_ts.Minute >= 0 && now_ts.Minute <= 59
		&& now_ts.Second >= 0 && now_ts.Second <= 59,
		"Image_Current_Local_Timestamp returns valid local date and time");
}

void Test_Letterbox_Crop_Math(void)
{
	using namespace ScreenCapLogic;
	// 1:1 full drawable
	CropRect const full = Compute_Crop_Rect(0, 0, 1920, 1080, 1920, 1080, 1920, 1080);
	Check(full.X == 0 && full.Y == 0 && full.Width == 1920 && full.Height == 1080,
		"1:1 present keeps full drawable");

	// Pillarbox: 4:3 game (960x720) inside 16:9 drawable (1280x720)
	CropRect const pillar = Compute_Crop_Rect(160, 0, 960, 720, 1280, 720, 1280, 720);
	Check(pillar.X == 160 && pillar.Y == 0 && pillar.Width == 960 && pillar.Height == 720,
		"pillarbox trims left and right black bars exactly");

	// Letterbox: 21:9 game inside 16:9 drawable
	CropRect const letter = Compute_Crop_Rect(0, 120, 1920, 840, 1920, 1080, 1920, 1080);
	Check(letter.X == 0 && letter.Y == 120 && letter.Width == 1920 && letter.Height == 840,
		"letterbox trims top and bottom black bars exactly");

	// Scaled buffer (e.g. frame coords mapped into 2x drawable buffer)
	CropRect const scaled = Compute_Crop_Rect(100, 50, 400, 300, 1000, 500, 2000, 1000);
	Check(scaled.X == 200 && scaled.Y == 100 && scaled.Width == 800 && scaled.Height == 600,
		"crop scales cleanly when frame and buffer sizes differ");

	// Out-of-bounds intersection and empty fallback
	CropRect const clamped = Compute_Crop_Rect(-50, -20, 250, 120, 1000, 500, 1000, 500);
	Check(clamped.X == 0 && clamped.Y == 0 && clamped.Width == 200 && clamped.Height == 100,
		"negative crop origin intersects cleanly with drawable bounds");

	CropRect const empty_fallback = Compute_Crop_Rect(0, 0, 0, 0, 0, 0, 640, 480);
	Check(empty_fallback.X == 0 && empty_fallback.Y == 0 && empty_fallback.Width == 640 && empty_fallback.Height == 480,
		"zero crop falls back to full buffer");

	CropRect const tiny = Compute_Crop_Rect(0, 0, 1, 1, 1, 1, 1, 1);
	Check(tiny.Width == 0 && tiny.Height == 0,
		"sub-2px buffer rejected safely");
}

void Test_Ticket_Watchdog_Queue(void)
{
	using namespace ScreenCapLogic;
	struct DummyShot { int Id; };
	TicketQueue<DummyShot> q;

	// Watchdog: does not expire at WATCHDOG_FRAMES - 1, expires at WATCHDOG_FRAMES.
	q.Push({{1}, 10, false, true, "shot1.png"});
	Check(q.Pending() == 1 && q.Uncaptured_Player_Count() == 1,
		"queued player shot increments pending and uncaptured counts");

	std::vector<DummyShot> expired;
	int expired_hdr = 0;
	q.Expire_Older_Than(10 + WATCHDOG_FRAMES - 1, WATCHDOG_FRAMES, expired, expired_hdr);
	Check(expired.empty() && q.Pending() == 1 && q.Uncaptured_Player_Count() == 1,
		"watchdog keeps ticket alive before 8-frame threshold");

	q.Expire_Older_Than(10 + WATCHDOG_FRAMES, WATCHDOG_FRAMES, expired, expired_hdr);
	Check(expired.size() == 1 && expired[0].Id == 1 && expired_hdr == 0 && q.Uncaptured_Player_Count() == 0,
		"watchdog expires unanswered SDR ticket at 8 frames");
	q.Finish();
	Check(q.Pending() == 0, "Finishing expired ticket clears Pending count");

	// Out-of-order SDR callback skips dropped earlier ticket without shifting FIFO crop.
	q.Push({{2}, 20, false, true, "dropped.png"});
	q.Push({{3}, 21, false, true, "delivered.png"});
	DummyShot taken = {0};
	std::vector<DummyShot> dropped;
	bool const matched = q.Take_Matching_Sdr("delivered.png", taken, dropped);
	Check(matched && taken.Id == 3 && dropped.size() == 1 && dropped[0].Id == 2 && q.Uncaptured_Player_Count() == 0,
		"matching SDR callback reports dropped earlier ticket and aligns crop");
	// Slow writer thread: already popped from Items, so advancing frames must NOT expire it!
	expired.clear();
	q.Expire_Older_Than(1000, WATCHDOG_FRAMES, expired, expired_hdr);
	Check(expired.empty() && q.Pending() == 2,
		"watchdog never expires tickets already handed to writer thread");
	q.Finish();
	q.Finish();
	Check(q.Pending() == 0, "writer Finish drains Outstanding to zero");

	// HDR queue failure drain and watchdog HDR flag.
	q.Push({{4}, 50, true, true, "hdr1.png"});
	q.Push({{5}, 51, false, false, "sdr_keep.png"});
	std::vector<DummyShot> hdr_removed;
	q.Take_All_Hdr(hdr_removed);
	Check(hdr_removed.size() == 1 && hdr_removed[0].Id == 4 && q.Uncaptured_Player_Count() == 0,
		"Take_All_Hdr drains only HDR entries on allocation failure");
	q.Finish();
	DummyShot sdr_after = {0};
	dropped.clear();
	Check(q.Take_Matching_Sdr("sdr_keep.png", sdr_after, dropped) && sdr_after.Id == 5 && dropped.empty(),
		"non-HDR entry survives HDR drain intact");
	q.Finish();

	q.Push({{6}, 60, true, true, "hdr_timeout.png"});
	expired.clear();
	q.Expire_Older_Than(60 + WATCHDOG_FRAMES, WATCHDOG_FRAMES, expired, expired_hdr);
	Check(expired.size() == 1 && expired[0].Id == 6 && expired_hdr == 1,
		"watchdog flags expired HDR read-back tickets");
	q.Finish();
}

void Test_Dib24_And_Step1_Converter(void)
{
	using namespace ScreenCapLogic;

	// Odd width (5x3) exercises 4-byte row padding (5*3 = 15 -> padded to 16).
	int const w = 5;
	int const h = 3;
	int const stride = (w * 3 + 3) & ~3;
	std::vector<std::uint8_t> bgra(static_cast<std::size_t>(w) * h * 4, 0);
	std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * h * 4, 0);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			std::size_t const off = (static_cast<std::size_t>(y) * w + x) * 4;
			std::uint8_t const b = static_cast<std::uint8_t>(10 + x * 10 + y);
			std::uint8_t const g = static_cast<std::uint8_t>(50 + y * 20 + x);
			std::uint8_t const r = static_cast<std::uint8_t>(100 + x * 7 + y * 13);
			bgra[off + 0] = b; bgra[off + 1] = g; bgra[off + 2] = r; bgra[off + 3] = 255;
			rgba[off + 0] = r; rgba[off + 1] = g; rgba[off + 2] = b; rgba[off + 3] = 255;
		}
	}

	std::vector<std::uint8_t> bgr_from_bgra(static_cast<std::size_t>(stride) * h, 0xCC);
	std::vector<std::uint8_t> bgr_from_rgba(static_cast<std::size_t>(stride) * h, 0xCC);
	Convert_Rgba_To_Bgr24_Step1(bgra.data(), w, h, true, bgr_from_bgra.data(), stride);
	Convert_Rgba_To_Bgr24_Step1(rgba.data(), w, h, false, bgr_from_rgba.data(), stride);
	bool step1_ok = true;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			std::size_t const off = static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x) * 3;
			std::uint8_t const b = static_cast<std::uint8_t>(10 + x * 10 + y);
			std::uint8_t const g = static_cast<std::uint8_t>(50 + y * 20 + x);
			std::uint8_t const r = static_cast<std::uint8_t>(100 + x * 7 + y * 13);
			if (bgr_from_bgra[off + 0] != b || bgr_from_bgra[off + 1] != g || bgr_from_bgra[off + 2] != r
				|| bgr_from_rgba[off + 0] != b || bgr_from_rgba[off + 1] != g || bgr_from_rgba[off + 2] != r) {
				step1_ok = false;
			}
		}
	}
	Check(step1_ok, "Step==1 fast path converts BGRA and RGBA to 24-bit BGR accurately");

	// Build in-memory 24-bit bottom-up CF_DIB (no OpenClipboard call).
	std::vector<std::uint8_t> dib;
	bool const built = Image_Build_Dib24(w, h, bgr_from_bgra.data(), stride, dib);
	Check(built && dib.size() == 40u + static_cast<std::size_t>(stride) * h,
		"Image_Build_Dib24 produces 40-byte BITMAPINFOHEADER plus aligned rows");
	Check(built
		&& Read_U32(dib, 0) == 40u
		&& Read_U32(dib, 4) == static_cast<std::uint32_t>(w)
		&& Read_U32(dib, 8) == static_cast<std::uint32_t>(h)
		&& Read_U16(dib, 12) == 1u
		&& Read_U16(dib, 14) == 24u
		&& Read_U32(dib, 16) == 0u
		&& Read_U32(dib, 20) == static_cast<std::uint32_t>(stride * h),
		"CF_DIB header encodes positive bottom-up height, 24bpp BI_RGB, exact size");

	// Bottom row in DIB (row 0) equals top-down source row h-1; top row in DIB (row h-1) equals source row 0; padding byte is zero.
	bool rows_ok = built;
	for (int y = 0; rows_ok && y < h; ++y) {
		std::size_t const dib_row = 40u + static_cast<std::size_t>(y) * stride;
		std::size_t const src_row = static_cast<std::size_t>(h - 1 - y) * stride;
		for (int b = 0; b < w * 3; ++b) {
			if (dib[dib_row + b] != bgr_from_bgra[src_row + b]) {
				rows_ok = false;
				break;
			}
		}
		if (dib[dib_row + w * 3] != 0) {
			rows_ok = false;
		}
	}
	Check(rows_ok, "CF_DIB flips top-down rows to bottom-up and zeroes 4-byte padding");

	std::vector<std::uint8_t> bad_dib;
	Check(!Image_Build_Dib24(0, h, bgr_from_bgra.data(), stride, bad_dib)
		&& !Image_Build_Dib24(w, h, bgr_from_bgra.data(), w * 3 - 1, bad_dib)
		&& !Image_Build_Dib24(w, h, nullptr, stride, bad_dib),
		"Image_Build_Dib24 rejects invalid dimensions, stride, or null pixels");
}

void Test_Policy_And_Hotkey_Ownership(void)
{
	using namespace ScreenCapLogic;
	Check(Clipboard_Allowed(true, false, false, false, false),
		"clipboard copy allowed interactively when option is on");
	Check(!Clipboard_Allowed(false, false, false, false, false),
		"clipboard copy disabled when option is off");
	Check(!Clipboard_Allowed(true, true, false, false, false)
		&& !Clipboard_Allowed(true, false, true, false, false)
		&& !Clipboard_Allowed(true, false, false, true, false)
		&& !Clipboard_Allowed(true, false, false, false, true),
		"clipboard copy blocked in background, benchmark, checksum, and shot runs");
	Check(Folder_Open_Allowed(false, false, false, false)
		&& !Folder_Open_Allowed(true, false, false, false)
		&& !Folder_Open_Allowed(false, true, false, false),
		"Open Folder blocked in background and benchmark runs");

	// WDT holotable globe owns plain F1..F12 (12 theatres), never modified keys or non-globe states.
	int const mod_mask = 0x100 | 0x200 | 0x400;
	Check(Wdt_Owns_Global_Key(true, false, false, VK_F11, mod_mask, VK_F1, 12),
		"WDT holotable globe keeps plain F11 for theatre selection");
	Check(!Wdt_Owns_Global_Key(true, false, false, VK_F11 | 0x100, mod_mask, VK_F1, 12),
		"WDT holotable globe does not claim Shift+F11");
	Check(!Wdt_Owns_Global_Key(true, false, false, 'C' | 0x200, mod_mask, VK_F1, 12),
		"WDT holotable globe allows Ctrl+C screenshot hotkey");
	Check(!Wdt_Owns_Global_Key(true, true, false, VK_F11, mod_mask, VK_F1, 12)
		&& !Wdt_Owns_Global_Key(false, false, false, VK_F11, mod_mask, VK_F1, 12),
		"WDT setup screen and flat map allow plain F11 screenshot");

	// Shell screens block during hotkey capture and text-box letter/Ctrl+C input, while allowing F11.
	Check(Shell_Owns_Global_Key(false, true, VK_F11, VK_F1, VK_F24),
		"hotkey editor owns F11 while capturing a new binding");
	Check(Shell_Owns_Global_Key(true, false, 'C' | 0x200, VK_F1, VK_F24),
		"active text field keeps Ctrl+C instead of firing screenshot");
	Check(!Shell_Owns_Global_Key(true, false, VK_F11, VK_F1, VK_F24),
		"F11 still captures screenshot even while a text field has focus");
}

void Test_Part2_Area_And_Clean_Crop(void)
{
	using namespace ScreenCapLogic;

	// Inverted drag (bottom-right to top-left) normalizes and clamps to game frame.
	CropRect const inv = Normalize_Area_Rect(420, 310, 120, 60, 1280, 960);
	Check(inv.X == 120 && inv.Y == 60 && inv.Width == 300 && inv.Height == 250,
		"Normalize_Area_Rect normalizes inverted right-to-left bottom-to-top drag");

	// Drag extending beyond frame bounds clamps cleanly.
	CropRect const oob = Normalize_Area_Rect(-40, 900, 200, 1200, 1280, 960);
	Check(oob.X == 0 && oob.Y == 900 && oob.Width == 200 && oob.Height == 60,
		"Normalize_Area_Rect clamps negative and out-of-frame drag coordinates");

	// Sub-minimum drag (accidental click or tiny sliver) rejected cleanly.
	CropRect const tiny_click = Normalize_Area_Rect(100, 100, 103, 104, 1280, 960);
	CropRect const tiny_strip = Normalize_Area_Rect(100, 100, 300, 105, 1280, 960);
	Check(tiny_click.Width == 0 && tiny_click.Height == 0 && tiny_strip.Width == 0 && tiny_strip.Height == 0,
		"Normalize_Area_Rect rejects drags below MIN_AREA_SELECT_PX");

	// Exact minimum size accepted.
	CropRect const min_ok = Normalize_Area_Rect(50, 60, 50 + MIN_AREA_SELECT_PX, 60 + MIN_AREA_SELECT_PX, 1280, 960);
	Check(min_ok.X == 50 && min_ok.Y == 60 && min_ok.Width == MIN_AREA_SELECT_PX && min_ok.Height == MIN_AREA_SELECT_PX,
		"Normalize_Area_Rect accepts exact minimum-size selection");

	// Frame-to-drawable mapping across pillarbox (4:3 1280x960 frame in 1280x720 window -> dest 160,0,960,720).
	CropRect const mapped = Map_Frame_Rect_To_Drawable(0, 0, 640, 480, 1280, 960, 160, 0, 960, 720, 1280, 720);
	Check(mapped.X == 160 && mapped.Y == 0 && mapped.Width == 480 && mapped.Height == 360,
		"Map_Frame_Rect_To_Drawable maps pillarboxed frame region into drawable pixels");

	// Frame-to-drawable mapping at 2x upscale (1920x1080 frame in 3840x2160 drawable).
	CropRect const mapped_4k = Map_Frame_Rect_To_Drawable(100, 200, 500, 300, 1920, 1080, 0, 0, 3840, 2160, 3840, 2160);
	Check(mapped_4k.X == 200 && mapped_4k.Y == 400 && mapped_4k.Width == 1000 && mapped_4k.Height == 600,
		"Map_Frame_Rect_To_Drawable scales 1080p frame rect cleanly to 4K drawable");

	// Clean-shot tactical crop bounds at 1x (excludes sidebar on right).
	CropRect const clean_1x = Compute_Clean_Tactical_Crop(0, 0, 1660, 1080, 1920, 1080, false, 0, 0, 0, 0);
	Check(clean_1x.X == 0 && clean_1x.Y == 0 && clean_1x.Width == 1660 && clean_1x.Height == 1080,
		"Compute_Clean_Tactical_Crop keeps tactical viewport and excludes sidebar at 1x");

	// Clean-shot tactical crop bounds when zoomed (intersects tactical rect and zoom destination).
	CropRect const clean_zoom = Compute_Clean_Tactical_Crop(0, 0, 1660, 1080, 1920, 1080, true, 16, 16, 1628, 1048);
	Check(clean_zoom.X == 16 && clean_zoom.Y == 16 && clean_zoom.Width == 1628 && clean_zoom.Height == 1048,
		"Compute_Clean_Tactical_Crop intersects tactical and zoom destination bounds");

	// Clean-shot clamps overflowing tactical rect to frame bounds.
	CropRect const clean_clamp = Compute_Clean_Tactical_Crop(-10, -5, 2000, 1200, 1280, 960, false, 0, 0, 0, 0);
	Check(clean_clamp.X == 0 && clean_clamp.Y == 0 && clean_clamp.Width == 1280 && clean_clamp.Height == 960,
		"Compute_Clean_Tactical_Crop clamps tactical bounds to frame size");

	// AreaSelectState transitions: arm -> drag -> release valid; cancel on Esc/right-click/focus loss; tiny drag cancels.
	AreaSelectState st;
	Check(!st.Active() && !st.Dragging(), "AreaSelectState starts idle");
	st.Start(200, 150, 1280, 960);
	Check(st.Active() && !st.Dragging() && st.CurX == 200 && st.CurY == 150,
		"AreaSelectState enters armed state at cursor");
	st.Mouse_Down(300, 250);
	Check(st.Active() && st.Dragging() && st.StartX == 300 && st.StartY == 250,
		"AreaSelectState enters dragging state on left button down");
	st.Mouse_Move(100, 50);
	CropRect completed = {};
	bool const ok = st.Mouse_Up(100, 50, completed);
	Check(ok && !st.Active() && completed.X == 100 && completed.Y == 50 && completed.Width == 200 && completed.Height == 200,
		"AreaSelectState completes inverted drag and returns to idle");

	st.Start(100, 100, 1280, 960);
	st.Mouse_Down(100, 100);
	st.Cancel();
	Check(!st.Active() && !st.Dragging(), "AreaSelectState Cancel resets armed/dragging state cleanly");

	st.Start(100, 100, 1280, 960);
	st.Mouse_Down(100, 100);
	CropRect tiny_drag = {};
	Check(!st.Mouse_Up(102, 102, tiny_drag) && !st.Active() && tiny_drag.Width == 0,
		"AreaSelectState rejects accidental sub-minimum click and returns to idle");

	// Clean ticket isolation inside TicketQueue (SDR callback never drops clean ticket, watchdog expires clean).
	struct DummyShot { int Id; };
	TicketQueue<DummyShot> q;
	q.Push({{10}, 100, false, true, "clean.png", true});
	q.Push({{11}, 100, false, true, "sdr.png", false});
	DummyShot taken = {0};
	std::vector<DummyShot> dropped;
	Check(q.Take_Matching_Sdr("sdr.png", taken, dropped) && taken.Id == 11 && dropped.empty(),
		"SDR screenshot callback never drops an earlier pending clean-shot ticket");
	q.Finish();
	DummyShot clean_taken = {0};
	Check(q.Take_Oldest_Clean(clean_taken) && clean_taken.Id == 10,
		"Take_Oldest_Clean pops the clean-shot ticket cleanly");
	q.Finish();
	Check(q.Pending() == 0, "TicketQueue Pending drains to zero after clean and SDR finish");

	q.Push({{12}, 200, false, true, "clean_timeout.png", true});
	std::vector<DummyShot> expired;
	int expired_hdr = 0, expired_clean = 0;
	q.Expire_Older_Than(200 + WATCHDOG_FRAMES, WATCHDOG_FRAMES, expired, expired_hdr, expired_clean);
	Check(expired.size() == 1 && expired[0].Id == 12 && expired_hdr == 0 && expired_clean == 1,
		"watchdog flags expired clean-shot read-back tickets");
	q.Finish();
}

}	// namespace

int main(void)
{
	Check(Image_Format_Screenshot_Name(0) == "SCRN0000.png", "legacy SCRN0000.png formatter preserved");
	Check(Image_Format_Screenshot_Name(42) == "SCRN0042.png", "legacy SCRN0042.png formatter preserved");
	Check(Image_Format_Screenshot_Message(true, "Screenshot saved: %s", "Screenshot capture failed.", "2026-12-30_05-07-09.png")
		== "Screenshot saved: 2026-12-30_05-07-09.png",
		"success HUD message contains only relative filename");
	Check(Image_Format_Screenshot_Message(false, "Screenshot saved: %s", "Screenshot capture failed.", "2026-12-30_05-07-09.png")
		== "Screenshot capture failed.",
		"failure HUD message uses localized failure string");

	Test_Timestamp_Naming();
	Test_Letterbox_Crop_Math();
	Test_Ticket_Watchdog_Queue();
	Test_Dib24_And_Step1_Converter();
	Test_Policy_And_Hotkey_Ownership();
	Test_Part2_Area_And_Clean_Crop();

	std::error_code ec;
	std::filesystem::path const dir = std::filesystem::temp_directory_path(ec) / "opents_screencap_test";
	std::filesystem::remove_all(dir, ec);
	std::filesystem::create_directories(dir, ec);

	int const w = 8;
	int const h = 6;
	int const stride = (w * 3 + 3) & ~3;
	std::vector<std::uint8_t> bgr(static_cast<std::size_t>(stride) * h, 0);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			std::size_t const off = static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x) * 3;
			bgr[off + 0] = static_cast<std::uint8_t>(x * 20);
			bgr[off + 1] = static_cast<std::uint8_t>(y * 30);
			bgr[off + 2] = 0xC0u;
		}
	}

	std::filesystem::path const ok_path = dir / "2026-12-30_05-07-09.png";
	std::string const ok_str = ok_path.string();
	bool const wrote = Image_Write_Png(ok_str.c_str(), w, h, bgr.data(), stride);
	std::vector<std::uint32_t> decoded;
	int rw = 0, rh = 0;
	bool const read_ok = wrote && Image_Read(ok_str.c_str(), decoded, rw, rh);
	Check(wrote && read_ok && rw == w && rh == h
		&& decoded[0] == 0xFFC00000u && decoded[static_cast<std::size_t>(5) * w + 7] == 0xFFC0968Cu,
		"Image_Write_Png round-trips lossless BGR pixels via WIC");

	// Worker-thread WIC encode + TLS factory/COM shutdown + clean re-use on another thread.
	bool worker_ok = false;
	std::filesystem::path const worker_path = dir / "worker_tls.png";
	std::thread worker([&]() {
		bool const w1 = Image_Write_Png(worker_path.string().c_str(), w, h, bgr.data(), stride);
		Image_Shutdown_Thread();
		bool const w2 = Image_Write_Png(worker_path.string().c_str(), w, h, bgr.data(), stride);
		Image_Shutdown_Thread();
		worker_ok = w1 && w2;
	});
	worker.join();
	Check(worker_ok && std::filesystem::exists(worker_path, ec),
		"Image_Shutdown_Thread cleans up TLS WIC factory/COM and allows re-init");

	std::filesystem::path const partial_path = dir / "PARTIAL.png";
	std::string const partial_str = partial_path.string();
	bool const rejected = !Image_Write_Png(partial_str.c_str(), w, h, bgr.data(), 4);
	Check(rejected && !std::filesystem::exists(partial_path, ec),
		"Image_Write_Png rejects invalid stride without leaving partial file");

	std::filesystem::path const missing_dir_path = dir / "missing_subdir" / "FAIL.png";
	Check(!Image_Write_Png(missing_dir_path.string().c_str(), w, h, bgr.data(), stride)
		&& !std::filesystem::exists(missing_dir_path, ec),
		"Image_Write_Png fails cleanly when target directory does not exist");

	Image_Shutdown_Thread();
	std::filesystem::remove_all(dir, ec);

	// Source-text contracts.
	std::string const imagefile = Read_Text("code/imagefile.cpp");
	std::string const init = Read_Text("code/init.cpp");
	std::string const conquer = Read_Text("code/conquer.cpp");
	std::string const backend = Read_Text("code/bgfxbackend.cpp");
	std::string const lang_h = Read_Text("code/language/language.h");
	std::string const lang_rc = Read_Text("code/language/language.rc");
	std::string const keyboard_h = Read_Text("code/keyboard.h");
	std::string const options_h = Read_Text("code/options.h");
	std::string const options_cpp = Read_Text("code/options.cpp");
	std::string const shellsetup = Read_Text("code/shellsetup.cpp");
	std::string const shellmapsel = Read_Text("code/shellmapsel.cpp");
	std::string const movieskip = Read_Text("code/movieskip.cpp");

	Check(imagefile.find("if (opened && !ok) DeleteFileA(path);") != std::string::npos,
		"imagefile.cpp deletes partial file on encode failure after closing stream");
	Check(conquer.find("User_File_Write_Name") != std::string::npos
		&& conquer.find("Screenshots\\\\") != std::string::npos
		&& conquer.find("Pick_Timestamp_Name") != std::string::npos
		&& conquer.find("ScreenCapture_Request_Png") != std::string::npos,
		"conquer.cpp saves timestamped Screenshots\\ PNGs via User_File_Write_Name");
	Check(init.find("claim(KN_F11, \"ScreenCapture\")") != std::string::npos
		&& init.find("claim((KeyNumType)(KN_F11 | KN_SHIFT_BIT), \"ScreenCaptureClean\")") != std::string::npos
		&& init.find("claim((KeyNumType)(KN_F11 | KN_CTRL_BIT | KN_SHIFT_BIT), \"ScreenCaptureArea\")") != std::string::npos,
		"init.cpp claims F11, Shift+F11, and Ctrl+Shift+F11 when free");
	Check(backend.find("Backend_Request_Clean_Screenshot_Report") != std::string::npos
		&& backend.find("Submit_Clean_Readback(VIEW_WORLD_UI") != std::string::npos
		&& backend.find("Submit_Clean_Readback(VIEW_ZOOM_UI") != std::string::npos
		&& backend.find("Submit_Area_Select_Overlay(VIEW_PRESENT") != std::string::npos,
		"bgfxbackend.cpp captures pre-UI clean shots at 1x/zoom and draws area-select overlay");
	std::string const winstub = Read_Text("code/winstub.cpp");
	Check(winstub.find("ScreenCapture_Handle_Window_Message") != std::string::npos
		&& winstub.find("ScreenCapture_Cancel_Area_Select") != std::string::npos,
		"winstub.cpp intercepts area-select input before Map and cancels on focus loss/WM_CANCELMODE");
	Check(keyboard_h.find("KN_PRNTSCRN = VK_SNAPSHOT,") != std::string::npos,
		"keyboard.h maps KN_PRNTSCRN to VK_SNAPSHOT");
	Check(backend.find("_stricmp(filepath + length - 4, \".PNG\") == 0") != std::string::npos
		&& backend.find("(_ShotFull || png) ? 1 : 2") != std::string::npos
		&& backend.find("Image_Write_Png") != std::string::npos
		&& backend.find("Image_Shutdown_Thread();") != std::string::npos
		&& backend.find("Backend_Shutdown_Internal(false);") != std::string::npos
		&& backend.find("Check_Screenshot_Watchdog();") != std::string::npos,
		"bgfxbackend.cpp writes full-res PNGs with watchdog, recovery preservation, and WIC cleanup");
	Check(lang_h.find("TXT_SCREENSHOT_SAVED") != std::string::npos
		&& lang_h.find("TXT_SCREENSHOT_FAILED") != std::string::npos,
		"language.h defines localized screenshot status strings");
	Check(lang_rc.find("SCRNxxxx.PCX") == std::string::npos
		&& lang_rc.find("TXT_SCRNCAP_DESC") != std::string::npos
		&& lang_rc.find("Saved as a PNG file in the Screenshots folder.") != std::string::npos,
		"language.rc TXT_SCRNCAP_DESC reflects PNG output in Screenshots folder");
	Check(options_h.find("bool CopyToClipboard = true;") != std::string::npos
		&& options_cpp.find("\"Capture\", \"CopyToClipboard\"") != std::string::npos,
		"CaptureOptions.CopyToClipboard defaults ON and persists under [Capture]");
	Check(shellsetup.find("Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, \"CAP\", \"CAPTURE\"") != std::string::npos
		&& shellsetup.find("OS_CAPTURE_CLIPBOARD") != std::string::npos
		&& shellsetup.find("OP_CAPTURE_OPEN_FOLDER") != std::string::npos,
		"shellsetup.cpp exposes CAPTURE group with clipboard toggle and OPEN FOLDER on Controls page");
	Check(shellmapsel.find("Wdt_Owns_Global_Key") != std::string::npos
		&& movieskip.find("ScreenCapture_Try_Hotkey") != std::string::npos,
		"WDT globe preserves F11 theatres and cutscenes dispatch ScreenCapture");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
