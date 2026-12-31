/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure presentation-only logic for screenshots: timestamp filenames, letterbox crop math,
// unanswered-request watchdog queue, clipboard policy, 24-bit DIB layout and fast row copy.

#pragma once

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace ScreenCapLogic {

inline constexpr std::uint64_t WATCHDOG_FRAMES = 8;
inline constexpr std::size_t MAX_DEFERRED_SHOTS = 16;
inline constexpr int MIN_AREA_SELECT_PX = 8;

struct Timestamp
{
	int Year = 0;
	int Month = 0;
	int Day = 0;
	int Hour = 0;
	int Minute = 0;
	int Second = 0;
};

struct CropRect
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
};

inline std::string Format_Timestamp_Name(Timestamp const & ts, int collision_index = 0)
{
	char buffer[64];
	if (collision_index <= 0) {
		std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d_%02d-%02d-%02d.png",
			ts.Year, ts.Month, ts.Day, ts.Hour, ts.Minute, ts.Second);
	} else {
		std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d_%02d-%02d-%02d_%02d.png",
			ts.Year, ts.Month, ts.Day, ts.Hour, ts.Minute, ts.Second, collision_index);
	}
	return(std::string(buffer));
}

template <typename TakenFn>
inline std::string Pick_Timestamp_Name(Timestamp const & ts, TakenFn && is_taken, int max_attempts = 1000)
{
	for (int attempt = 0; attempt < max_attempts; ++attempt) {
		std::string candidate = Format_Timestamp_Name(ts, attempt);
		if (!is_taken(candidate)) {
			return(candidate);
		}
	}
	return(std::string());
}

// Scales and clamps a crop rectangle from frame/drawable space into the captured pixel buffer.
// Empty or out-of-range crops fall back to the full buffer.
inline CropRect Compute_Crop_Rect(int crop_x, int crop_y, int crop_w, int crop_h, int frame_w, int frame_h, int buf_w, int buf_h)
{
	if (buf_w < 2 || buf_h < 2) {
		return {};
	}
	if (frame_w <= 0 || frame_h <= 0 || crop_w <= 0 || crop_h <= 0) {
		return {0, 0, buf_w, buf_h};
	}

	std::int64_t const x0 = std::clamp<std::int64_t>(crop_x, 0, frame_w);
	std::int64_t const y0 = std::clamp<std::int64_t>(crop_y, 0, frame_h);
	std::int64_t const x1 = std::clamp<std::int64_t>(static_cast<std::int64_t>(crop_x) + crop_w, 0, frame_w);
	std::int64_t const y1 = std::clamp<std::int64_t>(static_cast<std::int64_t>(crop_y) + crop_h, 0, frame_h);
	if (x1 <= x0 || y1 <= y0) {
		return {0, 0, buf_w, buf_h};
	}

	int left = 0;
	int right = buf_w;
	int top = 0;
	int bottom = buf_h;
	if (frame_w == buf_w) {
		left = static_cast<int>(x0);
		right = static_cast<int>(x1);
	} else {
		double const sx = static_cast<double>(buf_w) / static_cast<double>(frame_w);
		left = static_cast<int>(static_cast<double>(x0) * sx);
		right = static_cast<int>(static_cast<double>(x1) * sx);
	}
	if (frame_h == buf_h) {
		top = static_cast<int>(y0);
		bottom = static_cast<int>(y1);
	} else {
		double const sy = static_cast<double>(buf_h) / static_cast<double>(frame_h);
		top = static_cast<int>(static_cast<double>(y0) * sy);
		bottom = static_cast<int>(static_cast<double>(y1) * sy);
	}

	left = std::clamp(left, 0, buf_w - 2);
	top = std::clamp(top, 0, buf_h - 2);
	int const width = std::clamp(right - left, 2, buf_w - left);
	int const height = std::clamp(bottom - top, 2, buf_h - top);
	return {left, top, width, height};
}

