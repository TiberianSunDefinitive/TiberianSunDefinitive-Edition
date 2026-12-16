/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shelldraw.h"

#include "_surface.h"
#include "dsurface.h"
#include "logocolor.h"
#include "shellblend.h"
#include "shellskin.h"
#include "surface.h"
#include "win.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <list>
#include <unordered_map>

namespace Gdiplus {
	using std::min;
	using std::max;
}

#include <objidl.h>
#include <gdiplus.h>

#pragma comment(lib, "gdiplus.lib")


namespace {

struct ShellFontEntry
{
	ShellFontType Type;
	int SizeKey;
	Gdiplus::Font * Font;
};

bool _Started = false;
ULONG_PTR _Token = 0;
Gdiplus::PrivateFontCollection * _Collection = nullptr;
Gdiplus::FontFamily * _Families[SHELL_FONT_COUNT] = {};
int _FamilyStyles[SHELL_FONT_COUNT] = {};
std::vector<ShellFontEntry> _Fonts;

struct ShellImageEntry
{
	std::string Name;
	Gdiplus::Bitmap * Image;
};

std::vector<ShellImageEntry> _Images;

/*
**	Text is the costly part of every frame: GDI+ lays a string out twice to measure and draw
**	it, and once per letter for spaced text. Each string is rendered once as a coverage mask
**	at the display's scale and blended from then on.
*/
struct TextMaskType
{
	std::vector<uint8_t> Coverage;
	int Width;
	int Height;
	int Pad;
};

std::unordered_map<std::string, TextMaskType> _TextMasks;
std::unordered_map<std::string, float> _TextWidths;
size_t _TextMaskBytes = 0;
size_t const TEXT_MASK_BUDGET = 48u * 1024u * 1024u;
size_t const TEXT_WIDTH_BUDGET = 40000;


/*
**	Where a frame's drawing time goes, reported with a slow frame.
*/
enum DrawStatType {
	STAT_TEXT_NEW,
	STAT_TEXT,
	STAT_FILL,
	STAT_SHAPES,
	STAT_IMAGES,
	STAT_DARKEN,

	STAT_COUNT
};
long long _DrawTicks[STAT_COUNT] = {};
int _DrawCalls[STAT_COUNT] = {};

struct DrawTimerType
{
	DrawTimerType(int stat) : Stat(stat) {QueryPerformanceCounter(&Start);}
	~DrawTimerType(void)
	{
		LARGE_INTEGER end;
		QueryPerformanceCounter(&end);
		_DrawTicks[Stat] += end.QuadPart - Start.QuadPart;
		_DrawCalls[Stat]++;
	}
	int Stat;
	LARGE_INTEGER Start;
};

/*
**	Pictures already scaled to the size they are drawn at, shared by every canvas so a screen
**	opened again finds them ready. The least recently drawn go first when the cache is full.
*/
std::list<ShellCanvasClass::ScaledImageType> _ScaledCache;
size_t _ScaledBytes = 0;
unsigned _ScaledClock = 0;
size_t const SCALED_BUDGET = 128u * 1024u * 1024u;
size_t const SCALED_LIMIT = 512;


ShellCanvasClass::ScaledImageType * Find_Scaled(void const * source, int width, int height, int devw, int devh, uint32_t sum)
{
	for (ShellCanvasClass::ScaledImageType & entry : _ScaledCache) {
		if (entry.Source == source && entry.SourceWidth == width && entry.SourceHeight == height && entry.Width == devw && entry.Height == devh && entry.Sum == sum) {
			entry.Used = ++_ScaledClock;
			return(&entry);
		}
	}
	return(nullptr);
}


// Resamples with the exact coverage of each source pixel under a device pixel when shrinking and
// by repetition when enlarging, one axis at a time.
void Area_Resample(uint32_t const * source, int sw, int sh, uint32_t * dest, int dw, int dh)
{
	struct Tap {int First; int Count; };
	auto build = [](int from, int to, std::vector<Tap> & taps, std::vector<float> & weights) {
		taps.resize(to);
		weights.clear();
		for (int i = 0; i < to; i++) {
			if (to >= from) {
				taps[i].First = std::min(from - 1, (int)(((i + 0.5f) * from) / to));
				taps[i].Count = 1;
				weights.push_back(1.0f);
				continue;
			}
			double a = (double)i * from / to;
			double b = (double)(i + 1) * from / to;
			int first = (int)floor(a);
			int last = std::min(from, (int)ceil(b));
			taps[i].First = first;
			taps[i].Count = last - first;
			for (int k = first; k < last; k++) {
				weights.push_back((float)((std::min(b, (double)k + 1.0) - std::max(a, (double)k)) / (b - a)));
			}
		}
	};
	std::vector<Tap> xtaps, ytaps;
	std::vector<float> xweights, yweights;
	build(sw, dw, xtaps, xweights);
	build(sh, dh, ytaps, yweights);

	std::vector<float> middle((size_t)dw * sh * 4);
	size_t at = 0;
	for (int x = 0; x < dw; x++) {
		for (int y = 0; y < sh; y++) {
			float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
			for (int k = 0; k < xtaps[x].Count; k++) {
				uint32_t pixel = source[(size_t)y * sw + xtaps[x].First + k];
				float weight = xweights[at + k];
				sum[0] += weight * (float)((pixel >> 16) & 255);
				sum[1] += weight * (float)((pixel >> 8) & 255);
				sum[2] += weight * (float)(pixel & 255);
				sum[3] += weight * (float)(pixel >> 24);
			}
			float * out = &middle[((size_t)x * sh + y) * 4];
			for (int c = 0; c < 4; c++) out[c] = sum[c];
		}
		at += xtaps[x].Count;
	}

	at = 0;
	for (int y = 0; y < dh; y++) {
		for (int x = 0; x < dw; x++) {
			float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
			for (int k = 0; k < ytaps[y].Count; k++) {
				float const * in = &middle[((size_t)x * sh + ytaps[y].First + k) * 4];
				float weight = yweights[at + k];
				for (int c = 0; c < 4; c++) sum[c] += weight * in[c];
			}
			unsigned r = (unsigned)std::clamp((int)(sum[0] + 0.5f), 0, 255);
			unsigned g = (unsigned)std::clamp((int)(sum[1] + 0.5f), 0, 255);
			unsigned b = (unsigned)std::clamp((int)(sum[2] + 0.5f), 0, 255);
			unsigned a = (unsigned)std::clamp((int)(sum[3] + 0.5f), 0, 255);
			dest[(size_t)y * dw + x] = (a << 24) | (r << 16) | (g << 8) | b;
		}
		at += ytaps[y].Count;
	}
}


ShellCanvasClass::ScaledImageType * Keep_Scaled(ShellCanvasClass::ScaledImageType && entry)
{
	size_t bytes = entry.Pixels.size() * sizeof(uint32_t);
	while (!_ScaledCache.empty() && (_ScaledBytes + bytes > SCALED_BUDGET || _ScaledCache.size() >= SCALED_LIMIT)) {
		auto oldest = std::min_element(_ScaledCache.begin(), _ScaledCache.end(), [](auto const & a, auto const & b) {return(a.Used < b.Used);});
		_ScaledBytes -= oldest->Pixels.size() * sizeof(uint32_t);
		_ScaledCache.erase(oldest);
	}
	entry.Used = ++_ScaledClock;
	_ScaledBytes += bytes;
	_ScaledCache.push_back(std::move(entry));
	return(&_ScaledCache.back());
}


// Blends 0 - 255 by 0 - 255 and divides by 255, exactly, without a division.
inline unsigned Mul_255(unsigned value, unsigned alpha)
{
	unsigned product = value * alpha + 128;
	return((product + (product >> 8)) >> 8);
}


std::string Text_Key(char const * text, int font, float size, float tracking, float scale)
{
	char head[64];
	snprintf(head, sizeof(head), "%d|%d|%d|%d|", font, (int)(size * 16.0f + 0.5f), (int)(tracking * 1000.0f + 0.5f), (int)(scale * 4096.0f + 0.5f));
	return(std::string(head) + text);
}


Gdiplus::Color Make_Color(unsigned rgb, int alpha)
{
	return(Gdiplus::Color((BYTE)std::clamp(alpha, 0, 255), (BYTE)(rgb >> 16), (BYTE)(rgb >> 8), (BYTE)rgb));
}


void Game_Directory(wchar_t * path, int size)
{
	GetModuleFileNameW(NULL, path, size);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) {
		slash[1] = L'\0';
	} else {
		path[0] = L'\0';
	}
}


