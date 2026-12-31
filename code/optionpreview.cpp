/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "optionpreview.h"

#include "dbgprint.h"
#include "gpushell.h"
#include "shelldraw.h"
#include "shellvideo.h"

#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)


namespace {

using namespace OptionPreview;
using ClockType = std::chrono::steady_clock;

int const PREVIEW_PARTS = 2;
int const PREVIEW_RECENT = 6;					// scaled pictures kept
int const PREVIEW_MAX_SIZE = 4096;				// pixels a side
long const PREVIEW_MAX_BYTES = 64 * 1024 * 1024;
auto const PREVIEW_FILM_WAIT = std::chrono::milliseconds(100);
auto const PREVIEW_FILM_GIVE_UP = std::chrono::seconds(6);

// The layer shader shows a feed at this brightness; the preview has to match its still.
float const PREVIEW_FEED_GRADE = 0.85f;


struct ImageType {
	std::string Key;
	std::string Name;
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;
};

using ImagePtr = std::shared_ptr<ImageType const>;

struct JobType {
	std::string Key;
	std::string Name;
	std::wstring Path;
	Look Shown = Look::Cover;
	Filter Scaling = Filter::Linear;
	bool Whole = false;
	int Width = 0;
	int Height = 0;
};

struct ResultType {
	std::string Name;
	std::string Key;
	ImagePtr Image;		// null when the file could not be read
};

// A film's frame as decoded (ShellVideoClass::Fetch_Nv12) and the size it is wanted in.
struct FilmType {
	std::string Name;
	std::vector<uint8_t> Planes;
	int Width = 0;
	int Height = 0;
	bool Bt709 = true;
	bool Full = false;
	int OutWidth = 0;
	int OutHeight = 0;
};

struct FrameType {
	std::string Name;
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;
};


// The flat shell's moving grid shows wherever a page holds the mask's own value.
inline uint32_t Opaque(int r, int g, int b)
{
	uint32_t const rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
	return(0xFF000000u | (rgb == (ShellGrid::MASK_SENTINEL & 0xFFFFFFu) ? rgb + 1 : rgb));
}


bool Read_Picture(std::wstring const & path, int & width, int & height, std::vector<uint8_t> & rgb)
{
	FILE * file = _wfopen(path.c_str(), L"rb");
	if (file == nullptr) return(false);
	fseek(file, 0, SEEK_END);
	long const size = ftell(file);
	fseek(file, 0, SEEK_SET);
	std::vector<uint8_t> bytes((size_t)(size > 0 && size <= PREVIEW_MAX_BYTES ? size : 0));
	bool const read = !bytes.empty() && fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
	fclose(file);
	if (!read) return(false);

	int channels = 0;
	if (stbi_info_from_memory(bytes.data(), (int)bytes.size(), &width, &height, &channels) == 0
		|| width <= 0 || height <= 0 || width > PREVIEW_MAX_SIZE || height > PREVIEW_MAX_SIZE) {
		return(false);
	}
	stbi_uc * const pixels = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &width, &height, &channels, 3);
	if (pixels == nullptr) return(false);
	rgb.assign(pixels, pixels + (size_t)width * height * 3);
	stbi_image_free(pixels);
	return(true);
}


// What each pixel of a scaled row or column is made of: neighbouring source pixels and their shares.
struct AxisType {
	int Most = 0;
	std::vector<int> First;
	std::vector<int> Count;
	std::vector<float> Share;		// Most per pixel
};