// Normalizes an area-selection drag (handling inverted right-to-left / bottom-to-top drags),
// clamps it to the game frame, and rejects selections smaller than min_size in either axis.
inline CropRect Normalize_Area_Rect(int x0, int y0, int x1, int y1, int frame_w, int frame_h, int min_size = MIN_AREA_SELECT_PX)
{
	if (frame_w < 2 || frame_h < 2) {
		return {};
	}
	int const min_dim = std::max(min_size, 2);
	int const cx0 = std::clamp(x0, 0, frame_w);
	int const cy0 = std::clamp(y0, 0, frame_h);
	int const cx1 = std::clamp(x1, 0, frame_w);
	int const cy1 = std::clamp(y1, 0, frame_h);
	int const left = std::min(cx0, cx1);
	int const right = std::max(cx0, cx1);
	int const top = std::min(cy0, cy1);
	int const bottom = std::max(cy0, cy1);
	int const width = right - left;
	int const height = bottom - top;
	if (width < min_dim || height < min_dim) {
		return {};
	}
	return {left, top, width, height};
}

// Maps a rectangle in game-frame coordinates through the letterbox/pillarbox destination
// rectangle into physical drawable coordinates, clamped to the drawable bounds.
inline CropRect Map_Frame_Rect_To_Drawable(
	int rx, int ry, int rw, int rh,
	int frame_w, int frame_h,
	int dest_x, int dest_y, int dest_w, int dest_h,
	int drawable_w, int drawable_h)
{
	if (frame_w <= 0 || frame_h <= 0 || dest_w <= 0 || dest_h <= 0 || drawable_w < 2 || drawable_h < 2 || rw <= 0 || rh <= 0) {
		return {};
	}
	int const x0 = std::clamp(rx, 0, frame_w);
	int const y0 = std::clamp(ry, 0, frame_h);
	int const x1 = std::clamp(rx + rw, 0, frame_w);
	int const y1 = std::clamp(ry + rh, 0, frame_h);
	if (x1 <= x0 || y1 <= y0) {
		return {};
	}

	double const sx = static_cast<double>(dest_w) / static_cast<double>(frame_w);
	double const sy = static_cast<double>(dest_h) / static_cast<double>(frame_h);
	int left = dest_x + static_cast<int>(static_cast<double>(x0) * sx + 0.5);
	int right = dest_x + static_cast<int>(static_cast<double>(x1) * sx + 0.5);
	int top = dest_y + static_cast<int>(static_cast<double>(y0) * sy + 0.5);
	int bottom = dest_y + static_cast<int>(static_cast<double>(y1) * sy + 0.5);

	left = std::clamp(left, 0, drawable_w - 2);
	top = std::clamp(top, 0, drawable_h - 2);
	right = std::clamp(right, left + 2, drawable_w);
	bottom = std::clamp(bottom, top + 2, drawable_h);
	return {left, top, right - left, bottom - top};
}

// Computes the clean-shot crop rectangle inside RT_SCENE (1x) or _ZoomTarget (zoomed)
// from Tactical_Screen_Rect() and optional zoom destination bounds, clamped to frame size.
inline CropRect Compute_Clean_Tactical_Crop(
	int tact_x, int tact_y, int tact_w, int tact_h,
	int frame_w, int frame_h,
	bool zoomed,
	int zoom_dst_x, int zoom_dst_y, int zoom_dst_w, int zoom_dst_h)
{
	if (frame_w < 2 || frame_h < 2) {
		return {};
	}
	int x0 = 0;
	int y0 = 0;
	int x1 = frame_w;
	int y1 = frame_h;
	if (tact_w > 0 && tact_h > 0) {
		x0 = std::clamp(tact_x, 0, frame_w);
		y0 = std::clamp(tact_y, 0, frame_h);
		x1 = std::clamp(tact_x + tact_w, 0, frame_w);
		y1 = std::clamp(tact_y + tact_h, 0, frame_h);
	}
	if (zoomed && zoom_dst_w > 0 && zoom_dst_h > 0) {
		int const zx0 = std::clamp(zoom_dst_x, 0, frame_w);
		int const zy0 = std::clamp(zoom_dst_y, 0, frame_h);
		int const zx1 = std::clamp(zoom_dst_x + zoom_dst_w, 0, frame_w);
		int const zy1 = std::clamp(zoom_dst_y + zoom_dst_h, 0, frame_h);
		if (tact_w > 0 && tact_h > 0) {
			x0 = std::max(x0, zx0);
			y0 = std::max(y0, zy0);
			x1 = std::min(x1, zx1);
			y1 = std::min(y1, zy1);
		} else {
			x0 = zx0;
			y0 = zy0;
			x1 = zx1;
			y1 = zy1;
		}
	}
	if (x1 - x0 < 2 || y1 - y0 < 2) {
		return {};
	}
	return {x0, y0, x1 - x0, y1 - y0};
}