Gdiplus::FontFamily * Find_Private_Family(wchar_t const * want, wchar_t const * prefer)
{
	if (_Collection == nullptr) {
		return(nullptr);
	}

	int count = _Collection->GetFamilyCount();
	if (count <= 0) {
		return(nullptr);
	}

	std::vector<Gdiplus::FontFamily> families(count);
	int found = 0;
	_Collection->GetFamilies(count, families.data(), &found);

	Gdiplus::FontFamily * fallback = nullptr;
	for (int index = 0; index < found; index++) {
		wchar_t name[LF_FACESIZE] = {};
		families[index].GetFamilyName(name);
		if (wcsstr(name, want) == nullptr) {
			continue;
		}
		if (prefer == nullptr || wcsstr(name, prefer) != nullptr) {
			delete fallback;
			return(families[index].Clone());
		}
		if (fallback == nullptr) {
			fallback = families[index].Clone();
		}
	}
	return(fallback);
}


Gdiplus::FontFamily * System_Family(wchar_t const * first, wchar_t const * second)
{
	Gdiplus::FontFamily * family = new Gdiplus::FontFamily(first);
	if (family->GetLastStatus() == Gdiplus::Ok) {
		return(family);
	}
	delete family;

	family = new Gdiplus::FontFamily(second);
	if (family->GetLastStatus() == Gdiplus::Ok) {
		return(family);
	}
	delete family;

	return(Gdiplus::FontFamily::GenericSansSerif()->Clone());
}


void Load_Fonts(void)
{
	wchar_t directory[MAX_PATH];
	Game_Directory(directory, MAX_PATH);

	static wchar_t const * const _files[] = {
		L"Fonts\\Michroma-Regular.ttf",
		L"Fonts\\IBMPlexMono-SemiBold.ttf",
		L"Fonts\\IBMPlexMono-Medium.ttf",
	};

	_Collection = new Gdiplus::PrivateFontCollection;
	for (wchar_t const * file : _files) {
		wchar_t path[MAX_PATH * 2];
		wcscpy(path, directory);
		wcscat(path, file);
		if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
			_Collection->AddFontFile(path);
		}
	}

	// Missing private fonts fall back to faces Windows 10 and later always carry.
	_Families[SHELL_FONT_DISPLAY] = Find_Private_Family(L"Michroma", nullptr);
	if (_Families[SHELL_FONT_DISPLAY] == nullptr) {
		_Families[SHELL_FONT_DISPLAY] = System_Family(L"Bahnschrift", L"Segoe UI");
	}

	_Families[SHELL_FONT_MONO] = Find_Private_Family(L"Plex Mono", L"SemiBold");
	if (_Families[SHELL_FONT_MONO] == nullptr) {
		_Families[SHELL_FONT_MONO] = System_Family(L"Consolas", L"Courier New");
		_FamilyStyles[SHELL_FONT_MONO] = Gdiplus::FontStyleBold;
	}

	_Families[SHELL_FONT_BODY] = System_Family(L"Segoe UI", L"Arial");

	_Families[SHELL_FONT_BODY_BOLD] = System_Family(L"Segoe UI Semibold", L"Segoe UI");
	wchar_t name[LF_FACESIZE] = {};
	_Families[SHELL_FONT_BODY_BOLD]->GetFamilyName(name);
	if (wcsstr(name, L"Semibold") == nullptr) {
		_FamilyStyles[SHELL_FONT_BODY_BOLD] = Gdiplus::FontStyleBold;
	}
}


Gdiplus::Font * Get_Font(ShellFontType type, float size)
{
	int key = (int)(size * 4.0f + 0.5f);
	for (ShellFontEntry const & entry : _Fonts) {
		if (entry.Type == type && entry.SizeKey == key) {
			return(entry.Font);
		}
	}

	Gdiplus::Font * font = new Gdiplus::Font(_Families[type], key / 4.0f, _FamilyStyles[type], Gdiplus::UnitPixel);
	_Fonts.push_back({type, key, font});
	return(font);
}


// Shell art lives in the Shell folder beside the executable, so it is never part of a mix.
Gdiplus::Bitmap * Get_Image(char const * name)
{
	for (ShellImageEntry const & entry : _Images) {
		if (_stricmp(entry.Name.c_str(), name) == 0) {
			return(entry.Image);
		}
	}

	wchar_t path[MAX_PATH * 2];
	Game_Directory(path, MAX_PATH);
	wcscat(path, L"Shell\\");
	size_t length = wcslen(path);
	MultiByteToWideChar(CP_ACP, 0, name, -1, path + length, (int)(MAX_PATH * 2 - length));

	Gdiplus::Bitmap * image = nullptr;
	if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
		image = Gdiplus::Bitmap::FromFile(path);
		if (image != nullptr && image->GetLastStatus() != Gdiplus::Ok) {
			delete image;
			image = nullptr;
		}
	}
	_Images.push_back({name, image});
	return(image);
}


Gdiplus::StringFormat const * Typographic(void)
{
	static Gdiplus::StringFormat * _format = nullptr;
	if (_format == nullptr) {
		_format = Gdiplus::StringFormat::GenericTypographic()->Clone();
		_format->SetFormatFlags(_format->GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces | Gdiplus::StringFormatFlagsNoWrap);
	}
	return(_format);
}