/// <summary>
/// Spreads count pixels over length source pixels from start: the exact mean of what a pixel covers when the picture
/// shrinks, a straight blend of the two nearest when it grows.
/// </summary>
AxisType Make_Axis(double start, double length, int count, int limit)
{
	AxisType axis;
	double const step = length / count;
	axis.Most = std::max(2, (int)std::ceil(step) + 1);
	axis.First.resize((size_t)count);
	axis.Count.resize((size_t)count);
	axis.Share.assign((size_t)count * axis.Most, 0.0f);
	for (int at = 0; at < count; at++) {
		float * const share = axis.Share.data() + (size_t)at * axis.Most;
		double const from = start + at * step;
		if (step > 1.0) {
			double const to = from + step;
			int const first = std::clamp((int)std::floor(from), 0, limit - 1);
			int const last = std::clamp((int)std::ceil(to) - 1, first, std::min(limit - 1, first + axis.Most - 1));
			double sum = 0.0;
			for (int pixel = first; pixel <= last; pixel++) {
				double const covered = std::max(std::min(to, pixel + 1.0) - std::max(from, (double)pixel), 0.0);
				share[pixel - first] = (float)covered;
				sum += covered;
			}
			if (sum <= 0.0) {
				share[0] = 1.0f;
				sum = 1.0;
			}
			for (int pixel = first; pixel <= last; pixel++) {
				share[pixel - first] = (float)(share[pixel - first] / sum);
			}
			axis.First[(size_t)at] = first;
			axis.Count[(size_t)at] = last - first + 1;
		} else {
			double const centre = from + step * 0.5 - 0.5;
			double const base = std::floor(centre);
			int const first = std::clamp((int)base, 0, limit - 1);
			int const second = std::clamp((int)base + 1, 0, limit - 1);
			axis.First[(size_t)at] = first;
			axis.Count[(size_t)at] = second > first ? 2 : 1;
			share[0] = second > first ? (float)(1.0 - (centre - base)) : 1.0f;
			share[1] = second > first ? (float)(centre - base) : 0.0f;
		}
	}
	return(axis);
}


void Scale_Cover(std::vector<uint8_t> const & rgb, int width, int height, bool from_top, ImageType & image)
{
	BoxType const crop = Cover(width, height, image.Width, image.Height, from_top);
	AxisType const across = Make_Axis(crop.X, crop.W, image.Width, width);
	AxisType const down = Make_Axis(crop.Y, crop.H, image.Height, height);

	int const top = down.First.front();
	int const rows = down.First.back() + down.Count.back() - top;
	std::vector<float> lines((size_t)rows * image.Width * 3);
	for (int row = 0; row < rows; row++) {
		uint8_t const * const source = rgb.data() + (size_t)(top + row) * width * 3;
		float * target = lines.data() + (size_t)row * image.Width * 3;
		for (int x = 0; x < image.Width; x++, target += 3) {
			uint8_t const * pixel = source + (size_t)across.First[(size_t)x] * 3;
			float const * const share = across.Share.data() + (size_t)x * across.Most;
			float sum[3] = {};
			for (int at = 0; at < across.Count[(size_t)x]; at++, pixel += 3) {
				sum[0] += share[at] * pixel[0];
				sum[1] += share[at] * pixel[1];
				sum[2] += share[at] * pixel[2];
			}
			target[0] = sum[0];
			target[1] = sum[1];
			target[2] = sum[2];
		}
	}

	std::vector<float> line((size_t)image.Width * 3);
	for (int y = 0; y < image.Height; y++) {
		std::fill(line.begin(), line.end(), 0.5f);
		for (int at = 0; at < down.Count[(size_t)y]; at++) {
			float const share = down.Share[(size_t)y * down.Most + at];
			float const * const source = lines.data() + (size_t)(down.First[(size_t)y] - top + at) * image.Width * 3;
			for (size_t value = 0; value < line.size(); value++) {
				line[value] += share * source[value];
			}
		}
		uint32_t * const target = image.Pixels.data() + (size_t)y * image.Width;
		for (int x = 0; x < image.Width; x++) {
			float const * const pixel = line.data() + (size_t)x * 3;
			target[x] = Opaque(std::min((int)pixel[0], 255), std::min((int)pixel[1], 255), std::min((int)pixel[2], 255));
		}
	}
}