// Pure presentation-only state machine for area-selection drag capture.
struct AreaSelectState
{
	enum class Phase { Idle, Armed, Dragging };

	Phase Current = Phase::Idle;
	int StartX = 0;
	int StartY = 0;
	int CurX = 0;
	int CurY = 0;
	int FrameW = 0;
	int FrameH = 0;

	bool Active(void) const { return(Current != Phase::Idle); }
	bool Dragging(void) const { return(Current == Phase::Dragging); }

	void Start(int cursor_x, int cursor_y, int frame_w, int frame_h)
	{
		if (frame_w < 2 || frame_h < 2) {
			Cancel();
			return;
		}
		FrameW = frame_w;
		FrameH = frame_h;
		CurX = std::clamp(cursor_x, 0, frame_w);
		CurY = std::clamp(cursor_y, 0, frame_h);
		StartX = CurX;
		StartY = CurY;
		Current = Phase::Armed;
	}

	void Cancel(void)
	{
		Current = Phase::Idle;
		StartX = 0;
		StartY = 0;
		CurX = 0;
		CurY = 0;
	}

	void Mouse_Down(int x, int y)
	{
		if (Current == Phase::Idle) {
			return;
		}
		StartX = std::clamp(x, 0, FrameW);
		StartY = std::clamp(y, 0, FrameH);
		CurX = StartX;
		CurY = StartY;
		Current = Phase::Dragging;
	}

	void Mouse_Move(int x, int y)
	{
		if (Current == Phase::Idle) {
			return;
		}
		CurX = std::clamp(x, 0, FrameW);
		CurY = std::clamp(y, 0, FrameH);
	}

	bool Mouse_Up(int x, int y, CropRect & out_rect, int min_size = MIN_AREA_SELECT_PX)
	{
		out_rect = {};
		if (Current != Phase::Dragging) {
			Cancel();
			return(false);
		}
		CurX = std::clamp(x, 0, FrameW);
		CurY = std::clamp(y, 0, FrameH);
		out_rect = Normalize_Area_Rect(StartX, StartY, CurX, CurY, FrameW, FrameH, min_size);
		Cancel();
		return(out_rect.Width > 0 && out_rect.Height > 0);
	}
};

inline bool Clipboard_Allowed(bool option_on, bool is_background, bool is_benchmark, bool is_frame_checksum, bool is_shot_harness)
{
	return(option_on && !is_background && !is_benchmark && !is_frame_checksum && !is_shot_harness);
}

inline bool Folder_Open_Allowed(bool is_background, bool is_benchmark, bool is_frame_checksum, bool is_shot_harness)
{
	return(!is_background && !is_benchmark && !is_frame_checksum && !is_shot_harness);
}