int To_Wide(char const * text, wchar_t * wide, int size)
{
	int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, size);
	if (length <= 0) {
		length = MultiByteToWideChar(CP_ACP, 0, text, -1, wide, size);
	}
	return(length > 0 ? length - 1 : 0);
}

}


/// <summary>
/// Starts GDI+ and loads the shell's typefaces. Safe to call repeatedly.
/// </summary>
/// <returns>bool; Can the shell draw?</returns>
bool Shell_Graphics_Startup(void)
{
	if (_Started) {
		return(true);
	}

	Gdiplus::GdiplusStartupInput input;
	if (Gdiplus::GdiplusStartup(&_Token, &input, NULL) != Gdiplus::Ok) {
		return(false);
	}

	_Started = true;
	Load_Fonts();
	return(true);
}


/// <summary>
/// Reports the pixel size of a picture in the Shell folder.
/// </summary>
/// <returns>bool; Was the picture found?</returns>
bool Shell_Image_Size(char const * name, int & width, int & height)
{
	if (!Shell_Graphics_Startup()) {
		return(false);
	}
	Gdiplus::Bitmap * image = Get_Image(name);
	if (image == nullptr) {
		return(false);
	}
	width = (int)image->GetWidth();
	height = (int)image->GetHeight();
	return(true);
}


/// <summary>
/// Loads a picture from the Shell folder into straight-alpha ARGB32 pixels (0xAARRGGBB),
/// scaled to fit within max_dim while preserving aspect ratio, with optional house-colour tint.
/// </summary>
bool Shell_Load_Image_ARGB(char const * name, int max_dim, int & width, int & height, std::vector<uint32_t> & pixels, uint32_t tint)
{
	width = 0;
	height = 0;
	pixels.clear();
	if (!Shell_Graphics_Startup() || max_dim <= 0) {
		return(false);
	}
	Gdiplus::Bitmap * image = Get_Image(name);
	if (image == nullptr) {
		return(false);
	}
	int const src_w = (int)image->GetWidth();
	int const src_h = (int)image->GetHeight();
	if (src_w <= 0 || src_h <= 0) {
		return(false);
	}
	int dst_w = src_w;
	int dst_h = src_h;
	if (src_w > max_dim || src_h > max_dim) {
		if (src_w >= src_h) {
			dst_w = max_dim;
			dst_h = std::max(1, (int)std::lround((double)src_h * max_dim / src_w));
		} else {
			dst_h = max_dim;
			dst_w = std::max(1, (int)std::lround((double)src_w * max_dim / src_h));
		}
	}
	std::vector<uint32_t> premul((size_t)dst_w * (size_t)dst_h, 0u);
	{
		Gdiplus::Bitmap target(dst_w, dst_h, dst_w * 4, PixelFormat32bppPARGB, (BYTE *)premul.data());
		Gdiplus::Graphics graphics(&target);
		graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
		graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		graphics.DrawImage(image, Gdiplus::Rect(0, 0, dst_w, dst_h), 0, 0, src_w, src_h, Gdiplus::UnitPixel);
		graphics.Flush(Gdiplus::FlushIntentionSync);
	}
	pixels.resize((size_t)dst_w * (size_t)dst_h, 0u);
	for (size_t i = 0; i < premul.size(); i++) {
		uint32_t const p = premul[i];
		unsigned const a = (p >> 24) & 0xFFu;
		if (a == 0u) {
			pixels[i] = 0u;
			continue;
		}
		unsigned r = std::min(255u, (((p >> 16) & 0xFFu) * 255u + a / 2u) / a);
		unsigned g = std::min(255u, (((p >> 8) & 0xFFu) * 255u + a / 2u) / a);
		unsigned b = std::min(255u, ((p & 0xFFu) * 255u + a / 2u) / a);
		if (tint != LogoColor::NO_TINT) {
			uint32_t const mapped = LogoColor::Map_Pixel((r << 16) | (g << 8) | b, tint);
			r = (mapped >> 16) & 0xFFu;
			g = (mapped >> 8) & 0xFFu;
			b = mapped & 0xFFu;
		}
		pixels[i] = (a << 24) | (r << 16) | (g << 8) | b;
	}
	width = dst_w;
	height = dst_h;
	return(true);
}


bool Shell_Surface_Is_565(void)
{
	return(DSurface::Build_Hicolor_Pixel(0, 255, 0) == 0x07E0);
}


/// <summary>
/// Copies a full-screen 16-bit image onto a surface of the same pixel format.
/// </summary>
void Shell_Copy_16(Surface & surface, uint16_t const * source, int sourcewidth, int sourceheight)
{
	int width = std::min(sourcewidth, surface.Get_Width());
	int height = std::min(sourceheight, surface.Get_Height());

	uint8_t * dest = (uint8_t *)surface.Lock();
	if (dest == nullptr) {
		return;
	}

	int stride = surface.Stride();
	for (int y = 0; y < height; y++) {
		memcpy(dest + y * stride, source + y * sourcewidth, width * sizeof(uint16_t));
	}
	surface.Unlock();
}


ShellCanvasClass::ShellCanvasClass(void) :
	Width(0),
	Height(0),
	Alpha(false),
	Pixels(),
	Bitmap(nullptr),
	Graphics(nullptr),
	Scale(1.0f),
	OffX(0.0f),
	OffY(0.0f),
	ClipLeft(0),
	ClipTop(0),
	ClipRight(0),
	ClipBottom(0)
{
}


ShellCanvasClass::~ShellCanvasClass(void)
{
	Release();
}


void ShellCanvasClass::Release(void)
{
	delete Graphics;
	Graphics = nullptr;
	delete Bitmap;
	Bitmap = nullptr;
}


/// <summary>
/// Sizes the canvas in device pixels, discarding its contents.
/// </summary>
/// <returns>bool; Is the canvas usable?</returns>
bool ShellCanvasClass::Resize(int width, int height, bool alpha)
{
	if (!Shell_Graphics_Startup() || width <= 0 || height <= 0) {
		return(false);
	}

	if (width == Width && height == Height && alpha == Alpha && Graphics != nullptr) {
		return(true);
	}

	Release();
	Width = width;
	Height = height;
	Alpha = alpha;
	Pixels.assign((size_t)width * height, alpha ? 0u : 0xFF000000u);

	Bitmap = new Gdiplus::Bitmap(width, height, width * 4, alpha ? PixelFormat32bppPARGB : PixelFormat32bppRGB, (BYTE *)Pixels.data());
	Graphics = new Gdiplus::Graphics(Bitmap);
	Graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	Graphics->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
	Graphics->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
	Graphics->SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
	Scale = 1.0f;
	OffX = OffY = 0.0f;
	ClipLeft = ClipTop = 0;
	ClipRight = width;
	ClipBottom = height;
	return(true);
}


/// <summary>
/// Maps design units onto the canvas. One design unit is one pixel at 3840 x 2160.
/// </summary>
void ShellCanvasClass::Set_Transform(float scale, float offsetx, float offsety)
{
	if (Graphics == nullptr) return;
	Graphics->ResetTransform();
	Graphics->TranslateTransform(offsetx, offsety);
	Graphics->ScaleTransform(scale, scale);
	Scale = scale;
	OffX = offsetx;
	OffY = offsety;
}