void Scale_Loupe(std::vector<uint8_t> const & rgb, int width, int height, ImageType & image)
{
	int const factor = Loupe_Factor(width, height, image.Width, image.Height);
	int const left = (width * factor - image.Width) / 2;
	int const top = (height * factor - image.Height) / 2;
	for (int y = 0; y < image.Height; y++) {
		uint8_t const * const source = rgb.data() + (size_t)((top + y) / factor) * width * 3;
		uint32_t * const target = image.Pixels.data() + (size_t)y * image.Width;
		for (int x = 0; x < image.Width; x++) {
			uint8_t const * const pixel = source + (size_t)((left + x) / factor) * 3;
			target[x] = Opaque(pixel[0], pixel[1], pixel[2]);
		}
	}
}


void Scale_Screen(std::vector<uint8_t> const & rgb, int width, int height, Filter filter, bool whole, ImageType & image)
{
	ScreenType const fit = Fit_Screen(width, height, image.Width, image.Height, whole);
	auto taps = [&](int source, int count, int limit) {
		std::vector<TapType> list((size_t)count);
		for (int at = 0; at < count; at++) {
			TapType & tap = list[(size_t)at];
			tap = Tap(source + (at + 0.5) / fit.Scale, fit.Scale, filter);
			tap.A = std::clamp(tap.A, 0, limit - 1);
			tap.B = std::clamp(tap.B, 0, limit - 1);
		}
		return(list);
	};
	std::vector<TapType> const across = taps(fit.SourceX, fit.W, width);
	std::vector<TapType> const down = taps(fit.SourceY, fit.H, height);

	std::fill(image.Pixels.begin(), image.Pixels.end(), 0xFF000000u);
	for (int y = 0; y < fit.H; y++) {
		int const row = fit.Y + y;
		if (row < 0 || row >= image.Height) continue;
		uint8_t const * const upper = rgb.data() + (size_t)down[(size_t)y].A * width * 3;
		uint8_t const * const lower = rgb.data() + (size_t)down[(size_t)y].B * width * 3;
		float const v = (float)down[(size_t)y].Share;
		uint32_t * const target = image.Pixels.data() + (size_t)row * image.Width;
		for (int x = 0; x < fit.W; x++) {
			int const column = fit.X + x;
			if (column < 0 || column >= image.Width) continue;
			TapType const & tap = across[(size_t)x];
			float const u = (float)tap.Share;
			int value[3];
			for (int channel = 0; channel < 3; channel++) {
				size_t const a = (size_t)tap.A * 3 + channel;
				size_t const b = (size_t)tap.B * 3 + channel;
				float const first = upper[a] * (1.0f - u) + upper[b] * u;
				float const second = lower[a] * (1.0f - u) + lower[b] * u;
				value[channel] = std::clamp((int)(first * (1.0f - v) + second * v + 0.5f), 0, 255);
			}
			target[column] = Opaque(value[0], value[1], value[2]);
		}
	}
}


ImagePtr Load_Picture(JobType const & job)
{
	int width = 0;
	int height = 0;
	std::vector<uint8_t> rgb;
	if (job.Width <= 0 || job.Height <= 0 || !Read_Picture(job.Path, width, height, rgb)) {
		return(ImagePtr());
	}
	auto image = std::make_shared<ImageType>();
	image->Key = job.Key;
	image->Name = job.Name;
	image->Width = job.Width;
	image->Height = job.Height;
	image->Pixels.resize((size_t)job.Width * job.Height);
	switch (job.Shown) {
		case Look::Loupe:	Scale_Loupe(rgb, width, height, *image); break;
		case Look::Screen:	Scale_Screen(rgb, width, height, job.Scaling, job.Whole, *image); break;
		default:			Scale_Cover(rgb, width, height, job.Shown == Look::Top, *image); break;
	}
	return(image);
}