// Fast linear conversion of 32-bit BGRA/RGBA rows to 24-bit BGR rows with 4-byte padded pitch.
inline void Convert_Rgba_To_Bgr24_Step1(std::uint8_t const * src, int width, int height, bool bgra, std::uint8_t * dst, int dst_pitch)
{
	if (src == nullptr || dst == nullptr || width <= 0 || height <= 0 || dst_pitch < width * 3) {
		return;
	}
	std::size_t const src_pitch = static_cast<std::size_t>(width) * 4u;
	if (bgra) {
		for (int y = 0; y < height; ++y) {
			std::uint8_t const * s = src + static_cast<std::size_t>(y) * src_pitch;
			std::uint8_t * d = dst + static_cast<std::size_t>(y) * static_cast<std::size_t>(dst_pitch);
			for (int x = 0; x < width; ++x) {
				d[0] = s[0];
				d[1] = s[1];
				d[2] = s[2];
				s += 4;
				d += 3;
			}
		}
	} else {
		for (int y = 0; y < height; ++y) {
			std::uint8_t const * s = src + static_cast<std::size_t>(y) * src_pitch;
			std::uint8_t * d = dst + static_cast<std::size_t>(y) * static_cast<std::size_t>(dst_pitch);
			for (int x = 0; x < width; ++x) {
				d[0] = s[2];
				d[1] = s[1];
				d[2] = s[0];
				s += 4;
				d += 3;
			}
		}
	}
}