void ShellCanvasClass::Reset_Transform(void)
{
	if (Graphics == nullptr) return;
	Graphics->ResetTransform();
	Scale = 1.0f;
	OffX = OffY = 0.0f;
}


void ShellCanvasClass::Set_Clip(float x, float y, float width, float height)
{
	if (Graphics == nullptr) return;
	Graphics->SetClip(Gdiplus::RectF(x, y, width, height));
	ClipLeft = std::clamp((int)floorf(OffX + x * Scale), 0, Width);
	ClipTop = std::clamp((int)floorf(OffY + y * Scale), 0, Height);
	ClipRight = std::clamp((int)ceilf(OffX + (x + width) * Scale), 0, Width);
	ClipBottom = std::clamp((int)ceilf(OffY + (y + height) * Scale), 0, Height);
}


void ShellCanvasClass::Clear_Clip(void)
{
	if (Graphics == nullptr) return;
	Graphics->ResetClip();
	ClipLeft = ClipTop = 0;
	ClipRight = Width;
	ClipBottom = Height;
}


void ShellCanvasClass::Clear(unsigned rgb)
{
	uint32_t value = 0xFF000000u | rgb;
	std::fill(Pixels.begin(), Pixels.end(), value);
}


void ShellCanvasClass::Clear_Transparent(void)
{
	Sync();
	std::fill(Pixels.begin(), Pixels.end(), Alpha ? 0u : 0xFF000000u);
}


/// <summary>
/// Fills a rectangle by writing the pixels directly. The shell's rectangles are all square to
/// the screen, and GDI+ smooths every edge of them at a cost that adds up at 4K.
/// </summary>
void ShellCanvasClass::Fill(float x, float y, float width, float height, unsigned rgb, int alpha)
{
	if (Graphics == nullptr || width <= 0.0f || height <= 0.0f || alpha <= 0) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::FILL, rgb, alpha);

	int left = std::max((int)floorf(OffX + x * Scale + 0.5f), ClipLeft);
	int top = std::max((int)floorf(OffY + y * Scale + 0.5f), ClipTop);
	int right = std::min((int)floorf(OffX + (x + width) * Scale + 0.5f), ClipRight);
	int bottom = std::min((int)floorf(OffY + (y + height) * Scale + 0.5f), ClipBottom);

	// A sliver thinner than a pixel still shows, as a thin rule should.
	if (right == left && width > 0.0f && left < ClipRight) right = left + 1;
	if (bottom == top && height > 0.0f && top < ClipBottom) bottom = top + 1;
	if (left >= right || top >= bottom) return;

	DrawTimerType timer(STAT_FILL);
	uint32_t color = 0xFF000000u | (rgb & 0xFFFFFF);
	if (alpha >= 255) {
		for (int row = top; row < bottom; row++) {
			std::fill(Pixels.begin() + (size_t)row * Width + left, Pixels.begin() + (size_t)row * Width + right, color);
		}
		return;
	}

	unsigned a = (unsigned)alpha;
	if (Alpha) {
		for (int row = top; row < bottom; row++) {
			uint32_t * target = Pixels.data() + (size_t)row * Width + left;
			for (int column = left; column < right; column++, target++) {
				*target = ShellBlend::Over(*target, (rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, a);
			}
		}
		return;
	}
	unsigned keep = 255 - a;
	unsigned red = ((rgb >> 16) & 0xFF) * a;
	unsigned green = ((rgb >> 8) & 0xFF) * a;
	unsigned blue = (rgb & 0xFF) * a;
	for (int row = top; row < bottom; row++) {
		uint32_t * target = Pixels.data() + (size_t)row * Width + left;
		for (int column = left; column < right; column++, target++) {
			uint32_t pixel = *target;
			unsigned r = Mul_255(1, red + ((pixel >> 16) & 0xFF) * keep);
			unsigned g = Mul_255(1, green + ((pixel >> 8) & 0xFF) * keep);
			unsigned b = Mul_255(1, blue + (pixel & 0xFF) * keep);
			*target = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}


void ShellCanvasClass::Frame(float x, float y, float width, float height, float thickness, unsigned rgb, int alpha)
{
	if (Graphics == nullptr) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::STROKE, rgb, alpha);
	thickness = std::min(thickness, std::min(width, height) / 2.0f);
	Fill(x, y, width, thickness, rgb, alpha);
	Fill(x, y + height - thickness, width, thickness, rgb, alpha);
	Fill(x, y + thickness, thickness, height - thickness * 2.0f, rgb, alpha);
	Fill(x + width - thickness, y + thickness, thickness, height - thickness * 2.0f, rgb, alpha);
}


void ShellCanvasClass::Line(float x1, float y1, float x2, float y2, float thickness, unsigned rgb, int alpha, bool dashed)
{
	if (Graphics == nullptr) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::STROKE, rgb, alpha);

	DrawTimerType timer(STAT_SHAPES);

	// Straight rules are rectangles.
	if (!dashed && (x1 == x2 || y1 == y2)) {
		float half = thickness / 2.0f;
		if (y1 == y2) {
			Fill(std::min(x1, x2), y1 - half, fabsf(x2 - x1), thickness, rgb, alpha);
		} else {
			Fill(x1 - half, std::min(y1, y2), thickness, fabsf(y2 - y1), rgb, alpha);
		}
		return;
	}

	Gdiplus::Pen pen(Make_Color(rgb, alpha), thickness);
	if (dashed) {
		Gdiplus::REAL pattern[] = {3.0f, 3.0f};
		pen.SetDashPattern(pattern, 2);
	}
	Graphics->DrawLine(&pen, x1, y1, x2, y2);
}


void ShellCanvasClass::Polygon(float const * xy, int count, unsigned rgb, int alpha)
{
	if (Graphics == nullptr || count < 3) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::FILL, rgb, alpha);
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::PointF points[32];
	count = std::min(count, 32);
	for (int index = 0; index < count; index++) {
		points[index] = Gdiplus::PointF(xy[index * 2], xy[index * 2 + 1]);
	}
	Gdiplus::SolidBrush brush(Make_Color(rgb, alpha));
	Graphics->FillPolygon(&brush, points, count);
}


void ShellCanvasClass::Polygon_Any(float const * xy, int count, unsigned rgb, int alpha)
{
	if (Graphics == nullptr || count < 3) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::FILL, rgb, alpha);
	DrawTimerType timer(STAT_SHAPES);
	std::vector<Gdiplus::PointF> points(count);
	for (int index = 0; index < count; index++) {
		points[index] = Gdiplus::PointF(xy[index * 2], xy[index * 2 + 1]);
	}
	Gdiplus::SolidBrush brush(Make_Color(rgb, alpha));
	Graphics->FillPolygon(&brush, points.data(), count);
}