/// <summary>
/// Converts a film's frame to the pane's own pixels with the layer shader's colours (fs_shell_layer.sc, mode 4).
/// </summary>
void Convert_Film(FilmType const & film, FrameType & frame)
{
	frame.Name = film.Name;
	frame.Width = film.OutWidth;
	frame.Height = film.OutHeight;
	frame.Pixels.resize((size_t)frame.Width * frame.Height);

	int const halfwidth = film.Width / 2;
	int const halfheight = film.Height / 2;
	struct SpotType {
		int A;
		int B;
		int Share;		// of B, out of 256
	};
	auto spots = [](double start, double length, int count, int limit) {
		std::vector<SpotType> list((size_t)count);
		for (int at = 0; at < count; at++) {
			double const centre = start + (at + 0.5) * length / count - 0.5;
			double const base = std::floor(centre);
			list[(size_t)at] = {std::clamp((int)base, 0, limit - 1), std::clamp((int)base + 1, 0, limit - 1), (int)((centre - base) * 256.0 + 0.5)};
		}
		return(list);
	};
	BoxType const crop = Cover(film.Width, film.Height, frame.Width, frame.Height);
	std::vector<SpotType> const lumax = spots(crop.X, crop.W, frame.Width, film.Width);
	std::vector<SpotType> const lumay = spots(crop.Y, crop.H, frame.Height, film.Height);
	std::vector<SpotType> const chromax = spots(crop.X * 0.5, crop.W * 0.5, frame.Width, halfwidth);
	std::vector<SpotType> const chromay = spots(crop.Y * 0.5, crop.H * 0.5, frame.Height, halfheight);

	int light[256], redv[256], greenu[256], greenv[256], blueu[256];
	for (int value = 0; value < 256; value++) {
		double const y = film.Full ? value : (value - 16) * 255.0 / 219.0;
		double const c = film.Full ? value - 128 : (value - 128) * 255.0 / 224.0;
		light[value] = (int)std::lround(y * 65536.0) + 32768;
		redv[value] = (int)std::lround(c * (film.Bt709 ? 1.5748 : 1.402) * 65536.0);
		greenu[value] = (int)std::lround(c * (film.Bt709 ? -0.187324 : -0.344136) * 65536.0);
		greenv[value] = (int)std::lround(c * (film.Bt709 ? -0.468124 : -0.714136) * 65536.0);
		blueu[value] = (int)std::lround(c * (film.Bt709 ? 1.8556 : 1.772) * 65536.0);
	}

	uint8_t const * const luma = film.Planes.data();
	uint8_t const * const chroma = luma + (size_t)film.Width * film.Height;
	std::vector<int> lumarow((size_t)film.Width);
	std::vector<int> chromarow((size_t)halfwidth * 2);
	for (int y = 0; y < frame.Height; y++) {
		SpotType const & ly = lumay[(size_t)y];
		SpotType const & cy = chromay[(size_t)y];
		uint8_t const * upper = luma + (size_t)ly.A * film.Width;
		uint8_t const * lower = luma + (size_t)ly.B * film.Width;
		for (int x = 0; x < film.Width; x++) {
			lumarow[(size_t)x] = upper[x] * (256 - ly.Share) + lower[x] * ly.Share;
		}
		upper = chroma + (size_t)cy.A * film.Width;
		lower = chroma + (size_t)cy.B * film.Width;
		for (int x = 0; x < halfwidth * 2; x++) {
			chromarow[(size_t)x] = upper[x] * (256 - cy.Share) + lower[x] * cy.Share;
		}
		uint32_t * const target = frame.Pixels.data() + (size_t)y * frame.Width;
		for (int x = 0; x < frame.Width; x++) {
			SpotType const & lx = lumax[(size_t)x];
			SpotType const & cx = chromax[(size_t)x];
			int const l = light[(lumarow[(size_t)lx.A] * (256 - lx.Share) + lumarow[(size_t)lx.B] * lx.Share + 32768) >> 16];
			int const u = (chromarow[(size_t)cx.A * 2] * (256 - cx.Share) + chromarow[(size_t)cx.B * 2] * cx.Share + 32768) >> 16;
			int const v = (chromarow[(size_t)cx.A * 2 + 1] * (256 - cx.Share) + chromarow[(size_t)cx.B * 2 + 1] * cx.Share + 32768) >> 16;
			target[x] = Opaque(std::clamp((l + redv[v]) >> 16, 0, 255), std::clamp((l + greenu[u] + greenv[v]) >> 16, 0, 255),
				std::clamp((l + blueu[u]) >> 16, 0, 255));
		}
	}
}