// Builds a bottom-up 24-bit CF_DIB payload (40-byte BITMAPINFOHEADER + 4-byte aligned BGR rows)
// from top-down 24-bit BGR rows without touching the system clipboard.
inline bool Build_Dib24(int width, int height, std::uint8_t const * top_down_bgr, int src_stride, std::vector<std::uint8_t> & out_dib)
{
	out_dib.clear();
	if (width <= 0 || height <= 0 || top_down_bgr == nullptr) {
		return(false);
	}
	std::uint64_t const row_bytes = static_cast<std::uint64_t>(width) * 3ull;
	if (static_cast<std::uint64_t>(src_stride) < row_bytes) {
		return(false);
	}
	std::uint64_t const dst_stride = (row_bytes + 3ull) & ~3ull;
	std::uint64_t const pixel_bytes = dst_stride * static_cast<std::uint64_t>(height);
	std::uint64_t const total_bytes = 40ull + pixel_bytes;
	if (pixel_bytes > 0x7FFFFFFFull || total_bytes > 0x7FFFFFFFull) {
		return(false);
	}

	out_dib.assign(static_cast<std::size_t>(total_bytes), 0);
	auto put = [&out_dib](std::size_t offset, std::uint32_t value, int bytes) {
		for (int i = 0; i < bytes; ++i) {
			out_dib[offset + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(value >> (i * 8));
		}
	};
	put(0, 40u, 4);											// biSize
	put(4, static_cast<std::uint32_t>(width), 4);			// biWidth
	put(8, static_cast<std::uint32_t>(height), 4);			// biHeight (positive = bottom-up)
	put(12, 1u, 2);											// biPlanes
	put(14, 24u, 2);										// biBitCount
	put(16, 0u, 4);											// biCompression (BI_RGB)
	put(20, static_cast<std::uint32_t>(pixel_bytes), 4);	// biSizeImage

	std::uint8_t * dst_pixels = out_dib.data() + 40;
	for (int y = 0; y < height; ++y) {
		int const src_y = height - 1 - y;
		std::memcpy(
			dst_pixels + static_cast<std::size_t>(y) * static_cast<std::size_t>(dst_stride),
			top_down_bgr + static_cast<std::size_t>(src_y) * static_cast<std::size_t>(src_stride),
			static_cast<std::size_t>(row_bytes));
	}
	return(true);
}

// Pure rules deciding when a shell screen keeps a key instead of firing a global screenshot hotkey.
inline bool Shell_Owns_Global_Key(bool text_active, bool capturing_hotkey, int key, int vk_f1, int vk_f24)
{
	if (capturing_hotkey) {
		return(true);
	}
	int const code = key & 0xFF;
	bool const is_fn = (code >= vk_f1 && code <= vk_f24);
	return(text_active && !is_fn);
}

inline bool Wdt_Owns_Global_Key(bool holo, bool choosing, bool deploying, int key, int modifier_mask, int vk_f1, int theatre_count)
{
	if (!holo || choosing || deploying || (key & modifier_mask) != 0) {
		return(false);
	}
	int const code = key & 0xFF;
	return(code >= vk_f1 && code < vk_f1 + theatre_count);
}

// Thread-safe queue of GPU screenshot requests with out-of-order drop detection and a frame watchdog.
// An entry stays in Items only while awaiting GPU callback/read-back; writer-thread encoding is counted
// in Outstanding until Finish(), so slow disk I/O is never expired by the GPU frame watchdog.
template <class T>
class TicketQueue
{
	public:
		struct Entry
		{
			T Payload{};
			std::uint64_t SubmitFrame = 0;
			bool IsHdr = false;
			bool IsPlayer = false;
			std::string MatchPath;
			bool IsClean = false;
		};

		void Push(Entry entry)
		{
			std::lock_guard<std::mutex> lock(Lock);
			if (entry.IsPlayer) {
				UncapturedPlayer++;
			}
			Items.push_back(std::move(entry));
			Outstanding++;
		}

		// Updates crop geometry on entries waiting for GPU capture (called on the API thread before present).
		template <typename Fn>
		void Visit_Pending(Fn && fn)
		{
			std::lock_guard<std::mutex> lock(Lock);
			for (Entry & entry : Items) {
				fn(entry.Payload);
			}
		}

		// Pops the SDR entry matching filepath; any older SDR entries ahead of it were skipped by bgfx
		// and are returned in dropped_older so the caller can fail them out.
		bool Take_Matching_Sdr(char const * filepath, T & out_item, std::vector<T> & dropped_older)
		{
			std::lock_guard<std::mutex> lock(Lock);
			std::size_t match_idx = Items.size();
			if (filepath != nullptr && filepath[0] != '\0') {
				for (std::size_t i = 0; i < Items.size(); ++i) {
					if (!Items[i].IsHdr && !Items[i].IsClean && Items[i].MatchPath == filepath) {
						match_idx = i;
						break;
					}
				}
			}
			if (match_idx == Items.size()) {
				for (std::size_t i = 0; i < Items.size(); ++i) {
					if (!Items[i].IsHdr && !Items[i].IsClean) {
						match_idx = i;
						break;
					}
				}
			}
			if (match_idx == Items.size()) {
				return(false);
			}

			for (std::size_t i = 0; i < match_idx; ) {
				if (!Items[i].IsHdr && !Items[i].IsClean) {
					if (Items[i].IsPlayer && UncapturedPlayer > 0) {
						UncapturedPlayer--;
					}
					dropped_older.push_back(std::move(Items[i].Payload));
					Items.erase(Items.begin() + static_cast<std::ptrdiff_t>(i));
					match_idx--;
				} else {
					++i;
				}
			}

			if (Items[match_idx].IsPlayer && UncapturedPlayer > 0) {
				UncapturedPlayer--;
			}
			out_item = std::move(Items[match_idx].Payload);
			Items.erase(Items.begin() + static_cast<std::ptrdiff_t>(match_idx));
			return(true);
		}

		bool Take_Oldest_Hdr(T & out_item)
		{
			std::lock_guard<std::mutex> lock(Lock);
			for (std::size_t i = 0; i < Items.size(); ++i) {
				if (Items[i].IsHdr && !Items[i].IsClean) {
					if (Items[i].IsPlayer && UncapturedPlayer > 0) {
						UncapturedPlayer--;
					}
					out_item = std::move(Items[i].Payload);
					Items.erase(Items.begin() + static_cast<std::ptrdiff_t>(i));
					return(true);
				}
			}
			return(false);
		}

		void Take_All_Hdr(std::vector<T> & removed)
		{
			std::lock_guard<std::mutex> lock(Lock);
			for (auto it = Items.begin(); it != Items.end(); ) {
				if (it->IsHdr && !it->IsClean) {
					if (it->IsPlayer && UncapturedPlayer > 0) {
						UncapturedPlayer--;
					}
					removed.push_back(std::move(it->Payload));
					it = Items.erase(it);
				} else {
					++it;
				}
			}
		}

		bool Take_Oldest_Clean(T & out_item)
		{
			std::lock_guard<std::mutex> lock(Lock);
			for (std::size_t i = 0; i < Items.size(); ++i) {
				if (Items[i].IsClean) {
					if (Items[i].IsPlayer && UncapturedPlayer > 0) {
						UncapturedPlayer--;
					}
					out_item = std::move(Items[i].Payload);
					Items.erase(Items.begin() + static_cast<std::ptrdiff_t>(i));
					return(true);
				}
			}
			return(false);
		}

		void Take_All_Clean(std::vector<T> & removed)
		{
			std::lock_guard<std::mutex> lock(Lock);
			for (auto it = Items.begin(); it != Items.end(); ) {
				if (it->IsClean) {
					if (it->IsPlayer && UncapturedPlayer > 0) {
						UncapturedPlayer--;
					}
					removed.push_back(std::move(it->Payload));
					it = Items.erase(it);
				} else {
					++it;
				}
			}
		}

		bool Take_Front(T & out_item)
		{
			std::lock_guard<std::mutex> lock(Lock);
			if (Items.empty()) {
				return(false);
			}
			if (Items.front().IsPlayer && UncapturedPlayer > 0) {
				UncapturedPlayer--;
			}
			out_item = std::move(Items.front().Payload);
			Items.pop_front();
			return(true);
		}

		void Expire_Older_Than(std::uint64_t current_frame, std::uint64_t max_age_frames, std::vector<T> & expired, int & expired_hdr_count, int & expired_clean_count)
		{
			expired_hdr_count = 0;
			expired_clean_count = 0;
			std::lock_guard<std::mutex> lock(Lock);
			for (auto it = Items.begin(); it != Items.end(); ) {
				if (current_frame >= it->SubmitFrame && (current_frame - it->SubmitFrame) >= max_age_frames) {
					if (it->IsPlayer && UncapturedPlayer > 0) {
						UncapturedPlayer--;
					}
					if (it->IsClean) {
						expired_clean_count++;
					} else if (it->IsHdr) {
						expired_hdr_count++;
					}
					expired.push_back(std::move(it->Payload));
					it = Items.erase(it);
				} else {
					++it;
				}
			}
		}

		void Expire_Older_Than(std::uint64_t current_frame, std::uint64_t max_age_frames, std::vector<T> & expired, int & expired_hdr_count)
		{
			int expired_clean_count = 0;
			Expire_Older_Than(current_frame, max_age_frames, expired, expired_hdr_count, expired_clean_count);
		}

		void Finish(void)
		{
			{
				std::lock_guard<std::mutex> lock(Lock);
				if (Outstanding > 0) {
					Outstanding--;
				}
			}
			Idle.notify_all();
		}

		unsigned Pending(void)
		{
			std::lock_guard<std::mutex> lock(Lock);
			return(Outstanding);
		}

		unsigned Uncaptured_Player_Count(void)
		{
			std::lock_guard<std::mutex> lock(Lock);
			return(UncapturedPlayer);
		}

		bool Wait_Idle(std::chrono::milliseconds timeout)
		{
			std::unique_lock<std::mutex> lock(Lock);
			return(Idle.wait_for(lock, timeout, [this] { return(Outstanding == 0); }));
		}

		void Clear(void)
		{
			{
				std::lock_guard<std::mutex> lock(Lock);
				Items.clear();
				Outstanding = 0;
				UncapturedPlayer = 0;
			}
			Idle.notify_all();
		}

	private:
		std::mutex Lock;
		std::condition_variable Idle;
		std::deque<Entry> Items;
		unsigned Outstanding = 0;
		unsigned UncapturedPlayer = 0;
};

}	// namespace ScreenCapLogic