void ShellCanvasClass::Polyline(float const * xy, int count, float thickness, unsigned rgb, int alpha, bool closed, bool round)
{
	if (Graphics == nullptr || count < 2) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::STROKE, rgb, alpha);
	DrawTimerType timer(STAT_SHAPES);
	std::vector<Gdiplus::PointF> points(count);
	for (int index = 0; index < count; index++) {
		points[index] = Gdiplus::PointF(xy[index * 2], xy[index * 2 + 1]);
	}
	Gdiplus::Pen pen(Make_Color(rgb, alpha), thickness);
	pen.SetLineJoin(round ? Gdiplus::LineJoinRound : Gdiplus::LineJoinMiter);
	if (round) {
		pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
	}
	if (closed) {
		Graphics->DrawPolygon(&pen, points.data(), count);
	} else {
		Graphics->DrawLines(&pen, points.data(), count);
	}
}


void ShellCanvasClass::Ellipse(float cx, float cy, float rx, float ry, unsigned rgb, int alpha)
{
	if (Graphics == nullptr) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::FILL, rgb, alpha);
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::SolidBrush brush(Make_Color(rgb, alpha));
	Graphics->FillEllipse(&brush, cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
}


void ShellCanvasClass::Ellipse_Outline(float cx, float cy, float rx, float ry, float thickness, unsigned rgb, int alpha)
{
	if (Graphics == nullptr) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::STROKE, rgb, alpha);
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::Pen pen(Make_Color(rgb, alpha), thickness);
	Graphics->DrawEllipse(&pen, cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
}


void ShellCanvasClass::Arc(float cx, float cy, float rx, float ry, float startdeg, float sweepdeg, float thickness, unsigned rgb, int alpha)
{
	if (Graphics == nullptr) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::STROKE, rgb, alpha);
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::Pen pen(Make_Color(rgb, alpha), thickness);
	Graphics->DrawArc(&pen, cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, startdeg, sweepdeg);
}


void ShellCanvasClass::Pie(float cx, float cy, float rx, float ry, float startdeg, float sweepdeg, unsigned rgb, int alpha)
{
	if (Graphics == nullptr) return;
	if (Skin != nullptr) Skin->Map(ShellSkin::FILL, rgb, alpha);
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::SolidBrush brush(Make_Color(rgb, alpha));
	Graphics->FillPie(&brush, cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, startdeg, sweepdeg);
}


/// <summary>
/// Measures a line of text in design units, including letter spacing.
/// </summary>
/// <param name="tracking">Extra space after each character, as a fraction of the size.</param>
float ShellCanvasClass::Measure(char const * text, ShellFontType font, float size, float tracking)
{
	if (Graphics == nullptr || text == nullptr || *text == '\0') return(0.0f);

	std::string key = Text_Key(text, font, size, tracking, 1.0f);
	auto found = _TextWidths.find(key);
	if (found != _TextWidths.end()) {
		return(found->second);
	}

	wchar_t wide[512];
	int length = To_Wide(text, wide, 512);
	Gdiplus::Font * gfont = Get_Font(font, size);

	float total = 0.0f;
	if (tracking == 0.0f) {
		Gdiplus::RectF bounds;
		Graphics->MeasureString(wide, length, gfont, Gdiplus::PointF(0, 0), Typographic(), &bounds);
		total = bounds.Width;
	} else {
		for (int index = 0; index < length; index++) {
			Gdiplus::RectF bounds;
			Graphics->MeasureString(&wide[index], 1, gfont, Gdiplus::PointF(0, 0), Typographic(), &bounds);
			total += bounds.Width + (index + 1 < length ? tracking * size : 0.0f);
		}
	}

	if (_TextWidths.size() >= TEXT_WIDTH_BUDGET) {
		_TextWidths.clear();
	}
	_TextWidths[key] = total;
	return(total);
}