// Reads and scales pictures, and converts film frames for a page drawn in pixels, on a thread of its own.
class PreviewLoaderClass
{
	public:
		PreviewLoaderClass(void) = default;
		~PreviewLoaderClass(void)
		{
			{
				std::lock_guard<std::mutex> guard(Lock);
				Quit = true;
			}
			Wake.notify_all();
			if (Worker.joinable()) Worker.join();
		}
		PreviewLoaderClass(PreviewLoaderClass const &) = delete;
		PreviewLoaderClass & operator = (PreviewLoaderClass const &) = delete;

		// A part's newer wish replaces the one still waiting.
		void Load(int part, JobType && job)
		{
			{
				std::lock_guard<std::mutex> guard(Lock);
				Jobs[part] = std::move(job);
			}
			Start();
		}

		std::vector<ResultType> Take(void)
		{
			std::lock_guard<std::mutex> guard(Lock);
			return(std::exchange(Results, {}));
		}

		bool Film_Free(void)
		{
			std::lock_guard<std::mutex> guard(Lock);
			return(FilmStage == FILM_FREE);
		}

		// Only while Film_Free. The planes are exchanged for the last ones, so neither side allocates.
		void Convert(FilmType & film)
		{
			{
				std::lock_guard<std::mutex> guard(Lock);
				std::swap(Film, film);
				FilmStage = FILM_WAITING;
			}
			Start();
		}

		bool Take_Frame(FrameType & frame)
		{
			std::lock_guard<std::mutex> guard(Lock);
			if (FilmStage != FILM_DONE) return(false);
			std::swap(Frame, frame);
			FilmStage = FILM_FREE;
			return(true);
		}

	private:
		enum FilmStageType {FILM_FREE, FILM_WAITING, FILM_WORKING, FILM_DONE};

		void Start(void)
		{
			if (!Worker.joinable()) Worker = std::thread(&PreviewLoaderClass::Run, this);
			Wake.notify_all();
		}

		void Run(void)
		{
			std::unique_lock<std::mutex> guard(Lock);
			for (;;) {
				Wake.wait(guard, [this]() {return(Quit || Jobs[0] || Jobs[1] || FilmStage == FILM_WAITING);});
				if (Quit) return;
				for (std::optional<JobType> & wish : Jobs) {
					if (!wish) continue;
					JobType const job = std::move(*wish);
					wish.reset();
					guard.unlock();
					ImagePtr image = Load_Picture(job);
					guard.lock();
					Results.push_back({job.Name, job.Key, std::move(image)});
					if (Quit) return;
				}
				if (FilmStage == FILM_WAITING) {
					FilmStage = FILM_WORKING;
					guard.unlock();
					Convert_Film(Film, Frame);
					guard.lock();
					FilmStage = FILM_DONE;
				}
			}
		}

		std::thread Worker;
		std::mutex Lock;
		std::condition_variable Wake;
		bool Quit = false;
		std::optional<JobType> Jobs[PREVIEW_PARTS];
		std::vector<ResultType> Results;
		FilmStageType FilmStage = FILM_FREE;
		FilmType Film;			// the worker's own while FILM_WORKING, as is Frame
		FrameType Frame;
};

}


struct OptionPreviewClass::StateType
{
	struct SourceType {
		std::wstring Picture;
		std::wstring Film;
	};

	struct SlotType {
		std::string Key;				// what is wanted
		ImagePtr Shown;					// what is drawn until that is ready
		ClockType::time_point Since;	// when the wish last changed
		int X = 0;
		int Y = 0;
		int W = 0;
		int H = 0;

		bool Fits(void) const {return(Shown != nullptr && Shown->Width == W && Shown->Height == H);}
	};

	Page On = Page::None;
	SlotType Slots[PREVIEW_PARTS];
	std::map<std::string, SourceType> Sources;
	std::deque<ImagePtr> Recent;		// the newest first

	std::string Film;					// the picture whose film is playing
	ClockType::time_point FilmSince;
	ClockType::time_point FilmFetched;
	bool FilmShown = false;				// a frame of it is here
	bool Held = false;
	unsigned Frames = 0;
	RouteType Route = ROUTE_NONE;
	FilmType Decoded;
	FrameType Frame;
	bool Uploaded = false;
	unsigned Generation = 0;

	ShellVideoClass Player;
	PreviewLoaderClass Loader;

	SourceType & Source(std::string const & name)
	{
		auto const [at, fresh] = Sources.try_emplace(name);
		SourceType & source = at->second;
		if (fresh && !name.empty()) {
			std::wstring const base = L"Shell\\Preview\\" + std::wstring(name.begin(), name.end());
			wchar_t path[MAX_PATH * 2];
			for (wchar_t const * kind : {L".jpg", L".png"}) {
				if (source.Picture.empty() && Shell_Resolve_File((base + kind).c_str(), path, MAX_PATH * 2)) {
					source.Picture = path;
				}
			}
			if (!source.Picture.empty() && Shell_Resolve_File((base + L".mp4").c_str(), path, MAX_PATH * 2)) {
				source.Film = path;
			}
		}
		return(source);
	}

	bool Found(std::string const & name) {return(!Source(name).Picture.empty());}

	bool Film_Fits(void) const {return(FilmShown && Slots[0].Shown != nullptr && Slots[0].Shown->Name == Film);}

	void End_Film(void)
	{
		if (Film.empty()) return;
		Player.Pause(true);
		Film.clear();
		FilmShown = false;
	}

	void Keep(ImagePtr const & image)
	{
		std::erase_if(Recent, [&](ImagePtr const & other) {return(other->Key == image->Key);});
		Recent.push_front(image);
		while (Recent.size() > PREVIEW_RECENT) Recent.pop_back();
	}

	void Want(int index, PartType const & part, Filter scaling, bool whole)
	{
		SlotType & slot = Slots[index];
		std::string const * name = &part.Name;
		Look look = part.Shown;
		if (!Found(*name)) {
			if (slot.Fits()) return;
			name = &part.Standby;
			look = part.StandbyShown;
			if (!Found(*name)) return;
		}
		bool const screen = look == Look::Screen;
		char shape[80];
		snprintf(shape, sizeof(shape), "|%d|%dx%d|%d|%d", (int)look, slot.W, slot.H, screen ? (int)scaling : 0, (int)(screen && whole));
		std::string key = *name + shape;
		if (key == slot.Key) return;
		slot.Key = std::move(key);
		slot.Since = ClockType::now();
		for (ImagePtr const & image : Recent) {
			if (image->Key == slot.Key) {
				slot.Shown = image;
				Keep(ImagePtr(image));
				return;
			}
		}
		JobType job;
		job.Key = slot.Key;
		job.Name = *name;
		job.Path = Source(*name).Picture;
		job.Shown = look;
		job.Scaling = scaling;
		job.Whole = whole;
		job.Width = slot.W;
		job.Height = slot.H;
		Loader.Load(index, std::move(job));
	}

	// True when what is on show has changed, or a file turned out to be unusable.
	bool Take_Pictures(void)
	{
		bool changed = false;
		for (ResultType const & result : Loader.Take()) {
			if (result.Image == nullptr) {
				DebugString("Options preview: %s could not be read\n", result.Name.c_str());
				Source(result.Name) = SourceType();
			} else {
				Keep(result.Image);
			}
			for (SlotType & slot : Slots) {
				if (slot.Key != result.Key) continue;
				if (result.Image == nullptr) {
					slot.Key.clear();
				} else {
					slot.Shown = result.Image;
				}
				changed = true;
			}
		}
		return(changed);
	}