/// <summary>
/// Blends a coverage mask onto the canvas in one color, inside the clip.
/// </summary>
void ShellCanvasClass::Blit_Coverage(uint8_t const * coverage, int width, int height, int x, int y, unsigned rgb, int alpha)
{
	int left = std::max(x, ClipLeft);
	int top = std::max(y, ClipTop);
	int right = std::min(x + width, ClipRight);
	int bottom = std::min(y + height, ClipBottom);
	if (left >= right || top >= bottom) return;

	unsigned red = (rgb >> 16) & 0xFF;
	unsigned green = (rgb >> 8) & 0xFF;
	unsigned blue = rgb & 0xFF;
	unsigned strength = (unsigned)std::clamp(alpha, 0, 255);

	for (int row = top; row < bottom; row++) {
		uint8_t const * mask = coverage + (size_t)(row - y) * width + (left - x);
		uint32_t * target = Pixels.data() + (size_t)row * Width + left;
		for (int column = left; column < right; column++, mask++, target++) {
			unsigned a = *mask;
			if (a == 0) continue;
			if (strength != 255) a = Mul_255(a, strength);
			if (Alpha) {
				*target = ShellBlend::Over(*target, red, green, blue, a);
				continue;
			}
			if (a == 255) {
				*target = 0xFF000000u | (red << 16) | (green << 8) | blue;
				continue;
			}
			unsigned keep = 255 - a;
			uint32_t pixel = *target;
			unsigned r = Mul_255(1, red * a + ((pixel >> 16) & 0xFF) * keep);
			unsigned g = Mul_255(1, green * a + ((pixel >> 8) & 0xFF) * keep);
			unsigned b = Mul_255(1, blue * a + (pixel & 0xFF) * keep);
			*target = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}


/// <summary>
/// Draws a line of text whose top edge sits at y.
/// </summary>
/// <returns>float; The width of the text drawn, in design units.</returns>
float ShellCanvasClass::Text(float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
	ShellAlignType align, float tracking, int alpha)
{
	if (Graphics == nullptr || text == nullptr || *text == '\0') return(0.0f);
	if (Skin != nullptr) Skin->Map(ShellSkin::TEXT, rgb, alpha);

	float width = Measure(text, font, size, tracking);
	if (align == SHELL_ALIGN_CENTER) {
		x -= width / 2.0f;
	} else if (align == SHELL_ALIGN_RIGHT) {
		x -= width;
	}

	std::string key = Text_Key(text, font, size, tracking, Scale);
	auto found = _TextMasks.find(key);
	if (found == _TextMasks.end()) {
		DrawTimerType timer(STAT_TEXT_NEW);
		if (_TextMaskBytes > TEXT_MASK_BUDGET) {
			_TextMasks.clear();
			_TextMaskBytes = 0;
		}

		// Rendered white on clear at the display's scale; the alpha channel is the coverage.
		TextMaskType mask;
		mask.Pad = 4 + (int)ceilf(size * Scale * 0.25f);
		mask.Width = (int)ceilf(width * Scale) + mask.Pad * 2;
		mask.Height = (int)ceilf(size * Scale * 1.6f) + mask.Pad * 2;
		mask.Coverage.assign((size_t)mask.Width * mask.Height, 0);

		std::vector<uint32_t> argb((size_t)mask.Width * mask.Height, 0);
		{
			Gdiplus::Bitmap image(mask.Width, mask.Height, mask.Width * 4, PixelFormat32bppPARGB, (BYTE *)argb.data());
			Gdiplus::Graphics graphics(&image);
			graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
			graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
			graphics.TranslateTransform((float)mask.Pad, (float)mask.Pad);
			graphics.ScaleTransform(Scale, Scale);

			wchar_t wide[512];
			int length = To_Wide(text, wide, 512);
			Gdiplus::Font * gfont = Get_Font(font, size);
			Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
			if (tracking == 0.0f) {
				graphics.DrawString(wide, length, gfont, Gdiplus::PointF(0.0f, 0.0f), Typographic(), &brush);
			} else {
				float pen = 0.0f;
				for (int index = 0; index < length; index++) {
					graphics.DrawString(&wide[index], 1, gfont, Gdiplus::PointF(pen, 0.0f), Typographic(), &brush);
					Gdiplus::RectF bounds;
					graphics.MeasureString(&wide[index], 1, gfont, Gdiplus::PointF(0, 0), Typographic(), &bounds);
					pen += bounds.Width + tracking * size;
				}
			}
			graphics.Flush(Gdiplus::FlushIntentionSync);
		}
		for (size_t index = 0; index < argb.size(); index++) {
			mask.Coverage[index] = (uint8_t)(argb[index] >> 24);
		}
		_TextMaskBytes += mask.Coverage.size() + key.size();
		found = _TextMasks.emplace(key, std::move(mask)).first;
	}

	TextMaskType const & mask = found->second;
	int devx = (int)floorf(OffX + x * Scale + 0.5f) - mask.Pad;
	int devy = (int)floorf(OffY + y * Scale + 0.5f) - mask.Pad;
	DrawTimerType timer(STAT_TEXT);
	Blit_Coverage(mask.Coverage.data(), mask.Width, mask.Height, devx, devy, rgb, alpha);
	return(width);
}


void ShellCanvasClass::Sync(void)
{
	if (Graphics != nullptr) {
		Graphics->Flush(Gdiplus::FlushIntentionSync);
	}
}


void Shell_Flush_Text_Cache(void)
{
	_TextMasks.clear();
	_TextWidths.clear();
	_TextMaskBytes = 0;
}


/// <summary>
/// Draws a block of 32-bit pixels, scaled into the destination rectangle.
/// </summary>
void ShellCanvasClass::Draw_Pixels(uint32_t const * pixels, int width, int height, float x, float y, float dstwidth, float dstheight, int alpha, bool area)
{
	if (Graphics == nullptr || pixels == nullptr || width <= 0 || height <= 0) return;
	DrawTimerType timer(STAT_IMAGES);

	/*
	**	A picture drawn the same way frame after frame (a map preview, a backdrop) is scaled
	**	once with GDI+'s filtering, and copied straight in from then on.
	*/
	if (alpha >= 255) {
		int left = (int)floorf(OffX + x * Scale + 0.5f);
		int top = (int)floorf(OffY + y * Scale + 0.5f);
		int devw = (int)floorf(OffX + (x + dstwidth) * Scale + 0.5f) - left;
		int devh = (int)floorf(OffY + (y + dstheight) * Scale + 0.5f) - top;
		if (devw > 0 && devh > 0) {
			uint32_t sum = 2166136261u;
			size_t total = (size_t)width * height;
			size_t step = std::max<size_t>(1, total / 4096);
			for (size_t at = 0; at < total; at += step) {
				sum = (sum ^ pixels[at]) * 16777619u;
			}
			ScaledImageType * found = Find_Scaled(pixels, width, height, devw, devh, sum);
			if (found == nullptr) {
				ScaledImageType entry;
				entry.Source = pixels;
				entry.SourceWidth = width;
				entry.SourceHeight = height;
				entry.Width = devw;
				entry.Height = devh;
				entry.Sum = sum;
				entry.Pixels.assign((size_t)devw * devh, 0xFF000000u);
				if (devw == width && devh == height) {
					memcpy(entry.Pixels.data(), pixels, total * sizeof(uint32_t));
				} else if (area) {
					Area_Resample(pixels, width, height, entry.Pixels.data(), devw, devh);
				} else {
					Gdiplus::Bitmap source(width, height, width * 4, PixelFormat32bppRGB, (BYTE *)pixels);
					Gdiplus::Bitmap target(devw, devh, devw * 4, PixelFormat32bppRGB, (BYTE *)entry.Pixels.data());
					Gdiplus::Graphics graphics(&target);
					graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
					graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
					Gdiplus::ImageAttributes clamp;
					clamp.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
					graphics.DrawImage(&source, Gdiplus::Rect(0, 0, devw, devh), 0, 0, width, height, Gdiplus::UnitPixel, &clamp);
					graphics.Flush(Gdiplus::FlushIntentionSync);
				}
				found = Keep_Scaled(std::move(entry));
			}

			Graphics->Flush(Gdiplus::FlushIntentionSync);
			int x0 = std::max(left, ClipLeft);
			int y0 = std::max(top, ClipTop);
			int x1 = std::min(left + devw, ClipRight);
			int y1 = std::min(top + devh, ClipBottom);
			for (int row = y0; row < y1; row++) {
				uint32_t * target = Pixels.data() + (size_t)row * Width + x0;
				memcpy(target, found->Pixels.data() + (size_t)(row - top) * devw + (x0 - left), (size_t)std::max(0, x1 - x0) * sizeof(uint32_t));
				if (Alpha) {
					// The source's top byte is unused in an opaque picture.
					for (int column = x0; column < x1; column++, target++) *target |= 0xFF000000u;
				}
			}
			return;
		}
	}

	Gdiplus::Bitmap source(width, height, width * 4, PixelFormat32bppRGB, (BYTE *)pixels);
	Gdiplus::RectF dest(x, y, dstwidth, dstheight);

	if (alpha >= 255) {
		Graphics->DrawImage(&source, dest, 0.0f, 0.0f, (float)width, (float)height, Gdiplus::UnitPixel);
		return;
	}

	Gdiplus::ColorMatrix matrix = {{
		{1, 0, 0, 0, 0},
		{0, 1, 0, 0, 0},
		{0, 0, 1, 0, 0},
		{0, 0, 0, alpha / 255.0f, 0},
		{0, 0, 0, 0, 1},
	}};
	Gdiplus::ImageAttributes attributes;
	attributes.SetColorMatrix(&matrix);
	Graphics->DrawImage(&source, dest, 0.0f, 0.0f, (float)width, (float)height, Gdiplus::UnitPixel, &attributes);
}


/// <summary>
/// Draws a picture from the Shell folder, with its transparency.
/// </summary>
/// <returns>bool; Was the picture found and drawn?</returns>
bool ShellCanvasClass::Draw_Image(char const * name, float x, float y, float width, float height, int alpha, uint32_t tint)
{
	if (Graphics == nullptr) return(false);
	Gdiplus::Bitmap * image = Get_Image(name);
	if (image == nullptr) return(false);
	DrawTimerType timer(STAT_IMAGES);

	/*
	**	A picture is scaled to its size on screen once, with its transparency kept, and
	**	blended straight in from then on.
	*/
	int left = (int)floorf(OffX + x * Scale + 0.5f);
	int top = (int)floorf(OffY + y * Scale + 0.5f);
	int devw = (int)floorf(OffX + (x + width) * Scale + 0.5f) - left;
	int devh = (int)floorf(OffY + (y + height) * Scale + 0.5f) - top;
	if (devw <= 0 || devh <= 0) return(true);

	// A tinted copy is kept apart from the plain one under a key no plain picture has.
	uint32_t const key = (tint == LogoColor::NO_TINT) ? 0 : (0x01000000u | (tint & 0xFFFFFFu));
	ScaledImageType * found = Find_Scaled(image, (int)image->GetWidth(), (int)image->GetHeight(), devw, devh, key);
	if (found == nullptr) {
		ScaledImageType entry;
		entry.Source = (uint32_t const *)image;
		entry.SourceWidth = (int)image->GetWidth();
		entry.SourceHeight = (int)image->GetHeight();
		entry.Width = devw;
		entry.Height = devh;
		entry.Sum = key;
		entry.Pixels.assign((size_t)devw * devh, 0);
		{
			Gdiplus::Bitmap target(devw, devh, devw * 4, PixelFormat32bppPARGB, (BYTE *)entry.Pixels.data());
			Gdiplus::Graphics graphics(&target);
			graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
			graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
			graphics.DrawImage(image, Gdiplus::Rect(0, 0, devw, devh), 0, 0, entry.SourceWidth, entry.SourceHeight, Gdiplus::UnitPixel);
			graphics.Flush(Gdiplus::FlushIntentionSync);
		}
		if (tint != LogoColor::NO_TINT) {
			// The pixels are premultiplied: recolour the straight colour, then premultiply again.
			for (uint32_t & pixel : entry.Pixels) {
				unsigned a = pixel >> 24;
				if (a == 0) continue;
				unsigned r = std::min(255u, (((pixel >> 16) & 0xFF) * 255u + a / 2) / a);
				unsigned g = std::min(255u, (((pixel >> 8) & 0xFF) * 255u + a / 2) / a);
				unsigned b = std::min(255u, ((pixel & 0xFF) * 255u + a / 2) / a);
				uint32_t mapped = LogoColor::Map_Pixel((r << 16) | (g << 8) | b, tint);
				pixel = (a << 24) | (Mul_255((mapped >> 16) & 0xFF, a) << 16) | (Mul_255((mapped >> 8) & 0xFF, a) << 8) | Mul_255(mapped & 0xFF, a);
			}
		}
		found = Keep_Scaled(std::move(entry));
	}

	Sync();
	unsigned strength = (unsigned)std::clamp(alpha, 0, 255);
	int x0 = std::max(left, ClipLeft);
	int y0 = std::max(top, ClipTop);
	int x1 = std::min(left + devw, ClipRight);
	int y1 = std::min(top + devh, ClipBottom);
	for (int row = y0; row < y1; row++) {
		uint32_t const * source = found->Pixels.data() + (size_t)(row - top) * devw + (x0 - left);
		uint32_t * target = Pixels.data() + (size_t)row * Width + x0;
		for (int column = x0; column < x1; column++, source++, target++) {
			uint32_t pixel = *source;
			unsigned a = pixel >> 24;
			if (a == 0) continue;
			if (Alpha) {
				*target = ShellBlend::Over_Premultiplied(*target, pixel, strength);
				continue;
			}
			unsigned r = (pixel >> 16) & 0xFF;
			unsigned g = (pixel >> 8) & 0xFF;
			unsigned b = pixel & 0xFF;
			if (strength != 255) {
				a = Mul_255(a, strength);
				r = Mul_255(r, strength);
				g = Mul_255(g, strength);
				b = Mul_255(b, strength);
			}
			unsigned keep = 255 - a;
			uint32_t back = *target;
			r += Mul_255((back >> 16) & 0xFF, keep);
			g += Mul_255((back >> 8) & 0xFF, keep);
			b += Mul_255(back & 0xFF, keep);
			*target = 0xFF000000u | (std::min(r, 255u) << 16) | (std::min(g, 255u) << 8) | std::min(b, 255u);
		}
	}
	return(true);
}


/// <summary>
/// Blends the whole canvas toward black.
/// </summary>
/// <param name="alpha">How much black to blend in, 0 to 255.</param>
void ShellCanvasClass::Darken(int alpha)
{
	DrawTimerType timer(STAT_DARKEN);
	Sync();

	if (Alpha) {
		unsigned veil = (unsigned)std::clamp(alpha, 0, 255);
		for (uint32_t & pixel : Pixels) {
			pixel = ShellBlend::Darken(pixel, veil);
		}
		return;
	}

	// Two channels at a time: red and blue share one multiply, green takes another.
	uint32_t keep = (uint32_t)(255 - std::clamp(alpha, 0, 255)) + 1;
	for (uint32_t & pixel : Pixels) {
		uint32_t redblue = (((pixel & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
		uint32_t green = (((pixel & 0x0000FF00u) * keep) >> 8) & 0x0000FF00u;
		pixel = 0xFF000000u | redblue | green;
	}
}


/// <summary>
/// Converts the canvas to 16-bit pixels and places it at x, y in the destination,
/// clipping to the destination's bounds.
/// </summary>
/// <param name="deststride">The destination's row pitch, in pixels.</param>
void ShellCanvasClass::Copy_To_16(uint16_t * dest, int deststride, int destwidth, int destheight, int x, int y) const
{
	bool is565 = Shell_Surface_Is_565();

	int startx = std::max(0, -x);
	int starty = std::max(0, -y);
	int endx = std::min(Width, destwidth - x);
	int endy = std::min(Height, destheight - y);

	for (int row = starty; row < endy; row++) {
		uint32_t const * source = Pixels.data() + (size_t)row * Width;
		uint16_t * target = dest + (size_t)(row + y) * deststride + x;
		if (is565) {
			for (int column = startx; column < endx; column++) {
				uint32_t pixel = source[column];
				target[column] = (uint16_t)(((pixel >> 8) & 0xF800) | ((pixel >> 5) & 0x07E0) | ((pixel >> 3) & 0x001F));
			}
		} else {
			for (int column = startx; column < endx; column++) {
				uint32_t pixel = source[column];
				target[column] = (uint16_t)(((pixel >> 9) & 0x7C00) | ((pixel >> 6) & 0x03E0) | ((pixel >> 3) & 0x001F));
			}
		}
	}
}


void ShellCanvasClass::Copy_To_Surface(Surface & surface, int x, int y) const
{
	uint8_t * dest = (uint8_t *)surface.Lock();
	if (dest == nullptr) {
		return;
	}
	Copy_To_16((uint16_t *)dest, surface.Stride() / 2, surface.Get_Width(), surface.Get_Height(), x, y);
	surface.Unlock();
}


void ShellCanvasClass::Draw_Premultiplied(uint32_t const * pixels, int width, int height, int x, int y)
{
	if (Graphics == nullptr || pixels == nullptr) return;
	Sync();
	DrawTimerType timer(STAT_IMAGES);
	int const x0 = std::max(x, ClipLeft);
	int const y0 = std::max(y, ClipTop);
	int const x1 = std::min(x + width, ClipRight);
	int const y1 = std::min(y + height, ClipBottom);
	for (int row = y0; row < y1; row++) {
		uint32_t const * source = pixels + (size_t)(row - y) * width + (x0 - x);
		uint32_t * target = Pixels.data() + (size_t)row * Width + x0;
		for (int column = x0; column < x1; column++, source++, target++) {
			if (*source == 0) continue;
			if (Alpha) {
				*target = ShellBlend::Over_Premultiplied(*target, *source);
			} else {
				*target = ShellBlend::Over_Premultiplied(*target | 0xFF000000u, *source) | 0xFF000000u;
			}
		}
	}
}


void ShellCanvasClass::Copy_Premultiplied(uint32_t * dest, int deststride, int x, int y, int width, int height) const
{
	if (dest == nullptr) return;
	int x0 = std::max(x, 0);
	int y0 = std::max(y, 0);
	int x1 = std::min(x + width, Width);
	int y1 = std::min(y + height, Height);
	for (int row = y0; row < y1; row++) {
		memcpy(dest + (size_t)(row - y) * deststride + (x0 - x), Pixels.data() + (size_t)row * Width + x0, (size_t)std::max(0, x1 - x0) * sizeof(uint32_t));
	}
}


/// <summary>
/// Describes where the drawing time went since the last call, and starts counting again.
/// </summary>
std::string Shell_Draw_Profile(void)
{
	static char const * const _names[STAT_COUNT] = {"new text", "text", "fills", "shapes", "images", "darken"};
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	std::string out;
	for (int stat = 0; stat < STAT_COUNT; stat++) {
		char part[64];
		snprintf(part, sizeof(part), "%s%s %.1f/%d", out.empty() ? "" : ", ", _names[stat], _DrawTicks[stat] * 1000.0 / frequency.QuadPart, _DrawCalls[stat]);
		out += part;
		_DrawTicks[stat] = 0;
		_DrawCalls[stat] = 0;
	}
	return(out);
}


/// <summary>
/// Renders a crisp 2:1 dimetric diamond grid covering the full viewport with smooth edge/vignette fade.
/// </summary>
void Shell_Draw_Grid(ShellCanvasClass & canvas, float scroll_x, float scroll_y)
{
	int const width = canvas.Get_Width();
	int const height = canvas.Get_Height();
	uint32_t * const pixels = canvas.Get_Pixels();
	if (pixels == nullptr || width <= 0 || height <= 0) {
		return;
	}
	canvas.Sync();

	uint32_t const gr = (SHELL_GRID >> 16) & 0xFFu;
	uint32_t const gg = (SHELL_GRID >> 8) & 0xFFu;
	uint32_t const gb = SHELL_GRID & 0xFFu;

	ShellGrid::Render_Grid(width, height, scroll_x, scroll_y, [&](int x, int y, uint32_t alpha) {
		uint32_t & dst = pixels[(size_t)y * (size_t)width + (size_t)x];
		if (alpha >= 255u) {
			dst = 0xFF000000u | (gr << 16) | (gg << 8) | gb;
			return;
		}
		uint32_t const keep = 255u - alpha;
		uint32_t const dr = (dst >> 16) & 0xFFu;
		uint32_t const dg = (dst >> 8) & 0xFFu;
		uint32_t const db = dst & 0xFFu;
		uint32_t const r = (gr * alpha + dr * keep + 127u) / 255u;
		uint32_t const g = (gg * alpha + dg * keep + 127u) / 255u;
		uint32_t const b = (gb * alpha + db * keep + 127u) / 255u;
		dst = 0xFF000000u | (r << 16) | (g << 8) | b;
	});
}


void Shell_Grid_Scroll_At(int64_t ticks, int64_t freq, float & scroll_x, float & scroll_y)
{
	static int64_t start_ticks = ticks;
	double const seconds = (freq > 0 && ticks >= start_ticks)
		? static_cast<double>(ticks - start_ticks) / static_cast<double>(freq)
		: 0.0;
	ShellGrid::Wrap_Scroll(seconds, scroll_x, scroll_y);
}


void Shell_Draw_Grid_Masked_16(
	uint16_t * dest16,
	int dest_stride,
	uint32_t const * mask_pixels,
	unsigned mask_rgb,
	int width,
	int height,
	float scroll_x,
	float scroll_y
)
{
	if (dest16 == nullptr || mask_pixels == nullptr || width <= 0 || height <= 0 || dest_stride < width) {
		return;
	}

	uint32_t const sentinel = 0xFF000000u | (mask_rgb & 0xFFFFFFu);
	bool const is565 = Shell_Surface_Is_565();

	uint32_t const br = (SHELL_BLACK >> 16) & 0xFFu;
	uint32_t const bg = (SHELL_BLACK >> 8) & 0xFFu;
	uint32_t const bb = SHELL_BLACK & 0xFFu;
	uint32_t const gr = (SHELL_GRID >> 16) & 0xFFu;
	uint32_t const gg = (SHELL_GRID >> 8) & 0xFFu;
	uint32_t const gb = SHELL_GRID & 0xFFu;

	static uint8_t const _bayer4[4][4] = {
		{  0,  8,  2, 10 },
		{ 12,  4, 14,  6 },
		{  3, 11,  1,  9 },
		{ 15,  7, 13,  5 }
	};

	ShellGrid::Render_Grid(width, height, scroll_x, scroll_y, [&](int x, int y, uint32_t alpha) {
		size_t const src_idx = (size_t)y * (size_t)width + (size_t)x;
		if (mask_pixels[src_idx] != sentinel) {
			return;
		}
		uint32_t const keep = 255u - alpha;
		uint32_t const d = (uint32_t)_bayer4[y & 3][x & 3];
		uint32_t r = (gr * alpha + br * keep + 127u) / 255u;
		uint32_t g = (gg * alpha + bg * keep + 127u) / 255u;
		uint32_t b = (gb * alpha + bb * keep + 127u) / 255u;
		uint32_t const d5 = (d * 8u) >> 4;
		r = std::min(255u, r + d5);
		b = std::min(255u, b + d5);
		if (is565) {
			g = std::min(255u, g + ((d * 4u) >> 4));
			dest16[(size_t)y * (size_t)dest_stride + (size_t)x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
		} else {
			g = std::min(255u, g + d5);
			dest16[(size_t)y * (size_t)dest_stride + (size_t)x] = (uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
		}
	});
}