	// CHANGE_PICTURE when a film that had been showing has to give way to its still.
	ChangeType Pump_Film(RouteType route, unsigned pace)
	{
		Route = route;
		ImagePtr const & shown = Slots[0].Shown;
		if (!Film.empty() && (shown == nullptr || shown->Name != Film)) {
			End_Film();
		}
		if (route == ROUTE_NONE || shown == nullptr) {
			if (!Film.empty()) Player.Pause(true);
			return(CHANGE_NONE);
		}
		auto const now = ClockType::now();
		if (Film.empty()) {
			std::wstring const & path = Source(shown->Name).Film;
			if (path.empty() || shown->Key != Slots[0].Key || now - Slots[0].Since < PREVIEW_FILM_WAIT) {
				return(CHANGE_NONE);
			}
			Player.Pause(false);
			Player.Play(path, 0.0, 0.0, 10.0, 0, 0);
			Film = shown->Name;
			FilmSince = now;
			return(CHANGE_NONE);
		}

		Player.Pause(Held);
		if (Player.Failed() || (!Player.Started() && now - FilmSince > PREVIEW_FILM_GIVE_UP)) {
			DebugString("Options preview: the film of %s could not be played\n", Film.c_str());
			Source(Film).Film.clear();
			bool const showing = FilmShown;
			End_Film();
			return(showing ? CHANGE_PICTURE : CHANGE_NONE);
		}

		if (route == ROUTE_GPU) {
			bool const fresh = Player.Fetch_Nv12(Decoded.Planes, Decoded.Width, Decoded.Height, Decoded.Bt709, Decoded.Full);
			if (fresh || (FilmShown && (Generation != GpuShell_Generation() || !GpuShell_Has_Layer(HOLO_FEED_1)))) {
				GpuShell_Upload_Nv12(HOLO_FEED_1, Decoded.Planes.data(), Decoded.Width, Decoded.Height, Decoded.Bt709, Decoded.Full);
				Generation = GpuShell_Generation();
				Uploaded = true;
				FilmShown = true;
			}
			Frames += fresh;
			return(fresh ? CHANGE_FRAME : CHANGE_NONE);
		}

		bool const fresh = Loader.Take_Frame(Frame) && Frame.Name == Film;
		if (fresh) {
			FilmShown = true;
			Frames++;
		}
		if (now - FilmFetched >= std::chrono::milliseconds(pace) && Loader.Film_Free()
			&& Player.Fetch_Nv12(Decoded.Planes, Decoded.Width, Decoded.Height, Decoded.Bt709, Decoded.Full)) {
			Decoded.Name = Film;
			Decoded.OutWidth = Slots[0].W;
			Decoded.OutHeight = Slots[0].H;
			Loader.Convert(Decoded);
			FilmFetched = now;
		}
		return(fresh ? CHANGE_FRAME : CHANGE_NONE);
	}

	void Leave(void)
	{
		End_Film();
		for (SlotType & slot : Slots) slot = SlotType();
		On = Page::None;
		if (Uploaded) {
			GpuShell_Drop_Layer(HOLO_FEED_1);
			Uploaded = false;
		}
	}
};


OptionPreviewClass::OptionPreviewClass(void) :
	State(std::make_unique<StateType>())
{
}


// The film's layer stays for the holotable to free: the page's last frame can be presented until the next screen draws.
OptionPreviewClass::~OptionPreviewClass(void) = default;


bool OptionPreviewClass::Draw(ShellCanvasClass & canvas, RequestType const & request)
{
	StateType & state = *State;
	int const parts = Parts(request.On);
	if (request.On != state.On) {
		state.Leave();
		for (int part = 0; part < parts; part++) {
			if (!state.Found(request.Part[part].Standby)) return(false);
		}
		state.On = request.On;
	}
	if (parts == 0) return(false);

	float scale = 1.0f;
	float offx = 0.0f;
	float offy = 0.0f;
	canvas.Get_Transform(scale, offx, offy);
	for (int part = 0; part < parts; part++) {
		StateType::SlotType & slot = state.Slots[part];
		BoxType const box = Pane(request.On, part);
		slot.X = (int)std::floor(offx + (float)box.X * scale + 0.5f);
		slot.Y = (int)std::floor(offy + (float)box.Y * scale + 0.5f);
		slot.W = (int)std::floor(offx + (float)(box.X + box.W) * scale + 0.5f) - slot.X;
		slot.H = (int)std::floor(offy + (float)(box.Y + box.H) * scale + 0.5f) - slot.Y;
	}
	state.Take_Pictures();
	for (int part = 0; part < parts; part++) {
		state.Want(part, request.Part[part], request.Scaling, request.Whole);
		StateType::SlotType const & slot = state.Slots[part];
		if (slot.Fits()) {
			canvas.Draw_Premultiplied(slot.Shown->Pixels.data(), slot.W, slot.H, slot.X, slot.Y);
		}
	}

	int x, y, width, height;
	if (uint32_t const * const film = Film_Pixels(x, y, width, height)) {
		canvas.Draw_Premultiplied(film, width, height, x, y);
	}
	return(true);
}


OptionPreviewClass::ChangeType OptionPreviewClass::Pump(RouteType route, unsigned pace)
{
	bool const changed = State->Take_Pictures();
	ChangeType const film = State->Pump_Film(route, pace);
	return(changed ? CHANGE_PICTURE : film);
}


bool OptionPreviewClass::Film_Draw(HoloDrawType & ground, HoloDrawType & picture) const
{
	StateType const & state = *State;
	StateType::SlotType const & slot = state.Slots[0];
	if (state.Route != ROUTE_GPU || !state.Film_Fits() || !GpuShell_Has_Layer(HOLO_FEED_1) || slot.W <= 0 || slot.H <= 0) return(false);
	BoxType const box = Pane(state.On, 0);
	BoxType const crop = Cover(state.Decoded.Width, state.Decoded.Height, slot.W, slot.H);
	HoloRectType const rect = {(float)box.X, (float)box.Y, (float)box.W, (float)box.H};

	// Over black, an opacity above one only lifts the feed back to the picture's own brightness.
	ground = HoloDrawType();
	ground.Kind = HOLO_DRAW_FILL;
	ground.Argb = 0xFF000000u;
	ground.Rect = rect;
	picture = HoloDrawType();
	picture.Kind = HOLO_DRAW_FEED;
	picture.Layer = HOLO_FEED_1;
	picture.Rect = rect;
	picture.Opacity = 1.0f / PREVIEW_FEED_GRADE;
	picture.U0 = (float)(crop.X / state.Decoded.Width);
	picture.V0 = (float)(crop.Y / state.Decoded.Height);
	picture.U1 = (float)((crop.X + crop.W) / state.Decoded.Width);
	picture.V1 = (float)((crop.Y + crop.H) / state.Decoded.Height);
	return(true);
}


uint32_t const * OptionPreviewClass::Film_Pixels(int & x, int & y, int & width, int & height) const
{
	StateType const & state = *State;
	StateType::SlotType const & slot = state.Slots[0];
	if (!state.Film_Fits() || state.Frame.Name != state.Film || state.Frame.Width != slot.W || state.Frame.Height != slot.H) return(nullptr);
	x = slot.X;
	y = slot.Y;
	width = slot.W;
	height = slot.H;
	return(state.Frame.Pixels.data());
}


void OptionPreviewClass::Leave(void)
{
	if (State->On != Page::None) State->Leave();
}


bool OptionPreviewClass::Settled(bool film) const
{
	StateType & state = *State;
	for (int part = 0; part < Parts(state.On); part++) {
		StateType::SlotType const & slot = state.Slots[part];
		if (slot.Shown == nullptr || slot.Shown->Key != slot.Key) return(false);
	}
	if (!film || state.On == Page::None || state.Route == ROUTE_NONE) return(true);
	return(state.Source(state.Slots[0].Shown->Name).Film.empty() || state.Film_Fits());
}


unsigned OptionPreviewClass::Film_Frames(void) const
{
	return(State->Frames);
}


void OptionPreviewClass::Hold(bool hold)
{
	State->Held = hold;
	if (!State->Film.empty()) State->Player.Pause(hold);
}
