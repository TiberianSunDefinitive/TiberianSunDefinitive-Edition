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
#include "achicons.h"
#include "dsurface.h"
#include "gamedirs.h"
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
#include <memory>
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


ShellCanvasClass::ScaledImageType * Find_Scaled(void const * source, int width, int height, int devw, int devh, uint32_t sum, int sx16 = 0, int sy16 = 0, int sw16 = 0, int sh16 = 0)
{
	for (ShellCanvasClass::ScaledImageType & entry : _ScaledCache) {
		if (entry.Source == source && entry.SourceWidth == width && entry.SourceHeight == height
			&& entry.SrcX16 == sx16 && entry.SrcY16 == sy16 && entry.SrcW16 == sw16 && entry.SrcH16 == sh16
			&& entry.Width == devw && entry.Height == devh && entry.Sum == sum) {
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


// Sub-LSB Interleaved Gradient Noise to eliminate 8-bit quantization banding on smooth dark gradients.
inline float SubLsb_Dither(int x, int y)
{
	float const v = fmodf(0.06711056f * (float)x + 0.00583715f * (float)y, 1.0f);
	float const ign = fmodf(52.9829189f * v, 1.0f);
	return((ign - 0.5f) * 0.9f);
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
	static wchar_t const * const _files[] = {
		L"Fonts\\Michroma-Regular.ttf",
		L"Fonts\\IBMPlexMono-SemiBold.ttf",
		L"Fonts\\IBMPlexMono-Medium.ttf",
		L"Fonts\\Barlow-Medium.ttf",
		L"Fonts\\BarlowSemiCondensed-Medium.ttf",
		L"Fonts\\BarlowSemiCondensed-SemiBold.ttf",
		L"Fonts\\BarlowSemiCondensed-Bold.ttf",
		L"Fonts\\Oxanium.ttf",
	};

	_Collection = new Gdiplus::PrivateFontCollection;
	for (wchar_t const * file : _files) {
		wchar_t path[MAX_PATH * 2];
		if (Shell_Resolve_File(file, path, MAX_PATH * 2)) {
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

	_Families[SHELL_FONT_BODY] = Find_Private_Family(L"Barlow Medium", nullptr);
	if (_Families[SHELL_FONT_BODY] != nullptr) {
		_FamilyStyles[SHELL_FONT_BODY] = Gdiplus::FontStyleRegular;
	} else {
		_Families[SHELL_FONT_BODY] = System_Family(L"Segoe UI", L"Arial");
		_FamilyStyles[SHELL_FONT_BODY] = Gdiplus::FontStyleRegular;
	}

	_Families[SHELL_FONT_BODY_BOLD] = Find_Private_Family(L"Barlow Semi Condensed", L"SemiBold");
	if (_Families[SHELL_FONT_BODY_BOLD] != nullptr) {
		wchar_t fam[LF_FACESIZE] = {};
		_Families[SHELL_FONT_BODY_BOLD]->GetFamilyName(fam);
		_FamilyStyles[SHELL_FONT_BODY_BOLD] = (wcsstr(fam, L"SemiBold") != nullptr || wcsstr(fam, L"Medium") != nullptr) ? Gdiplus::FontStyleRegular : Gdiplus::FontStyleBold;
	} else {
		_Families[SHELL_FONT_BODY_BOLD] = System_Family(L"Segoe UI Semibold", L"Segoe UI");
		wchar_t name[LF_FACESIZE] = {};
		_Families[SHELL_FONT_BODY_BOLD]->GetFamilyName(name);
		if (wcsstr(name, L"Semibold") == nullptr) {
			_FamilyStyles[SHELL_FONT_BODY_BOLD] = Gdiplus::FontStyleBold;
		}
	}

	// FieldHUD faces (MenuStudio\Type & FieldHUD): exact subfamily names with Regular style (no faux bold).
	_Families[SHELL_FONT_HUD_NUM] = Find_Private_Family(L"Oxanium", L"SemiBold");
	if (_Families[SHELL_FONT_HUD_NUM] != nullptr) {
		wchar_t fam[LF_FACESIZE] = {};
		_Families[SHELL_FONT_HUD_NUM]->GetFamilyName(fam);
		_FamilyStyles[SHELL_FONT_HUD_NUM] = (wcsstr(fam, L"SemiBold") != nullptr) ? Gdiplus::FontStyleRegular : Gdiplus::FontStyleBold;
	} else {
		_Families[SHELL_FONT_HUD_NUM] = _Families[SHELL_FONT_MONO]->Clone();
		_FamilyStyles[SHELL_FONT_HUD_NUM] = _FamilyStyles[SHELL_FONT_MONO];
	}

	_Families[SHELL_FONT_HUD_LABEL] = Find_Private_Family(L"Barlow Semi Condensed", L"SemiBold");
	if (_Families[SHELL_FONT_HUD_LABEL] != nullptr) {
		wchar_t fam[LF_FACESIZE] = {};
		_Families[SHELL_FONT_HUD_LABEL]->GetFamilyName(fam);
		_FamilyStyles[SHELL_FONT_HUD_LABEL] = (wcsstr(fam, L"SemiBold") != nullptr || wcsstr(fam, L"Medium") != nullptr) ? Gdiplus::FontStyleRegular : Gdiplus::FontStyleBold;
	} else {
		_Families[SHELL_FONT_HUD_LABEL] = System_Family(L"Bahnschrift", L"Segoe UI Semibold");
		_FamilyStyles[SHELL_FONT_HUD_LABEL] = Gdiplus::FontStyleBold;
	}

	_Families[SHELL_FONT_HUD_MED] = _Families[SHELL_FONT_HUD_LABEL]->Clone();
	_FamilyStyles[SHELL_FONT_HUD_MED] = _FamilyStyles[SHELL_FONT_HUD_LABEL];

	_Families[SHELL_FONT_HUD_BODY] = Find_Private_Family(L"Barlow Medium", nullptr);
	if (_Families[SHELL_FONT_HUD_BODY] != nullptr) {
		_FamilyStyles[SHELL_FONT_HUD_BODY] = Gdiplus::FontStyleRegular;
	} else {
		_Families[SHELL_FONT_HUD_BODY] = System_Family(L"Segoe UI", L"Arial");
		_FamilyStyles[SHELL_FONT_HUD_BODY] = Gdiplus::FontStyleRegular;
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

	wchar_t rel[MAX_PATH];
	wcscpy_s(rel, L"Shell\\");
	size_t length = wcslen(rel);
	MultiByteToWideChar(CP_ACP, 0, name, -1, rel + length, (int)(MAX_PATH - length));

	wchar_t path[MAX_PATH * 2];
	Gdiplus::Bitmap * image = nullptr;
	if (Shell_Resolve_File(rel, path, MAX_PATH * 2)) {
		Gdiplus::Bitmap * loaded = Gdiplus::Bitmap::FromFile(path);
		if (loaded != nullptr && loaded->GetLastStatus() == Gdiplus::Ok) {
			// Premultiply once at load time so slice/image rasterization avoids GDI+ per-call unpremultiplied conversion.
			int const iw = (int)loaded->GetWidth();
			int const ih = (int)loaded->GetHeight();
			if (iw > 0 && ih > 0 && loaded->GetPixelFormat() != PixelFormat32bppPARGB) {
				Gdiplus::Bitmap * pargb = new Gdiplus::Bitmap(iw, ih, PixelFormat32bppPARGB);
				if (pargb->GetLastStatus() == Gdiplus::Ok) {
					Gdiplus::Graphics g(pargb);
					g.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
					g.DrawImage(loaded, Gdiplus::Rect(0, 0, iw, ih), 0, 0, iw, ih, Gdiplus::UnitPixel);
					g.Flush(Gdiplus::FlushIntentionSync);
					delete loaded;
					image = pargb;
				} else {
					delete pargb;
					image = loaded;
				}
			} else {
				image = loaded;
			}
		} else {
			delete loaded;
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
bool Shell_Resolve_File(wchar_t const * relative_path, wchar_t * out_path, int out_chars)
{
	if (relative_path == nullptr || relative_path[0] == L'\0' || out_path == nullptr || out_chars <= 0) {
		return(false);
	}
	wchar_t base[MAX_PATH * 2];
	Game_Directory(base, MAX_PATH);
	_snwprintf_s(out_path, out_chars, _TRUNCATE, L"%s%s", base, relative_path);
	if (GetFileAttributesW(out_path) != INVALID_FILE_ATTRIBUTES) {
		return(true);
	}
	std::string const data_dir = Data_Directory_Name();
	if (!data_dir.empty()) {
		wchar_t wdata[MAX_PATH * 2] = {};
		int const got = MultiByteToWideChar(CP_ACP, 0, data_dir.c_str(), -1, wdata, MAX_PATH * 2);
		if (got > 1) {
			size_t len = wcslen(wdata);
			if (wdata[len - 1] != L'\\' && wdata[len - 1] != L'/' && len + 1 < MAX_PATH * 2) {
				wdata[len] = L'\\';
				wdata[len + 1] = L'\0';
			}
			_snwprintf_s(out_path, out_chars, _TRUNCATE, L"%s%s", wdata, relative_path);
			if (GetFileAttributesW(out_path) != INVALID_FILE_ATTRIBUTES) {
				return(true);
			}
		}
	}
	out_path[0] = L'\0';
	return(false);
}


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
	ClipBottom(0),
	OctX0(0.0f),
	OctY0(0.0f),
	OctX1(0.0f),
	OctY1(0.0f),
	OctCut(0.0f)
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
	OctCut = 0.0f;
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
	OctCut = 0.0f;
}


void ShellCanvasClass::Clear_Clip(void)
{
	if (Graphics == nullptr) return;
	Graphics->ResetClip();
	ClipLeft = ClipTop = 0;
	ClipRight = Width;
	ClipBottom = Height;
	OctCut = 0.0f;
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
			int rleft = left, rright = right;
			Clip_Row_Span(row, rleft, rright);
			if (rleft >= rright) continue;
			std::fill(Pixels.begin() + (size_t)row * Width + rleft, Pixels.begin() + (size_t)row * Width + rright, color);
		}
		return;
	}

	unsigned a = (unsigned)alpha;
	if (Alpha) {
		for (int row = top; row < bottom; row++) {
			int rleft = left, rright = right;
			Clip_Row_Span(row, rleft, rright);
			if (rleft >= rright) continue;
			uint32_t * target = Pixels.data() + (size_t)row * Width + rleft;
			for (int column = rleft; column < rright; column++, target++) {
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
		int rleft = left, rright = right;
		Clip_Row_Span(row, rleft, rright);
		if (rleft >= rright) continue;
		uint32_t * target = Pixels.data() + (size_t)row * Width + rleft;
		for (int column = rleft; column < rright; column++, target++) {
			uint32_t pixel = *target;
			unsigned r = Mul_255(1, red + ((pixel >> 16) & 0xFF) * keep);
			unsigned g = Mul_255(1, green + ((pixel >> 8) & 0xFF) * keep);
			unsigned b = Mul_255(1, blue + (pixel & 0xFF) * keep);
			*target = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}


void ShellCanvasClass::Fill_Linear_Gradient(float x, float y, float width, float height, unsigned rgb0, int alpha0, unsigned rgb1, int alpha1, bool vertical, float power)
{
	if (Graphics == nullptr || width <= 0.0f || height <= 0.0f || (alpha0 <= 0 && alpha1 <= 0)) return;
	int const left = std::max((int)floorf(OffX + x * Scale + 0.5f), ClipLeft);
	int const top = std::max((int)floorf(OffY + y * Scale + 0.5f), ClipTop);
	int right = std::min((int)floorf(OffX + (x + width) * Scale + 0.5f), ClipRight);
	int bottom = std::min((int)floorf(OffY + (y + height) * Scale + 0.5f), ClipBottom);
	if (right == left && width > 0.0f && left < ClipRight) right = left + 1;
	if (bottom == top && height > 0.0f && top < ClipBottom) bottom = top + 1;
	if (left >= right || top >= bottom) return;

	float const dev_x0 = OffX + x * Scale;
	float const dev_y0 = OffY + y * Scale;
	float const span = vertical ? (height * Scale) : (width * Scale);
	if (span <= 1e-4f) return;

	Sync();
	DrawTimerType timer(STAT_FILL);
	float const r0 = (float)((rgb0 >> 16) & 0xFFu);
	float const g0 = (float)((rgb0 >> 8) & 0xFFu);
	float const b0 = (float)(rgb0 & 0xFFu);
	float const r1 = (float)((rgb1 >> 16) & 0xFFu);
	float const g1 = (float)((rgb1 >> 8) & 0xFFu);
	float const b1 = (float)(rgb1 & 0xFFu);
	float const fa0 = (float)std::clamp(alpha0, 0, 255);
	float const fa1 = (float)std::clamp(alpha1, 0, 255);
	bool const fade_out = (alpha0 >= alpha1);
	bool const same_rgb = ((rgb0 & 0xFFFFFFu) == (rgb1 & 0xFFFFFFu));
	unsigned const sr = (unsigned)((rgb0 >> 16) & 0xFFu);
	unsigned const sg = (unsigned)((rgb0 >> 8) & 0xFFu);
	unsigned const sb = (unsigned)(rgb0 & 0xFFu);
	float const pw = std::max(0.05f, power);

	auto fast_dither = [](unsigned col, unsigned row) -> float {
		unsigned h = col * 73856093u ^ row * 19349663u;
		h ^= h >> 13;
		return(((int)(h & 255u) - 128) * (0.9f / 256.0f));
	};

	auto eval_u = [&](float u, float & out_a, float & out_mix) {
		u = std::clamp(u, 0.0f, 1.0f);
		if (fade_out) {
			float const k = powf(1.0f - u, pw);
			out_a = fa1 + (fa0 - fa1) * k;
			out_mix = 1.0f - k;
		} else {
			float const k = powf(u, pw);
			out_a = fa0 + (fa1 - fa0) * k;
			out_mix = k;
		}
	};

	int const lut_n = vertical ? (bottom - top) : (right - left);
	std::vector<float> lut_a((size_t)lut_n);
	std::vector<float> lut_mix((size_t)lut_n);
	if (vertical) {
		for (int i = 0; i < lut_n; ++i) eval_u(((float)(top + i) + 0.5f - dev_y0) / span, lut_a[(size_t)i], lut_mix[(size_t)i]);
	} else {
		for (int i = 0; i < lut_n; ++i) eval_u(((float)(left + i) + 0.5f - dev_x0) / span, lut_a[(size_t)i], lut_mix[(size_t)i]);
	}

	for (int row = top; row < bottom; row++) {
		int rleft = left, rright = right;
		Clip_Row_Span(row, rleft, rright);
		if (rleft >= rright) continue;
		float row_a = 0.0f, row_mix = 0.0f;
		if (vertical) {
			row_a = lut_a[(size_t)(row - top)];
			row_mix = lut_mix[(size_t)(row - top)];
			if (row_a <= 0.001f) continue;
		}
		uint32_t * target = Pixels.data() + (size_t)row * Width + rleft;
		for (int col = rleft; col < rright; col++, target++) {
			float const fa_clamped = std::clamp(vertical ? row_a : lut_a[(size_t)(col - left)], 0.0f, 255.0f);
			if (fa_clamped <= 0.001f) continue;
			float const mix_t = vertical ? row_mix : lut_mix[(size_t)(col - left)];
			float const d_a = fast_dither((unsigned)col, (unsigned)row);
			float const a_f = fa_clamped * (1.0f / 255.0f);
			float const rr_f = same_rgb ? (float)sr : (r0 + (r1 - r0) * mix_t);
			float const gg_f = same_rgb ? (float)sg : (g0 + (g1 - g0) * mix_t);
			float const bb_f = same_rgb ? (float)sb : (b0 + (b1 - b0) * mix_t);
			if (Alpha) {
				uint32_t const dst = *target;
				if (dst == 0u && same_rgb) {
					float const oa = std::clamp(fa_clamped + d_a, 0.0f, 255.0f);
					float const or_ = std::clamp(rr_f * a_f + fast_dither((unsigned)(col + 17), (unsigned)(row + 31)), 0.0f, oa);
					float const og = std::clamp(gg_f * a_f + fast_dither((unsigned)(col + 43), (unsigned)(row + 13)), 0.0f, oa);
					float const ob = std::clamp(bb_f * a_f + fast_dither((unsigned)(col + 67), (unsigned)(row + 59)), 0.0f, oa);
					*target = ((uint32_t)(oa + 0.5f) << 24) | ((uint32_t)(or_ + 0.5f) << 16) | ((uint32_t)(og + 0.5f) << 8) | (uint32_t)(ob + 0.5f);
					continue;
				}
				float const keep = 1.0f - a_f;
				float const dr = (float)((dst >> 16) & 0xFFu);
				float const dg = (float)((dst >> 8) & 0xFFu);
				float const db = (float)(dst & 0xFFu);
				float const da = (float)((dst >> 24) & 0xFFu);
				float const oa = std::clamp(fa_clamped + da * keep + d_a, 0.0f, 255.0f);
				float const or_ = std::clamp(rr_f * a_f + dr * keep + fast_dither((unsigned)(col + 17), (unsigned)(row + 31)), 0.0f, oa);
				float const og = std::clamp(gg_f * a_f + dg * keep + fast_dither((unsigned)(col + 43), (unsigned)(row + 13)), 0.0f, oa);
				float const ob = std::clamp(bb_f * a_f + db * keep + fast_dither((unsigned)(col + 67), (unsigned)(row + 59)), 0.0f, oa);
				*target = ((uint32_t)(oa + 0.5f) << 24) | ((uint32_t)(or_ + 0.5f) << 16) | ((uint32_t)(og + 0.5f) << 8) | (uint32_t)(ob + 0.5f);
			} else {
				float const keep = 1.0f - a_f;
				uint32_t const pixel = *target;
				float const or_ = std::clamp(rr_f * a_f + (float)((pixel >> 16) & 0xFFu) * keep + fast_dither((unsigned)(col + 17), (unsigned)(row + 31)), 0.0f, 255.0f);
				float const og = std::clamp(gg_f * a_f + (float)((pixel >> 8) & 0xFFu) * keep + fast_dither((unsigned)(col + 43), (unsigned)(row + 13)), 0.0f, 255.0f);
				float const ob = std::clamp(bb_f * a_f + (float)(pixel & 0xFFu) * keep + fast_dither((unsigned)(col + 67), (unsigned)(row + 59)), 0.0f, 255.0f);
				*target = 0xFF000000u | ((uint32_t)(or_ + 0.5f) << 16) | ((uint32_t)(og + 0.5f) << 8) | (uint32_t)(ob + 0.5f);
			}
		}
	}
}


void ShellCanvasClass::Fill_Radial_Gradient(float cx, float cy, float rx, float ry, unsigned rgb, int alpha_center, int alpha_mid, float mid_stop, int alpha_edge)
{
	if (Graphics == nullptr || rx <= 0.0f || ry <= 0.0f || (alpha_center <= 0 && alpha_mid <= 0 && alpha_edge <= 0)) return;
	float const dev_cx = OffX + cx * Scale;
	float const dev_cy = OffY + cy * Scale;
	float const dev_rx = rx * Scale;
	float const dev_ry = ry * Scale;
	if (dev_rx <= 1e-4f || dev_ry <= 1e-4f) return;
	int const left = std::max((int)floorf(dev_cx - dev_rx), ClipLeft);
	int const top = std::max((int)floorf(dev_cy - dev_ry), ClipTop);
	int const right = std::min((int)ceilf(dev_cx + dev_rx), ClipRight);
	int const bottom = std::min((int)ceilf(dev_cy + dev_ry), ClipBottom);
	if (left >= right || top >= bottom) return;

	Sync();
	DrawTimerType timer(STAT_FILL);
	float const inv_rx = 1.0f / dev_rx;
	float const inv_ry = 1.0f / dev_ry;
	float const ms = std::clamp(mid_stop, 1e-4f, 0.9999f);
	float const inv_ms = 1.0f / ms;
	float const inv_tail = 1.0f / (1.0f - ms);
	float const ac = (float)std::clamp(alpha_center, 0, 255);
	float const am = (float)std::clamp(alpha_mid, 0, 255);
	float const ae = (float)std::clamp(alpha_edge, 0, 255);
	unsigned const sr = (unsigned)((rgb >> 16) & 0xFFu);
	unsigned const sg = (unsigned)((rgb >> 8) & 0xFFu);
	unsigned const sb = (unsigned)(rgb & 0xFFu);

	for (int row = top; row < bottom; row++) {
		float const dy = ((float)row + 0.5f - dev_cy) * inv_ry;
		float const dy2 = dy * dy;
		if (dy2 >= 1.0f) continue;
		int rleft = left, rright = right;
		Clip_Row_Span(row, rleft, rright);
		if (rleft >= rright) continue;
		uint32_t * target = Pixels.data() + (size_t)row * Width + rleft;
		for (int col = rleft; col < rright; col++, target++) {
			float const dx = ((float)col + 0.5f - dev_cx) * inv_rx;
			float const r2 = dx * dx + dy2;
			if (r2 >= 1.0f) continue;
			float const r = sqrtf(r2);
			float const fa = (r <= ms) ? (ac + (am - ac) * (r * inv_ms)) : (am + (ae - am) * ((r - ms) * inv_tail));
			unsigned h = (unsigned)col * 73856093u ^ (unsigned)row * 19349663u;
			h ^= h >> 13;
			float const dith = ((int)(h & 255u) - 128) * (0.9f / 256.0f);
			int const ai = std::clamp((int)floorf(fa + dith + 0.5f), 0, 255);
			if (ai <= 0) continue;
			unsigned const a = (unsigned)ai;
			if (Alpha) {
				*target = ShellBlend::Over(*target, sr, sg, sb, a);
			} else {
				unsigned const keep = 255 - a;
				uint32_t const pixel = *target;
				unsigned const or_ = Mul_255(1, sr * a + ((pixel >> 16) & 0xFFu) * keep);
				unsigned const og = Mul_255(1, sg * a + ((pixel >> 8) & 0xFFu) * keep);
				unsigned const ob = Mul_255(1, sb * a + (pixel & 0xFFu) * keep);
				*target = 0xFF000000u | (or_ << 16) | (og << 8) | ob;
			}
		}
	}
}


void ShellCanvasClass::Fill_Linear_Polygon(float const * xy, int count, float x0, float y0, float x1, float y1, unsigned rgb0, unsigned rgb_mid, float mid_stop, unsigned rgb1, int alpha)
{
	if (Graphics == nullptr || xy == nullptr || count < 3 || alpha <= 0) return;
	DrawTimerType timer(STAT_FILL);
	std::vector<Gdiplus::PointF> points((size_t)count);
	for (int i = 0; i < count; i++) {
		points[(size_t)i] = Gdiplus::PointF(xy[i * 2], xy[i * 2 + 1]);
	}
	Gdiplus::LinearGradientBrush brush(Gdiplus::PointF(x0, y0), Gdiplus::PointF(x1, y1), Make_Color(rgb0, alpha), Make_Color(rgb1, alpha));
	Gdiplus::Color colors[3] = {Make_Color(rgb0, alpha), Make_Color(rgb_mid, alpha), Make_Color(rgb1, alpha)};
	Gdiplus::REAL positions[3] = {0.0f, std::clamp(mid_stop, 0.01f, 0.99f), 1.0f};
	brush.SetInterpolationColors(colors, positions, 3);
	brush.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
	Graphics->FillPolygon(&brush, points.data(), count);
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


void ShellCanvasClass::Draw_Globe_Region(
	std::vector<std::vector<float>> const & rings,
	float dome_cx, float dome_cy, float dome_r, float dome_ratio,
	unsigned fill_rgb, int fill_alpha,
	unsigned stripe_bar_rgb, float pin_x, float pin_y,
	unsigned edge_rgb, int edge_alpha, float stroke_width,
	bool glow, float opacity)
{
	if (Graphics == nullptr || rings.empty() || opacity <= 0.005f || dome_r <= 1.0f) return;
	if (Skin != nullptr) {
		Skin->Map(ShellSkin::FILL, fill_rgb, fill_alpha);
		Skin->Map(ShellSkin::STROKE, edge_rgb, edge_alpha);
	}
	DrawTimerType timer(STAT_SHAPES);

	Gdiplus::GraphicsPath region_path(Gdiplus::FillModeAlternate);
	std::vector<Gdiplus::PointF> pts;
	for (std::vector<float> const & ring : rings) {
		if (ring.size() < 6) continue;
		size_t const n = ring.size() / 2;
		pts.resize(n);
		for (size_t i = 0; i < n; ++i) {
			pts[i] = Gdiplus::PointF(ring[i * 2], ring[i * 2 + 1]);
		}
		region_path.AddPolygon(pts.data(), (INT)n);
	}
	if (region_path.GetPointCount() < 3) return;

	// Exact MenuStudio dome clip path (renderer.js:12-15): upper circle arc + front deck ellipse.
	Gdiplus::GraphicsPath dome_path(Gdiplus::FillModeWinding);
	dome_path.AddArc(dome_cx - dome_r, dome_cy - dome_r, dome_r * 2.0f, dome_r * 2.0f, 180.0f, 180.0f);
	float const ry = std::max(1.0f, dome_r * std::max(0.05f, dome_ratio));
	dome_path.AddArc(dome_cx - dome_r, dome_cy - ry, dome_r * 2.0f, ry * 2.0f, 0.0f, 180.0f);
	dome_path.CloseFigure();

	Gdiplus::GraphicsState const saved = Graphics->Save();
	Gdiplus::SmoothingMode const prev_smooth = Graphics->GetSmoothingMode();
	Graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	Graphics->SetClip(&dome_path, Gdiplus::CombineModeIntersect);

	int const eff_fill_a = std::clamp((int)std::lround((float)fill_alpha * opacity), 0, 255);
	if (eff_fill_a > 0) {
		if (stripe_bar_rgb != 0) {
			// 2x-supersampled 48x48 caution-stripe tile cached by (fill_rgb, stripe_bar_rgb, eff_fill_a).
			struct StripeCacheEntry {
				unsigned FillRgb = 0;
				unsigned BarRgb = 0;
				int Alpha = -1;
				unsigned Stamp = 0;
				std::unique_ptr<Gdiplus::Bitmap> Tile;
			};
			static StripeCacheEntry _stripe_cache[4];
			static unsigned _stripe_stamp = 0;
			_stripe_stamp++;
			int pick = 0;
			for (int ci = 0; ci < 4; ++ci) {
				if (_stripe_cache[ci].Tile && _stripe_cache[ci].Alpha == eff_fill_a
					&& _stripe_cache[ci].FillRgb == fill_rgb && _stripe_cache[ci].BarRgb == stripe_bar_rgb) {
					pick = ci;
					break;
				}
				if (_stripe_cache[ci].Stamp < _stripe_cache[pick].Stamp) pick = ci;
			}
			StripeCacheEntry & entry = _stripe_cache[pick];
			if (!entry.Tile || entry.Alpha != eff_fill_a || entry.FillRgb != fill_rgb || entry.BarRgb != stripe_bar_rgb) {
				auto tile = std::make_unique<Gdiplus::Bitmap>(48, 48, PixelFormat32bppPARGB);
				{
					Gdiplus::Graphics tg(tile.get());
					tg.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
					tg.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
					Gdiplus::SolidBrush base_brush(Make_Color(fill_rgb, 255));
					tg.FillRectangle(&base_brush, 0, 0, 48, 48);
					Gdiplus::Pen bar_pen(Make_Color(stripe_bar_rgb, 255), 24.0f / 1.41421356f);
					bar_pen.SetStartCap(Gdiplus::LineCapSquare);
					bar_pen.SetEndCap(Gdiplus::LineCapSquare);
					for (float off : {-48.0f, 0.0f, 48.0f}) {
						tg.DrawLine(&bar_pen, off - 4.0f, 52.0f, off + 52.0f, -4.0f);
					}
					tg.Flush(Gdiplus::FlushIntentionSync);
				}
				if (eff_fill_a < 255) {
					Gdiplus::Rect rect(0, 0, 48, 48);
					Gdiplus::BitmapData data;
					if (tile->LockBits(&rect, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &data) == Gdiplus::Ok) {
						unsigned const scale_a = (unsigned)eff_fill_a;
						for (int y = 0; y < 48; ++y) {
							uint8_t * row = (uint8_t *)data.Scan0 + y * data.Stride;
							for (int x = 0; x < 48; ++x) {
								uint8_t * p = row + x * 4;
								p[0] = (uint8_t)Mul_255(p[0], scale_a);
								p[1] = (uint8_t)Mul_255(p[1], scale_a);
								p[2] = (uint8_t)Mul_255(p[2], scale_a);
								p[3] = (uint8_t)Mul_255(p[3], scale_a);
							}
						}
						tile->UnlockBits(&data);
					}
				}
				entry.FillRgb = fill_rgb;
				entry.BarRgb = stripe_bar_rgb;
				entry.Alpha = eff_fill_a;
				entry.Tile = std::move(tile);
			}
			entry.Stamp = _stripe_stamp;
			Gdiplus::TextureBrush tbrush(entry.Tile.get(), Gdiplus::WrapModeTile);
			Gdiplus::Matrix mat(0.5f, 0.0f, 0.0f, 0.5f, pin_x, pin_y);
			tbrush.SetTransform(&mat);
			Graphics->FillPath(&tbrush, &region_path);
		} else {
			Gdiplus::SolidBrush sbrush(Make_Color(fill_rgb, eff_fill_a));
			Graphics->FillPath(&sbrush, &region_path);
		}
	}

	if (glow) {
		struct GlowPass { float ExtraW; float BaseA; };
		static GlowPass const passes[] = {
			{16.0f, 42.0f},
			{ 9.0f, 78.0f},
			{ 4.0f, 122.0f},
		};
		for (GlowPass const & gp : passes) {
			int const ga = std::clamp((int)std::lround(gp.BaseA * opacity), 0, 255);
			if (ga <= 0) continue;
			Gdiplus::Pen gpen(Make_Color(edge_rgb, ga), stroke_width + gp.ExtraW);
			gpen.SetLineJoin(Gdiplus::LineJoinRound);
			gpen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
			Graphics->DrawPath(&gpen, &region_path);
		}
	}

	int const eff_edge_a = std::clamp((int)std::lround((float)edge_alpha * opacity), 0, 255);
	if (eff_edge_a > 0 && stroke_width > 0.0f) {
		Gdiplus::Pen pen(Make_Color(edge_rgb, eff_edge_a), stroke_width);
		pen.SetLineJoin(Gdiplus::LineJoinRound);
		pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
		Graphics->DrawPath(&pen, &region_path);
	}

	Graphics->SetSmoothingMode(prev_smooth);
	Graphics->Restore(saved);
}


namespace {

// Exact 4-arc concave split-disc die from MenuStudio/projector.mjs:
// M0 -100 A100 100 0 0 0 -100 0 A100 100 0 0 1 0 100 A100 100 0 0 0 100 0 A100 100 0 0 1 0 -100 Z
void Build_Rotor_Path(Gdiplus::GraphicsPath & path, float cx, float cy, float r)
{
	float const d = r * 2.0f;
	path.Reset();
	path.SetFillMode(Gdiplus::FillModeWinding);
	path.AddArc(cx - r, cy - r, d, d, 270.0f, -90.0f);		// (0,-r) -> (-r,0) outer top-left
	path.AddArc(cx - d, cy, d, d, 270.0f, 90.0f);			// (-r,0) -> (0,+r) concave bottom-left cutout
	path.AddArc(cx - r, cy - r, d, d, 90.0f, -90.0f);		// (0,+r) -> (+r,0) outer bottom-right
	path.AddArc(cx, cy - d, d, d, 90.0f, 90.0f);			// (+r,0) -> (0,-r) concave top-right cutout
	path.CloseFigure();
}

void Fill_Rotor_Radial(Gdiplus::Graphics & g, float cx, float cy, float r, unsigned rgb,
	float a_center, float mid_offset, float a_mid, float a_edge, float opacity)
{
	Gdiplus::GraphicsPath fin;
	Build_Rotor_Path(fin, cx, cy, r);
	Gdiplus::GraphicsPath circle;
	circle.AddEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
	Gdiplus::PathGradientBrush brush(&circle);
	// PathGradientBrush positions run 0.0 (edge) -> 1.0 (center).
	Gdiplus::Color colors[3] = {
		Make_Color(rgb, std::clamp((int)std::lround(a_edge * opacity * 255.0f), 0, 255)),
		Make_Color(rgb, std::clamp((int)std::lround(a_mid * opacity * 255.0f), 0, 255)),
		Make_Color(rgb, std::clamp((int)std::lround(a_center * opacity * 255.0f), 0, 255))
	};
	Gdiplus::REAL positions[3] = {0.0f, std::clamp(1.0f - mid_offset, 0.01f, 0.99f), 1.0f};
	brush.SetInterpolationColors(colors, positions, 3);
	brush.SetCenterPoint(Gdiplus::PointF(cx, cy));
	g.FillPath(&brush, &fin);
}

// Sculpted MenuStudio medal rasterizer (MenuStudio/Globe/medals.js), cached in 3 layers (back, rotating split-disc inlay, front)
// so card scrolling and hero inspection rotation run at zero per-frame raster cost.
struct MedalMetalPalette { unsigned Shadow, Base, High, Low; };
static MedalMetalPalette const _MedalMetals[4] = {
	{0x4A2014u, 0xBC7042u, 0xFFCB92u, 0x80361Du},	// Bronze
	{0x28333Cu, 0x9DAEB1u, 0xF5FFFFu, 0x626F76u},	// Silver
	{0x48230Au, 0xDFA134u, 0xFFF2ACu, 0x995118u},	// Gold
	{0x253133u, 0x879FA3u, 0xECFFF8u, 0x456466u},	// Platinum / Iron
};

void Medal_Scuff(std::vector<uint32_t> & px, int w, int h, uint32_t seed, float amount)
{
	for (int y = 0; y < h; y++) {
		float const brushed = 2.2f * sinf(y * 31.736f) + 1.8f * cosf(y * 0.721f);
		uint32_t * row = px.data() + (size_t)y * w;
		for (int x = 0; x < w; x++) {
			uint32_t const p = row[x];
			uint32_t const a = p >> 24;
			if (a == 0) continue;
			seed = seed * 1664525u + 1013904223u;
			float const scratch = ((float)seed / 4294967296.0f - 0.5f) * amount + brushed;
			int const delta = (int)std::lround(scratch * (a / 255.0f));
			int const r = std::clamp((int)((p >> 16) & 255u) + delta, 0, (int)a);
			int const g = std::clamp((int)((p >> 8) & 255u) + delta, 0, (int)a);
			int const b = std::clamp((int)(p & 255u) + delta, 0, (int)a);
			row[x] = (a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
		}
	}
}

void Medal_Conic_Brush_Circle(Gdiplus::Graphics & g, float cx, float cy, float r, MedalMetalPalette const & m, int alpha = 255)
{
	int const segs = 36;
	Gdiplus::PointF pts[36];
	Gdiplus::Color scol[36];
	auto lerp_c = [](unsigned c0, unsigned c1, float t, int a) {
		int const r0 = (c0 >> 16) & 255, g0 = (c0 >> 8) & 255, b0 = c0 & 255;
		int const r1 = (c1 >> 16) & 255, g1 = (c1 >> 8) & 255, b1 = c1 & 255;
		return Gdiplus::Color((BYTE)a, (BYTE)(r0 + (r1 - r0) * t), (BYTE)(g0 + (g1 - g0) * t), (BYTE)(b0 + (b1 - b0) * t));
	};
	struct Stop { float u; unsigned c; };
	Stop const stops[11] = {
		{0.00f, m.Base}, {0.06f, m.High}, {0.19f, m.Low}, {0.26f, m.Base}, {0.38f, m.Shadow},
		{0.54f, m.High}, {0.62f, m.Low}, {0.72f, m.Base}, {0.83f, m.High}, {0.93f, m.Low}, {1.00f, m.Base}
	};
	for (int i = 0; i < segs; i++) {
		float const u = (float)i / (float)segs;
		float const ang = -0.61f + u * 6.2831853f;
		pts[i] = Gdiplus::PointF(cx + cosf(ang) * r, cy + sinf(ang) * r);
		unsigned c = m.Base;
		for (int s = 0; s < 10; s++) {
			if (u >= stops[s].u && u <= stops[s + 1].u) {
				float const ft = (u - stops[s].u) / std::max(0.001f, stops[s + 1].u - stops[s].u);
				scol[i] = lerp_c(stops[s].c, stops[s + 1].c, ft, alpha);
				c = 0;
				break;
			}
		}
		if (c != 0) scol[i] = Make_Color(c, alpha);
	}
	Gdiplus::PathGradientBrush pgb(pts, segs);
	int count = segs;
	pgb.SetSurroundColors(scol, &count);
	pgb.SetCenterPoint(Gdiplus::PointF(cx, cy));
	pgb.SetCenterColor(Make_Color(m.Base, alpha));
	Gdiplus::GraphicsPath disc;
	disc.AddEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
	g.FillPath(&pgb, &disc);
}

void Medal_Draw_Glyph_Mask(std::vector<uint32_t> & out, int size, char const * glyph)
{
	out.assign((size_t)size * size, 0u);
	Gdiplus::Bitmap bmp(size, size, size * 4, PixelFormat32bppPARGB, (BYTE *)out.data());
	Gdiplus::Graphics g(&bmp);
	g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
	g.Clear(Gdiplus::Color(0, 0, 0, 0));
	float const s = (float)size / 48.0f;
	Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
	Gdiplus::SolidBrush clear_b(Gdiplus::Color(0, 0, 0, 0));
	std::string const name = (glyph != nullptr) ? glyph : "";
	if (name == "MEDAL_STAR") {
		Gdiplus::PointF star[10];
		for (int pt = 0; pt < 10; pt++) {
			float const reach = (pt % 2 == 0) ? 18.0f * s : 7.8f * s;
			float const ang = -1.5707963f + pt * 0.6283185f;
			star[pt] = Gdiplus::PointF(24.0f * s + cosf(ang) * reach, 24.5f * s + sinf(ang) * reach);
		}
		g.FillPolygon(&white, star, 10);
	} else if (name == "MEDAL_CHEV1" || name == "MEDAL_CHEV2") {
		int const bars = (name == "MEDAL_CHEV2") ? 2 : 1;
		for (int bar = 0; bar < bars; bar++) {
			float const apex = (24.0f - 4.8f - 3.2f + (bars == 2 ? (bar == 0 ? -5.8f : 5.8f) : 0.0f)) * s;
			float const half = 13.5f * s, rise = 9.5f * s, band = 6.2f * s;
			Gdiplus::PointF chev[6] = {
				{24.0f * s, apex}, {24.0f * s + half, apex + rise}, {24.0f * s + half, apex + rise + band},
				{24.0f * s, apex + band}, {24.0f * s - half, apex + rise + band}, {24.0f * s - half, apex + rise}
			};
			g.FillPolygon(&white, chev, 6);
		}
	} else {
		AchIconEntry const * icon = nullptr;
		for (AchIconEntry const & e : AchIcons) {
			if (name == e.Name) { icon = &e; break; }
		}
		if (icon == nullptr) {
			Gdiplus::Pen ring(Gdiplus::Color(255, 255, 255, 255), 3.8f * s);
			g.DrawEllipse(&ring, 8.0f * s, 8.0f * s, 32.0f * s, 32.0f * s);
			g.FillEllipse(&white, 17.5f * s, 17.5f * s, 13.0f * s, 13.0f * s);
		} else {
			Gdiplus::PointF pts[ACH_ICON_MOST_POINTS];
			for (int at = icon->First; at < icon->First + icon->Count; at++) {
				AchIconElement const & el = AchIconElements[at];
				float const * fp = AchIconPoints + el.Start * 2;
				g.SetCompositingMode(el.Cut ? Gdiplus::CompositingModeSourceCopy : Gdiplus::CompositingModeSourceOver);
				Gdiplus::Brush & br = el.Cut ? clear_b : white;
				if (el.Kind == ACH_ICON_ELLIPSE) {
					g.FillEllipse(&br, (fp[0] - fp[2]) * s, (fp[1] - fp[3]) * s, fp[2] * 2.0f * s, fp[3] * 2.0f * s);
				} else {
					int const cnt = std::min((int)el.Count, ACH_ICON_MOST_POINTS);
					for (int p = 0; p < cnt; p++) pts[p] = Gdiplus::PointF(fp[p * 2] * s, fp[p * 2 + 1] * s);
					g.FillPolygon(&br, pts, cnt);
				}
			}
		}
	}
	g.Flush(Gdiplus::FlushIntentionSync);
	// Shade white alpha silhouette with medals.js metallic gradient (#687074 -> #FFFAEA -> #C9BFA3 -> #847F6A -> #F0DDAE).
	struct GStop { float t; int r, g, b; };
	GStop const gs[5] = {
		{0.00f, 0x68, 0x70, 0x74}, {0.25f, 0xFF, 0xFA, 0xEA}, {0.59f, 0xC9, 0xBF, 0xA3},
		{0.65f, 0x84, 0x7F, 0x6A}, {1.00f, 0xF0, 0xDD, 0xAE}
	};
	float const dx = 65.0f / 192.0f, dy = 1.0f;
	float const inv_len2 = 1.0f / (dx * dx + dy * dy);
	for (int y = 0; y < size; y++) {
		uint32_t * row = out.data() + (size_t)y * size;
		float const fy = (float)y / std::max(1, size - 1);
		for (int x = 0; x < size; x++) {
			uint32_t const a = row[x] >> 24;
			if (a == 0) continue;
			float const fx = (float)x / std::max(1, size - 1);
			float const u = std::clamp((fx * dx + fy * dy) * inv_len2, 0.0f, 1.0f);
			int rr = 0xC9, gg = 0xBF, bb = 0xA3;
			for (int k = 0; k < 4; k++) {
				if (u >= gs[k].t && u <= gs[k + 1].t) {
					float const ft = (u - gs[k].t) / (gs[k + 1].t - gs[k].t);
					rr = (int)(gs[k].r + (gs[k + 1].r - gs[k].r) * ft);
					gg = (int)(gs[k].g + (gs[k + 1].g - gs[k].g) * ft);
					bb = (int)(gs[k].b + (gs[k + 1].b - gs[k].b) * ft);
					break;
				}
			}
			uint32_t const pr = (uint32_t)((rr * (int)a + 127) / 255);
			uint32_t const pg = (uint32_t)((gg * (int)a + 127) / 255);
			uint32_t const pb = (uint32_t)((bb * (int)a + 127) / 255);
			row[x] = (a << 24) | (pr << 16) | (pg << 8) | pb;
		}
	}
}

struct MedalBitmapCacheEntry {
	std::string Key;
	int Size = 0;
	std::vector<uint32_t> Back;
	std::vector<uint32_t> Inlay;
	std::vector<uint32_t> Front;
};

static std::vector<MedalBitmapCacheEntry> _MedalCache;

MedalBitmapCacheEntry const & Get_Or_Build_Medal(int size, int tier, unsigned ribbon_rgb, char const * glyph, int edition, bool locked)
{
	tier = std::clamp(tier, 0, 3);
	char keybuf[160];
	snprintf(keybuf, sizeof(keybuf), "%d.%d.%06X.%s.%d.%d", size, tier, ribbon_rgb & 0xFFFFFFu, glyph != nullptr ? glyph : "", edition, locked ? 1 : 0);
	std::string const key(keybuf);
	for (size_t i = 0; i < _MedalCache.size(); i++) {
		if (_MedalCache[i].Key == key) {
			if (i + 1 < _MedalCache.size()) std::rotate(_MedalCache.begin() + i, _MedalCache.begin() + i + 1, _MedalCache.end());
			return(_MedalCache.back());
		}
	}
	if (_MedalCache.size() >= 64) _MedalCache.erase(_MedalCache.begin());
	_MedalCache.emplace_back();
	MedalBitmapCacheEntry & e = _MedalCache.back();
	e.Key = key;
	e.Size = size;
	MedalMetalPalette const & m = _MedalMetals[tier];
	float const s = (float)size / 240.0f;

	// ---- Layer 1: Back (folded ribbed ribbon, turned outer bezel, 96 ticks, 4 cardinal notches, dark well) ----
	e.Back.assign((size_t)size * size, 0u);
	{
		Gdiplus::Bitmap bmp(size, size, size * 4, PixelFormat32bppPARGB, (BYTE *)e.Back.data());
		Gdiplus::Graphics g(&bmp);
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		g.TranslateTransform(120.0f * s, 134.0f * s);
		g.ScaleTransform(s, s);

		// Folded ribbed service ribbon
		Gdiplus::GraphicsPath rpath;
		Gdiplus::PointF const rpts[5] = {{-60, -128}, {60, -128}, {60, -64}, {0, -25}, {-60, -64}};
		rpath.AddPolygon(rpts, 5);
		Gdiplus::SolidBrush cloth_b(Make_Color(ribbon_rgb, 255));
		g.FillPath(&cloth_b, &rpath);
		g.SetClip(&rpath);
		for (int side : {-1, 1}) {
			Gdiplus::SolidBrush dk(Make_Color(0x0E0F12u, 174));
			Gdiplus::SolidBrush hi(Make_Color(m.High, 255));
			Gdiplus::SolidBrush cr(Make_Color(0xF4EBD6u, 163));
			g.FillRectangle(&dk, (float)(side * 48 - 6), -130.0f, 12.0f, 92.0f);
			g.FillRectangle(&hi, (float)(side * 48 - 2), -130.0f, 4.0f, 92.0f);
			float const off = (float)(12 + (ribbon_rgb & 3) * 6);
			float const sw = (float)(4 + ((ribbon_rgb >> 4) % 3) * 2);
			g.FillRectangle(&cr, side * off - 2.0f, -130.0f, sw, 92.0f);
		}
		if (edition > 0) {
			Gdiplus::SolidBrush hi(Make_Color(m.High, 255));
			Gdiplus::SolidBrush sh(Make_Color(m.Shadow, 255));
			g.FillRectangle(&hi, -6.0f, -129.0f, 12.0f, 65.0f);
			g.FillRectangle(&sh, -2.0f, -129.0f, 4.0f, 65.0f);
		}
		Gdiplus::Pen rib(Gdiplus::Color(68, 0, 0, 0), 0.9f);
		for (float rx = -60.0f; rx < 60.0f; rx += 2.0f) g.DrawLine(&rib, rx, -130.0f, rx, -51.0f);
		Gdiplus::LinearGradientBrush rshade(Gdiplus::PointF(-60, -116), Gdiplus::PointF(54, -94), Make_Color(0x031018u, 176), Make_Color(0x000000u, 187));
		Gdiplus::Color rcols[5] = {Make_Color(0x031018u, 176), Make_Color(0xFFFFFFu, 19), Make_Color(0xFFFFFFu, 61), Make_Color(0x000000u, 17), Make_Color(0x000000u, 187)};
		Gdiplus::REAL rpos[5] = {0.0f, 0.15f, 0.40f, 0.70f, 1.0f};
		rshade.SetInterpolationColors(rcols, rpos, 5);
		g.FillRectangle(&rshade, -60.0f, -130.0f, 120.0f, 109.0f);
		g.ResetClip();
		Gdiplus::LinearGradientBrush bar_br(Gdiplus::PointF(-62, -129), Gdiplus::PointF(62, -124), Make_Color(m.Base, 255), Make_Color(m.High, 255));
		g.FillRectangle(&bar_br, -62.0f, -129.0f, 124.0f, 5.0f);

		// Turned outer bezel
		Gdiplus::SolidBrush dsh(Gdiplus::Color(170, 0, 0, 0));
		g.FillEllipse(&dsh, -99.0f, 5.0f - 99.0f, 198.0f, 198.0f);
		Gdiplus::SolidBrush sh_b(Make_Color(m.Shadow, 255));
		g.FillEllipse(&sh_b, -98.0f, 2.0f - 98.0f, 196.0f, 196.0f);
		Medal_Conic_Brush_Circle(g, 0.0f, 0.0f, 97.0f, m, 255);
		Gdiplus::Pen p_hi(Make_Color(m.High, 255), 1.25f);
		Gdiplus::Pen p_sh(Make_Color(m.Shadow, 255), 1.3f);
		g.DrawEllipse(&p_hi, -96.0f, -96.0f, 192.0f, 192.0f);
		g.DrawEllipse(&p_sh, -93.0f, -93.0f, 186.0f, 186.0f);
		Gdiplus::SolidBrush track_b(Make_Color(0x111514u, 255));
		g.FillEllipse(&track_b, -91.0f, -91.0f, 182.0f, 182.0f);
		Gdiplus::LinearGradientBrush rev(Gdiplus::PointF(68, 85), Gdiplus::PointF(-46, -68), Make_Color(m.High, 255), Make_Color(m.Low, 255));
		Gdiplus::Pen p_rev(&rev, 1.8f);
		g.DrawEllipse(&p_rev, -90.0f, -90.0f, 180.0f, 180.0f);

		// 96 radial timing ticks
		Gdiplus::Pen tick_minor(Make_Color(m.Base, 255), 0.85f);
		Gdiplus::Pen tick_major(Make_Color(m.High, 255), 1.85f);
		for (int i = 0; i < 96; i++) {
			g.RotateTransform(3.75f);
			g.DrawLine((i % 4 == 0) ? &tick_major : &tick_minor, 0.0f, -88.0f, 0.0f, (i % 4 == 0) ? -82.0f : -85.0f);
		}
		Gdiplus::Pen p_81(Make_Color(m.Base, 255), 1.35f);
		g.DrawEllipse(&p_81, -81.0f, -81.0f, 162.0f, 162.0f);
		Gdiplus::SolidBrush well_b(Make_Color(0x090B0Au, 255));
		g.FillEllipse(&well_b, -80.0f, -80.0f, 160.0f, 160.0f);
		// 4 cardinal alignment notches + arrowheads
		Gdiplus::Pen p_notch(Make_Color(m.Base, 255), 1.6f);
		Gdiplus::Pen p_nhi(Make_Color(m.High, 96), 0.9f);
		Gdiplus::Pen p_arr(Make_Color(m.High, 255), 1.3f);
		for (int i = 0; i < 4; i++) {
			g.RotateTransform(90.0f);
			g.DrawLine(&p_notch, 0.0f, -52.0f, 0.0f, -89.0f);
			g.DrawLine(&p_nhi, 3.0f, -52.0f, 3.0f, -80.0f);
			Gdiplus::PointF arrow[3] = {{-2, -83}, {0, -78}, {2, -83}};
			g.DrawLines(&p_arr, arrow, 3);
		}
		Gdiplus::Pen p_67(Make_Color(m.Low, 255), 1.0f);
		Gdiplus::Pen p_58(Make_Color(m.Base, 132), 0.9f);
		g.DrawEllipse(&p_67, -67.0f, -67.0f, 134.0f, 134.0f);
		g.DrawEllipse(&p_58, -58.0f, -58.0f, 116.0f, 116.0f);
		g.Flush(Gdiplus::FlushIntentionSync);
	}
	Medal_Scuff(e.Back, size, size, 3498u + (uint32_t)(tier * 93) + (ribbon_rgb & 255u), 18.0f);

	// ---- Layer 2: Rotating 4-arc concave split-disc lacquer inlay ----
	e.Inlay.assign((size_t)size * size, 0u);
	{
		Gdiplus::Bitmap bmp(size, size, size * 4, PixelFormat32bppPARGB, (BYTE *)e.Inlay.data());
		Gdiplus::Graphics g(&bmp);
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		g.TranslateTransform(120.0f * s, 134.0f * s);
		g.ScaleTransform(s * 0.80f, s * 0.80f);	// [-80..80] maps to [-100..100]

		Gdiplus::GraphicsPath split;
		Build_Rotor_Path(split, 0.0f, 0.0f, 93.2f);
		Gdiplus::GraphicsPath circle;
		circle.AddEllipse(-96.0f, -96.0f, 192.0f, 192.0f);
		Gdiplus::PathGradientBrush lacq(&circle);
		Gdiplus::Color lcols[4] = {Make_Color(m.Shadow, 255), Make_Color(ribbon_rgb, 236), Make_Color(ribbon_rgb, 172), Make_Color(0x111310u, 255)};
		Gdiplus::REAL lpos[4] = {0.0f, 0.14f, 0.50f, 1.0f};
		lacq.SetInterpolationColors(lcols, lpos, 4);
		lacq.SetCenterPoint(Gdiplus::PointF(0.0f, 0.0f));
		g.FillPath(&lacq, &split);

		g.SetClip(&split);
		for (int rr = 60; rr <= 100; rr += 2) {
			Gdiplus::Pen grv((rr % 4 != 0) ? Gdiplus::Color(53, 0, 0, 0) : Gdiplus::Color(23, 255, 255, 255), 0.72f);
			g.DrawEllipse(&grv, (float)-rr, (float)-rr, (float)(rr * 2), (float)(rr * 2));
		}
		Gdiplus::LinearGradientBrush gleam(Gdiplus::PointF(-71, -64), Gdiplus::PointF(45, 80), Make_Color(0xFFF8D8u, 56), Make_Color(0xFFD980u, 37));
		Gdiplus::Color glc[4] = {Make_Color(0xFFF8D8u, 56), Make_Color(0xFFF9DEu, 9), Make_Color(0x040406u, 85), Make_Color(0xFFD980u, 37)};
		Gdiplus::REAL glp[4] = {0.0f, 0.32f, 0.64f, 1.0f};
		gleam.SetInterpolationColors(glc, glp, 4);
		g.FillPath(&gleam, &split);
		g.ResetClip();

		Gdiplus::Pen s_low(Make_Color(m.Low, 255), 3.0f);
		Gdiplus::Pen s_hi(Make_Color(m.High, 255), 1.25f);
		g.DrawPath(&s_low, &split);
		g.DrawPath(&s_hi, &split);
		for (int n = 0; n < 2; n++) {
			g.RotateTransform(180.0f);
			Gdiplus::Pen pb(Make_Color(m.Base, 255), 4.0f);
			Gdiplus::Pen ph1(Make_Color(m.High, 255), 1.0f);
			Gdiplus::Pen ph2(Make_Color(m.High, 174), 1.2f);
			Gdiplus::Pen ph3(Make_Color(m.High, 150), 1.0f);
			g.DrawArc(&pb, -97.0f, -97.0f, 194.0f, 194.0f, 0.9f, 88.2f);
			g.DrawArc(&ph1, -98.0f, -98.0f, 196.0f, 196.0f, 0.9f, 88.2f);
			g.DrawArc(&ph2, -88.0f, -88.0f, 176.0f, 176.0f, 1.8f, 86.4f);
			g.DrawArc(&ph3, -70.0f, -70.0f, 140.0f, 140.0f, 16.6f, 56.8f);
		}
		g.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
		Gdiplus::SolidBrush clear_b(Gdiplus::Color(0, 0, 0, 0));
		g.FillEllipse(&clear_b, -64.0f, -64.0f, 128.0f, 128.0f);
		g.Flush(Gdiplus::FlushIntentionSync);
	}
	Medal_Scuff(e.Inlay, size, size, 32811u, 22.0f);

	// ---- Layer 3: Front (center bezel r=51, enamel medallion r=47, embossed metallic glyph) ----
	e.Front.assign((size_t)size * size, 0u);
	{
		Gdiplus::Bitmap bmp(size, size, size * 4, PixelFormat32bppPARGB, (BYTE *)e.Front.data());
		Gdiplus::Graphics g(&bmp);
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
		g.TranslateTransform(120.0f * s, 134.0f * s);
		g.ScaleTransform(s, s);

		Medal_Conic_Brush_Circle(g, 0.0f, 0.0f, 51.0f, m, 255);
		Gdiplus::SolidBrush dark_rim(Make_Color(0x0C0D0Cu, 255));
		g.FillEllipse(&dark_rim, -48.0f, -48.0f, 96.0f, 96.0f);
		Gdiplus::GraphicsPath ec;
		ec.AddEllipse(-47.0f, -47.0f, 94.0f, 94.0f);
		Gdiplus::PathGradientBrush enam(&ec);
		Gdiplus::Color ec_c[3] = {Make_Color(0x030503u, 255), Make_Color(ribbon_rgb, 81), Make_Color(ribbon_rgb, 168)};
		Gdiplus::REAL ec_p[3] = {0.0f, 0.26f, 1.0f};
		enam.SetInterpolationColors(ec_c, ec_p, 3);
		enam.SetCenterPoint(Gdiplus::PointF(-10.0f, -24.0f));
		g.FillPath(&enam, &ec);
		Gdiplus::Pen p_46(Make_Color(m.Base, 255), 1.3f);
		g.DrawEllipse(&p_46, -46.0f, -46.0f, 92.0f, 92.0f);

		// Embossed glyph with dark offset drop shadow
		int const gs = std::clamp(size / 2, 48, 192);
		std::vector<uint32_t> gpx;
		Medal_Draw_Glyph_Mask(gpx, gs, locked ? "LOCK" : glyph);
		Gdiplus::Bitmap gbmp(gs, gs, gs * 4, PixelFormat32bppPARGB, (BYTE *)gpx.data());
		std::vector<uint32_t> shpx(gpx.size());
		for (size_t i = 0; i < gpx.size(); i++) shpx[i] = (gpx[i] & 0xFF000000u);
		Gdiplus::Bitmap sbmp(gs, gs, gs * 4, PixelFormat32bppPARGB, (BYTE *)shpx.data());
		if (!locked && edition > 0) {
			g.DrawImage(&sbmp, -36.0f, -40.0f, 72.0f, 72.0f);
			g.DrawImage(&gbmp, -36.0f, -42.0f, 72.0f, 72.0f);
			std::vector<uint32_t> stpx;
			Medal_Draw_Glyph_Mask(stpx, 48, "MEDAL_STAR");
			Gdiplus::Bitmap stbmp(48, 48, 48 * 4, PixelFormat32bppPARGB, (BYTE *)stpx.data());
			for (int j = 0; j <= edition; j++) {
				float const sx = (j - edition * 0.5f) * 16.5f - 8.5f;
				g.DrawImage(&stbmp, sx, 19.0f, 17.0f, 17.0f);
			}
		} else {
			g.DrawImage(&sbmp, -45.5f, -44.0f, 91.0f, 91.0f);
			g.DrawImage(&gbmp, -45.5f, -46.5f, 91.0f, 91.0f);
		}
		g.Flush(Gdiplus::FlushIntentionSync);
	}
	Medal_Scuff(e.Front, size, size, 3498u + (uint32_t)(tier * 31), 16.0f);
	return(e);
}

} // namespace


void ShellCanvasClass::Draw_Sculpted_Medal(float cx, float cy, float radius, int tier, unsigned ribbon_rgb, char const * glyph,
	float spin_deg, bool large, int edition, bool locked)
{
	if (Graphics == nullptr || radius <= 2.0f) return;
	DrawTimerType timer(STAT_SHAPES);
	int const px_size = std::clamp((int)std::lround(radius * 2.52f * Scale), 48, large ? 512 : 256);
	MedalBitmapCacheEntry const & e = Get_Or_Build_Medal(px_size, tier, ribbon_rgb, glyph, edition, locked);
	float const draw_sz = radius * 2.40f;
	// Center of medal inside the 240x240 space is (120, 134).
	float const ox = cx - draw_sz * (120.0f / 240.0f);
	float const oy = cy - draw_sz * (134.0f / 240.0f);

	Gdiplus::GraphicsState const state = Graphics->Save();
	Graphics->SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
	Gdiplus::Bitmap back_bmp(e.Size, e.Size, e.Size * 4, PixelFormat32bppPARGB, (BYTE *)const_cast<uint32_t *>(e.Back.data()));
	Gdiplus::Bitmap inlay_bmp(e.Size, e.Size, e.Size * 4, PixelFormat32bppPARGB, (BYTE *)const_cast<uint32_t *>(e.Inlay.data()));
	Gdiplus::Bitmap front_bmp(e.Size, e.Size, e.Size * 4, PixelFormat32bppPARGB, (BYTE *)const_cast<uint32_t *>(e.Front.data()));
	Graphics->DrawImage(&back_bmp, ox, oy, draw_sz, draw_sz);
	if (std::fabs(spin_deg) > 0.05f) {
		Gdiplus::GraphicsState const rstate = Graphics->Save();
		Graphics->TranslateTransform(cx, cy);
		Graphics->RotateTransform(spin_deg);
		Graphics->TranslateTransform(-cx, -cy);
		Graphics->DrawImage(&inlay_bmp, ox, oy, draw_sz, draw_sz);
		Graphics->Restore(rstate);
	} else {
		Graphics->DrawImage(&inlay_bmp, ox, oy, draw_sz, draw_sz);
	}
	Graphics->DrawImage(&front_bmp, ox, oy, draw_sz, draw_sz);
	Graphics->Restore(state);
}


void ShellCanvasClass::Clip_Row_Span(int row, int & x0, int & x1) const
{
	if (OctCut <= 0.0f) return;
	float const py = (float)row + 0.5f;
	float inset = 0.0f;
	if (py < OctY0 + OctCut) inset = std::max(inset, (OctY0 + OctCut) - py);
	if (py > OctY1 - OctCut) inset = std::max(inset, py - (OctY1 - OctCut));
	if (inset > 0.0f) {
		int const minx = (int)ceilf(OctX0 + inset);
		int const maxx = (int)floorf(OctX1 - inset);
		if (minx > x0) x0 = minx;
		if (maxx < x1) x1 = maxx;
	}
}


void ShellCanvasClass::Set_Octagon_Clip_Intersect(float x, float y, float w, float h, float cut, float rx, float ry, float rw, float rh)
{
	if (Graphics == nullptr) return;
	float const ix0 = std::max(x, rx);
	float const iy0 = std::max(y, ry);
	float const ix1 = std::min(x + w, rx + rw);
	float const iy1 = std::min(y + h, ry + rh);
	if (cut <= 0.5f) {
		if (ix1 <= ix0 || iy1 <= iy0) {
			Set_Clip(0.0f, 0.0f, 0.0f, 0.0f);
		} else {
			Set_Clip(ix0, iy0, ix1 - ix0, iy1 - iy0);
		}
		return;
	}
	float const c = std::min(cut, std::min(w, h) * 0.45f);
	Gdiplus::PointF const pts[8] = {
		Gdiplus::PointF(x + c, y),
		Gdiplus::PointF(x + w - c, y),
		Gdiplus::PointF(x + w, y + c),
		Gdiplus::PointF(x + w, y + h - c),
		Gdiplus::PointF(x + w - c, y + h),
		Gdiplus::PointF(x + c, y + h),
		Gdiplus::PointF(x, y + h - c),
		Gdiplus::PointF(x, y + c)
	};
	Gdiplus::GraphicsPath path;
	path.AddPolygon(pts, 8);
	Graphics->SetClip(&path, Gdiplus::CombineModeReplace);
	Graphics->SetClip(Gdiplus::RectF(rx, ry, rw, rh), Gdiplus::CombineModeIntersect);
	OctX0 = OffX + x * Scale;
	OctY0 = OffY + y * Scale;
	OctX1 = OffX + (x + w) * Scale;
	OctY1 = OffY + (y + h) * Scale;
	OctCut = c * Scale;
	if (ix1 <= ix0 || iy1 <= iy0) {
		ClipLeft = ClipTop = ClipRight = ClipBottom = 0;
	} else {
		ClipLeft = std::clamp((int)floorf(OffX + ix0 * Scale), 0, Width);
		ClipTop = std::clamp((int)floorf(OffY + iy0 * Scale), 0, Height);
		ClipRight = std::clamp((int)ceilf(OffX + ix1 * Scale), 0, Width);
		ClipBottom = std::clamp((int)ceilf(OffY + iy1 * Scale), 0, Height);
	}
}


void ShellCanvasClass::Set_Octagon_Clip(float x, float y, float w, float h, float cut)
{
	Set_Octagon_Clip_Intersect(x, y, w, h, cut, x, y, w, h);
}


namespace { void _Unused_Medal_Ns_Close(void) {} } // anchor check


void ShellCanvasClass::Draw_Radar_Receiver_Svg(float cx, float cy, float unit, unsigned house_rgb, unsigned rotor_rgb, float opacity)
{
	if (Graphics == nullptr || unit <= 0.0f || opacity <= 0.005f) return;
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::SmoothingMode const prev = Graphics->GetSmoothingMode();
	Graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

	auto alpha = [&](float a) -> int {
		return std::clamp((int)std::lround(a * opacity * 255.0f), 0, 255);
	};
	auto stroke_circle = [&](float r, float w, unsigned rgb, float a) {
		Gdiplus::Pen p(Make_Color(rgb, alpha(a)), w * unit);
		Graphics->DrawEllipse(&p, cx - r * unit, cy - r * unit, r * 2.0f * unit, r * 2.0f * unit);
	};

	// Outer concentric rings & dashed corner tick wheel (hud.template.html:61-62).
	stroke_circle(80.0f, 1.0f, house_rgb, 0.38f);
	{
		Gdiplus::Pen ticks(Make_Color(house_rgb, alpha(0.66f)), 4.0f * unit);
		Gdiplus::REAL pat[2] = {1.0f / 4.0f, 3.974f / 4.0f};
		ticks.SetDashPattern(pat, 2);
		ticks.SetDashCap(Gdiplus::DashCapFlat);
		Graphics->DrawEllipse(&ticks, cx - 76.0f * unit, cy - 76.0f * unit, 152.0f * unit, 152.0f * unit);
	}
	stroke_circle(71.0f, 1.0f, house_rgb, 0.48f);

	// Concave 4-arc #fin rotor with radial #glass glow (hud.template.html:57, 63-67).
	{
		float const rr = 63.0f * unit;
		Fill_Rotor_Radial(*Graphics, cx, cy, rr, rotor_rgb, 0.10f, 0.90f, 0.70f, 0.18f, opacity);
		Gdiplus::GraphicsPath fin;
		Build_Rotor_Path(fin, cx, cy, rr);
		Gdiplus::Pen fpen(Make_Color(rotor_rgb, alpha(1.0f)), 2.5f * unit);
		fpen.SetLineJoin(Gdiplus::LineJoinRound);
		Graphics->DrawPath(&fpen, &fin);
		// Flanking arcs on filled quadrants: (-66,0)->(0,-66) and (+66,0)->(0,+66).
		Gdiplus::Pen apen(Make_Color(rotor_rgb, alpha(1.0f)), 3.4f * unit);
		float const ar = 66.0f * unit;
		Graphics->DrawArc(&apen, cx - ar, cy - ar, ar * 2.0f, ar * 2.0f, 180.0f, 90.0f);
		Graphics->DrawArc(&apen, cx - ar, cy - ar, ar * 2.0f, ar * 2.0f, 0.0f, 90.0f);
		// Outer dashed rotor ring (r=67, stroke-dasharray="101 4.24").
		Gdiplus::Pen dpen(Make_Color(house_rgb, alpha(0.74f)), 1.0f * unit);
		Gdiplus::REAL dpat[2] = {101.0f, 4.24f};
		dpen.SetDashPattern(dpat, 2);
		dpen.SetDashCap(Gdiplus::DashCapFlat);
		float const dr = 67.0f * unit;
		Graphics->DrawEllipse(&dpen, cx - dr, cy - dr, dr * 2.0f, dr * 2.0f);
	}

	stroke_circle(54.0f, 1.0f, house_rgb, 0.48f);

	// Double crosshairs + bold outer ticks (hud.template.html:69-70).
	{
		Gdiplus::Pen ch(Make_Color(house_rgb, alpha(0.59f)), 1.0f * unit);
		Graphics->DrawLine(&ch, cx - 120.0f * unit, cy, cx + 120.0f * unit, cy);
		Graphics->DrawLine(&ch, cx, cy - 86.0f * unit, cx, cy + 86.0f * unit);
		Graphics->DrawLine(&ch, cx - 120.0f * unit, cy + 4.0f * unit, cx + 120.0f * unit, cy + 4.0f * unit);
		Graphics->DrawLine(&ch, cx + 4.0f * unit, cy - 86.0f * unit, cx + 4.0f * unit, cy + 86.0f * unit);

		Gdiplus::Pen outer(Make_Color(house_rgb, alpha(1.0f)), 2.2f * unit);
		Graphics->DrawLine(&outer, cx - 117.0f * unit, cy, cx - 95.0f * unit, cy);
		Graphics->DrawLine(&outer, cx + 95.0f * unit, cy, cx + 117.0f * unit, cy);
		Graphics->DrawLine(&outer, cx, cy - 87.0f * unit, cx, cy - 68.0f * unit);
		Graphics->DrawLine(&outer, cx, cy + 68.0f * unit, cx, cy + 86.0f * unit);
	}

	// Dark center backing disc (r=44.5, hud.template.html:71).
	{
		float const cr = 44.5f * unit;
		if (opacity > 0.25f) {
			Gdiplus::SolidBrush fill(Make_Color(0x030403u, 255));
			Graphics->FillEllipse(&fill, cx - cr, cy - cr, cr * 2.0f, cr * 2.0f);
		}
		Gdiplus::Pen rim(Make_Color(house_rgb, alpha(1.0f)), 0.85f * unit);
		Graphics->DrawEllipse(&rim, cx - cr, cy - cr, cr * 2.0f, cr * 2.0f);
	}

	Graphics->SetSmoothingMode(prev);
}


void ShellCanvasClass::Draw_Radar_Graticule_Svg(float cx, float cy, float unit, unsigned green_rgb, unsigned accent_rgb, float opacity)
{
	if (Graphics == nullptr || unit <= 0.0f || opacity <= 0.005f) return;
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::SmoothingMode const prev = Graphics->GetSmoothingMode();
	Graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

	auto alpha = [&](float a) -> int {
		return std::clamp((int)std::lround(a * opacity * 255.0f), 0, 255);
	};
	auto stroke_circle = [&](float r, float w, unsigned rgb, float a) {
		Gdiplus::Pen p(Make_Color(rgb, alpha(a)), w * unit);
		Graphics->DrawEllipse(&p, cx - r * unit, cy - r * unit, r * 2.0f * unit, r * 2.0f * unit);
	};

	// 20-unit square phosphor grid covering -144..+144 (hud.template.html:76-78, 84).
	{
		Gdiplus::Pen grid(Make_Color(green_rgb, alpha(0.43f)), 0.9f * unit);
		for (int p = -140; p <= 140; p += 20) {
			float const off = (float)p * unit;
			Graphics->DrawLine(&grid, cx + off, cy - 144.0f * unit, cx + off, cy + 144.0f * unit);
			Graphics->DrawLine(&grid, cx - 144.0f * unit, cy + off, cx + 144.0f * unit, cy + off);
		}
	}

	// Double crosshairs (hud.template.html:86-87).
	{
		Gdiplus::Pen c0(Make_Color(green_rgb, alpha(0.82f)), 1.15f * unit);
		Graphics->DrawLine(&c0, cx - 144.0f * unit, cy, cx + 144.0f * unit, cy);
		Graphics->DrawLine(&c0, cx, cy - 144.0f * unit, cx, cy + 144.0f * unit);
		Gdiplus::Pen c1(Make_Color(green_rgb, alpha(0.45f)), 0.75f * unit);
		Graphics->DrawLine(&c1, cx - 144.0f * unit, cy + 4.0f * unit, cx + 144.0f * unit, cy + 4.0f * unit);
		Graphics->DrawLine(&c1, cx + 4.0f * unit, cy - 144.0f * unit, cx + 4.0f * unit, cy + 144.0f * unit);
	}

	// Concave 4-arc #fin rotor scaled 0.72 (r=72) with radial #phosphor fill (hud.template.html:79-83, 88-91).
	{
		float const rr = 72.0f * unit;
		Fill_Rotor_Radial(*Graphics, cx, cy, rr, green_rgb, 0.48f, 0.74f, 0.26f, 0.50f, opacity);
		Gdiplus::GraphicsPath fin;
		Build_Rotor_Path(fin, cx, cy, rr);
		Gdiplus::Pen fpen(Make_Color(green_rgb, alpha(1.0f)), 0.9f * unit);
		fpen.SetLineJoin(Gdiplus::LineJoinRound);
		Graphics->DrawPath(&fpen, &fin);
		Gdiplus::Pen apen(Make_Color(green_rgb, alpha(1.0f)), 1.6f * unit);
		float const ar = 75.6f * unit;
		Graphics->DrawArc(&apen, cx - ar, cy - ar, ar * 2.0f, ar * 2.0f, 180.0f, 90.0f);
		Graphics->DrawArc(&apen, cx - ar, cy - ar, ar * 2.0f, ar * 2.0f, 0.0f, 90.0f);
	}

	// Concentric rings + thick cutout-quadrant arcs (hud.template.html:92-96).
	stroke_circle(79.0f, 1.0f, green_rgb, 0.64f);
	{
		Gdiplus::Pen quad(Make_Color(green_rgb, alpha(0.48f)), 5.0f * unit);
		float const qr = 85.0f * unit;
		Graphics->DrawArc(&quad, cx - qr, cy - qr, qr * 2.0f, qr * 2.0f, 90.0f, 90.0f);
		Graphics->DrawArc(&quad, cx - qr, cy - qr, qr * 2.0f, qr * 2.0f, 270.0f, 90.0f);
	}
	stroke_circle(89.0f, 1.0f, green_rgb, 0.62f);
	stroke_circle(94.0f, 1.0f, accent_rgb, 0.52f);
	stroke_circle(97.0f, 1.0f, accent_rgb, 0.30f);

	// Center bullseye hub (hud.template.html:97-98).
	{
		float const r0 = 9.6f * unit;
		Gdiplus::SolidBrush hub_bg(Make_Color(0x081C13u, alpha(1.0f)));
		Graphics->FillEllipse(&hub_bg, cx - r0, cy - r0, r0 * 2.0f, r0 * 2.0f);
		Gdiplus::Pen hub_rim(Make_Color(green_rgb, alpha(1.0f)), 2.0f * unit);
		Graphics->DrawEllipse(&hub_rim, cx - r0, cy - r0, r0 * 2.0f, r0 * 2.0f);
		float const r1 = 5.9f * unit;
		Gdiplus::SolidBrush core(Make_Color(green_rgb, alpha(0.56f)));
		Graphics->FillEllipse(&core, cx - r1, cy - r1, r1 * 2.0f, r1 * 2.0f);
	}

	Graphics->SetSmoothingMode(prev);
}


void ShellCanvasClass::Draw_Radar_Surround_Svg(float cx, float cy, float unit, unsigned main_rgb, unsigned rim_rgb)
{
	if (Graphics == nullptr || unit <= 0.0f) return;
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::SmoothingMode const prev = Graphics->GetSmoothingMode();
	Graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

	float const r_main = 68.5f * unit;
	Gdiplus::Pen recess(Make_Color(0x100906u, 255), 6.0f * unit);
	Graphics->DrawEllipse(&recess, cx - r_main, cy - r_main, r_main * 2.0f, r_main * 2.0f);

	// Diagonal metallic inlay gradient matching #inlay (hud.template.html:102-106).
	Gdiplus::LinearGradientBrush inlay_grad(
		Gdiplus::PointF(cx - 36.8f * unit, cy - 80.0f * unit),
		Gdiplus::PointF(cx + 32.0f * unit, cy + 80.0f * unit),
		Make_Color(main_rgb, 255), Make_Color(main_rgb, 240));
	Gdiplus::Color colors[5] = {
		Make_Color(main_rgb, 255),
		Make_Color(main_rgb, 163),
		Make_Color(main_rgb, 235),
		Make_Color(main_rgb, 128),
		Make_Color(main_rgb, 240)
	};
	Gdiplus::REAL pos[5] = {0.0f, 0.36f, 0.56f, 0.91f, 1.0f};
	inlay_grad.SetInterpolationColors(colors, pos, 5);
	Gdiplus::Pen inlay(&inlay_grad, 3.6f * unit);
	Graphics->DrawEllipse(&inlay, cx - r_main, cy - r_main, r_main * 2.0f, r_main * 2.0f);

	float const r_out = 70.2f * unit;
	Gdiplus::Pen p_out(Make_Color(rim_rgb, 196), 0.65f * unit);
	Graphics->DrawEllipse(&p_out, cx - r_out, cy - r_out, r_out * 2.0f, r_out * 2.0f);

	float const r_in = 65.3f * unit;
	Gdiplus::Pen p_in(Make_Color(main_rgb, 153), 0.65f * unit);
	Graphics->DrawEllipse(&p_in, cx - r_in, cy - r_in, r_in * 2.0f, r_in * 2.0f);

	Graphics->SetSmoothingMode(prev);
}


void ShellCanvasClass::Draw_Gdi_Projection_Grid(float x, float y, float w, float h, unsigned rgb, float opacity)
{
	if (Graphics == nullptr || w <= 0.0f || h <= 0.0f || opacity <= 0.005f) return;
	DrawTimerType timer(STAT_SHAPES);
	Gdiplus::SmoothingMode const prev = Graphics->GetSmoothingMode();
	Graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

	// viewBox="0 0 240 200" with preserveAspectRatio="xMidYMid slice" (hud.template.html:46-54).
	float const s = std::max(w / 240.0f, h / 200.0f);
	float const ox = x + (w - 240.0f * s) * 0.5f;
	float const oy = y + (h - 200.0f * s) * 0.5f;
	auto mx = [&](float vx) { return ox + vx * s; };
	auto my = [&](float vy) { return oy + vy * s; };
	auto alpha = [&](float a) -> int {
		return std::clamp((int)std::lround(a * opacity * 255.0f), 0, 255);
	};

	struct Seg { float x0, y0, x1, y1; };
	static Seg const med[] = {
		{4,0,4,200}, {28,0,28,200}, {60,0,60,200}, {102,0,102,200}, {159,0,159,200}, {224,0,224,200},
		{0,86,192,0}, {0,116,240,58}, {0,146,240,137}, {0,176,122,200}
	};
	static Seg const fine[] = {
		{15,0,15,200}, {43,0,43,200}, {80,0,80,200}, {128,0,128,200}, {190,0,190,200},
		{0,101,240,19}, {0,131,240,98}, {0,161,240,178}
	};
	static Seg const bold[] = {
		{0,86,192,0}, {0,146,240,137}, {159,0,159,200}
	};

	{
		Gdiplus::Pen p(Make_Color(rgb, alpha(0.26f)), 0.45f * s);
		for (Seg const & l : fine) Graphics->DrawLine(&p, mx(l.x0), my(l.y0), mx(l.x1), my(l.y1));
	}
	{
		Gdiplus::Pen p(Make_Color(rgb, alpha(0.52f)), 1.15f * s);
		for (Seg const & l : med) Graphics->DrawLine(&p, mx(l.x0), my(l.y0), mx(l.x1), my(l.y1));
	}
	{
		Gdiplus::Pen halo(Make_Color(rgb, alpha(0.18f)), 5.5f * s);
		Gdiplus::Pen core(Make_Color(rgb, alpha(0.62f)), 2.5f * s);
		for (Seg const & l : bold) {
			Graphics->DrawLine(&halo, mx(l.x0), my(l.y0), mx(l.x1), my(l.y1));
			Graphics->DrawLine(&core, mx(l.x0), my(l.y0), mx(l.x1), my(l.y1));
		}
	}

	Graphics->SetSmoothingMode(prev);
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
		int rleft = left, rright = right;
		Clip_Row_Span(row, rleft, rright);
		if (rleft >= rright) continue;
		uint8_t const * mask = coverage + (size_t)(row - y) * width + (rleft - x);
		uint32_t * target = Pixels.data() + (size_t)row * Width + rleft;
		for (int column = rleft; column < rright; column++, mask++, target++) {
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
void ShellCanvasClass::Draw_Pixels(uint32_t const * pixels, int width, int height, float x, float y, float dstwidth, float dstheight, int alpha, bool area, bool cache)
{
	if (Graphics == nullptr || pixels == nullptr || width <= 0 || height <= 0) return;
	DrawTimerType timer(STAT_IMAGES);

	/*
	**	A picture drawn the same way frame after frame (a map preview, a backdrop) is scaled
	**	once with GDI+'s filtering, and copied straight in from then on.
	*/
	if (alpha >= 255 && cache) {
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
				int r0 = x0, r1 = x1;
				Clip_Row_Span(row, r0, r1);
				if (r0 >= r1) continue;
				uint32_t * target = Pixels.data() + (size_t)row * Width + r0;
				memcpy(target, found->Pixels.data() + (size_t)(row - top) * devw + (r0 - left), (size_t)(r1 - r0) * sizeof(uint32_t));
				if (Alpha) {
					// The source's top byte is unused in an opaque picture.
					for (int column = r0; column < r1; column++, target++) *target |= 0xFF000000u;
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
bool ShellCanvasClass::Draw_Image(char const * name, float x, float y, float width, float height, int alpha, uint32_t tint, bool grayscale)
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

	// A tinted or desaturated copy is kept apart from the plain one under a key no plain picture has.
	uint32_t const key = ((tint == LogoColor::NO_TINT) ? 0u : (0x01000000u | (tint & 0xFFFFFFu))) | (grayscale ? 0x02000000u : 0u);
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
		} else if (grayscale) {
			for (uint32_t & pixel : entry.Pixels) {
				unsigned a = pixel >> 24;
				if (a == 0) continue;
				unsigned lum = (((pixel >> 16) & 0xFF) * 77u + ((pixel >> 8) & 0xFF) * 150u + (pixel & 0xFF) * 29u) >> 8;
				pixel = (a << 24) | (lum << 16) | (lum << 8) | lum;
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
		int r0 = x0, r1 = x1;
		Clip_Row_Span(row, r0, r1);
		if (r0 >= r1) continue;
		uint32_t const * source = found->Pixels.data() + (size_t)(row - top) * devw + (r0 - left);
		uint32_t * target = Pixels.data() + (size_t)row * Width + r0;
		for (int column = r0; column < r1; column++, source++, target++) {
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


bool ShellCanvasClass::Draw_Image_Slice(char const * name, float sx, float sy, float sw, float sh, float x, float y, float width, float height, int alpha, uint32_t tint, bool grayscale)
{
	if (Graphics == nullptr || sw <= 0.0f || sh <= 0.0f || width <= 0.0f || height <= 0.0f || alpha <= 0) return(false);
	Gdiplus::Bitmap * image = Get_Image(name);
	if (image == nullptr) return(false);
	DrawTimerType timer(STAT_IMAGES);

	int const left = (int)floorf(OffX + x * Scale + 0.5f);
	int const top = (int)floorf(OffY + y * Scale + 0.5f);
	int const devw = (int)floorf(OffX + (x + width) * Scale + 0.5f) - left;
	int const devh = (int)floorf(OffY + (y + height) * Scale + 0.5f) - top;
	if (devw <= 0 || devh <= 0) return(true);

	int const sx16 = (int)std::lround(sx * 16.0f);
	int const sy16 = (int)std::lround(sy * 16.0f);
	int const sw16 = std::max(1, (int)std::lround(sw * 16.0f));
	int const sh16 = std::max(1, (int)std::lround(sh * 16.0f));
	uint32_t const key = ((tint == LogoColor::NO_TINT) ? 0u : (0x01000000u | (tint & 0xFFFFFFu))) | (grayscale ? 0x02000000u : 0u);
	ScaledImageType * found = Find_Scaled(image, (int)image->GetWidth(), (int)image->GetHeight(), devw, devh, key, sx16, sy16, sw16, sh16);
	if (found == nullptr) {
		ScaledImageType entry;
		entry.Source = (uint32_t const *)image;
		entry.SourceWidth = (int)image->GetWidth();
		entry.SourceHeight = (int)image->GetHeight();
		entry.SrcX16 = sx16;
		entry.SrcY16 = sy16;
		entry.SrcW16 = sw16;
		entry.SrcH16 = sh16;
		entry.Width = devw;
		entry.Height = devh;
		entry.Sum = key;
		entry.Pixels.assign((size_t)devw * devh, 0u);
		{
			Gdiplus::Bitmap target(devw, devh, devw * 4, PixelFormat32bppPARGB, (BYTE *)entry.Pixels.data());
			Gdiplus::Graphics g(&target);
			g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
			g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
			g.DrawImage(image, Gdiplus::RectF(0.0f, 0.0f, (Gdiplus::REAL)devw, (Gdiplus::REAL)devh), sx, sy, sw, sh, Gdiplus::UnitPixel);
			g.Flush(Gdiplus::FlushIntentionSync);
		}
		if (tint != LogoColor::NO_TINT) {
			for (uint32_t & pixel : entry.Pixels) {
				unsigned a = pixel >> 24;
				if (a == 0) continue;
				unsigned r = std::min(255u, (((pixel >> 16) & 0xFF) * 255u + a / 2) / a);
				unsigned g = std::min(255u, (((pixel >> 8) & 0xFF) * 255u + a / 2) / a);
				unsigned b = std::min(255u, ((pixel & 0xFF) * 255u + a / 2) / a);
				uint32_t mapped = LogoColor::Map_Pixel((r << 16) | (g << 8) | b, tint);
				pixel = (a << 24) | (Mul_255((mapped >> 16) & 0xFF, a) << 16) | (Mul_255((mapped >> 8) & 0xFF, a) << 8) | Mul_255(mapped & 0xFF, a);
			}
		} else if (grayscale) {
			for (uint32_t & pixel : entry.Pixels) {
				unsigned a = pixel >> 24;
				if (a == 0) continue;
				unsigned lum = (((pixel >> 16) & 0xFF) * 77u + ((pixel >> 8) & 0xFF) * 150u + (pixel & 0xFF) * 29u) >> 8;
				pixel = (a << 24) | (lum << 16) | (lum << 8) | lum;
			}
		}
		found = Keep_Scaled(std::move(entry));
	}

	Sync();
	unsigned const strength = (unsigned)std::clamp(alpha, 0, 255);
	int const x0 = std::max(left, ClipLeft);
	int const y0 = std::max(top, ClipTop);
	int const x1 = std::min(left + devw, ClipRight);
	int const y1 = std::min(top + devh, ClipBottom);
	for (int row = y0; row < y1; row++) {
		int r0 = x0, r1 = x1;
		Clip_Row_Span(row, r0, r1);
		if (r0 >= r1) continue;
		uint32_t const * src = found->Pixels.data() + (size_t)(row - top) * devw + (r0 - left);
		uint32_t * dst = Pixels.data() + (size_t)row * Width + r0;
		for (int col = r0; col < r1; col++, src++, dst++) {
			uint32_t pixel = *src;
			unsigned a = pixel >> 24;
			if (a == 0) continue;
			if (Alpha) {
				*dst = ShellBlend::Over_Premultiplied(*dst, pixel, strength);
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
			unsigned const keep = 255 - a;
			uint32_t const back = *dst;
			r += Mul_255((back >> 16) & 0xFF, keep);
			g += Mul_255((back >> 8) & 0xFF, keep);
			b += Mul_255(back & 0xFF, keep);
			*dst = 0xFF000000u | (std::min(r, 255u) << 16) | (std::min(g, 255u) << 8) | std::min(b, 255u);
		}
	}
	return(true);
}


bool ShellCanvasClass::Draw_Image_Slice_Mask(char const * name, float sx, float sy, float sw, float sh, float x, float y, float width, float height, unsigned rgb, int alpha)
{
	if (Graphics == nullptr || sw <= 0.0f || sh <= 0.0f || width <= 0.0f || height <= 0.0f || alpha <= 0) return(false);
	Gdiplus::Bitmap * image = Get_Image(name);
	if (image == nullptr) return(false);
	DrawTimerType timer(STAT_IMAGES);

	int const left = (int)floorf(OffX + x * Scale + 0.5f);
	int const top = (int)floorf(OffY + y * Scale + 0.5f);
	int const devw = (int)floorf(OffX + (x + width) * Scale + 0.5f) - left;
	int const devh = (int)floorf(OffY + (y + height) * Scale + 0.5f) - top;
	if (devw <= 0 || devh <= 0) return(true);

	int const sx16 = (int)std::lround(sx * 16.0f);
	int const sy16 = (int)std::lround(sy * 16.0f);
	int const sw16 = std::max(1, (int)std::lround(sw * 16.0f));
	int const sh16 = std::max(1, (int)std::lround(sh * 16.0f));
	uint32_t const key = 0x04000000u | (rgb & 0xFFFFFFu);
	ScaledImageType * found = Find_Scaled(image, (int)image->GetWidth(), (int)image->GetHeight(), devw, devh, key, sx16, sy16, sw16, sh16);
	if (found == nullptr) {
		ScaledImageType entry;
		entry.Source = (uint32_t const *)image;
		entry.SourceWidth = (int)image->GetWidth();
		entry.SourceHeight = (int)image->GetHeight();
		entry.SrcX16 = sx16;
		entry.SrcY16 = sy16;
		entry.SrcW16 = sw16;
		entry.SrcH16 = sh16;
		entry.Width = devw;
		entry.Height = devh;
		entry.Sum = key;
		entry.Pixels.assign((size_t)devw * devh, 0u);
		{
			Gdiplus::Bitmap target(devw, devh, devw * 4, PixelFormat32bppPARGB, (BYTE *)entry.Pixels.data());
			Gdiplus::Graphics g(&target);
			g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
			g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
			g.DrawImage(image, Gdiplus::RectF(0.0f, 0.0f, (Gdiplus::REAL)devw, (Gdiplus::REAL)devh), sx, sy, sw, sh, Gdiplus::UnitPixel);
			g.Flush(Gdiplus::FlushIntentionSync);
		}
		unsigned const rr = (rgb >> 16) & 0xFFu;
		unsigned const gg = (rgb >> 8) & 0xFFu;
		unsigned const bb = rgb & 0xFFu;
		for (uint32_t & pixel : entry.Pixels) {
			unsigned const a = pixel >> 24;
			if (a == 0) continue;
			unsigned const r = Mul_255((pixel >> 16) & 0xFFu, rr);
			unsigned const g = Mul_255((pixel >> 8) & 0xFFu, gg);
			unsigned const b = Mul_255(pixel & 0xFFu, bb);
			pixel = (a << 24) | (r << 16) | (g << 8) | b;
		}
		found = Keep_Scaled(std::move(entry));
	}

	Sync();
	unsigned const strength = (unsigned)std::clamp(alpha, 0, 255);
	int const x0 = std::max(left, ClipLeft);
	int const y0 = std::max(top, ClipTop);
	int const x1 = std::min(left + devw, ClipRight);
	int const y1 = std::min(top + devh, ClipBottom);
	for (int row = y0; row < y1; row++) {
		int r0 = x0, r1 = x1;
		Clip_Row_Span(row, r0, r1);
		if (r0 >= r1) continue;
		uint32_t const * src = found->Pixels.data() + (size_t)(row - top) * devw + (r0 - left);
		uint32_t * dst = Pixels.data() + (size_t)row * Width + r0;
		for (int col = r0; col < r1; col++, src++, dst++) {
			uint32_t pixel = *src;
			unsigned a = pixel >> 24;
			if (a == 0) continue;
			if (Alpha) {
				*dst = ShellBlend::Over_Premultiplied(*dst, pixel, strength);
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
			unsigned const keep = 255 - a;
			uint32_t const back = *dst;
			r += Mul_255((back >> 16) & 0xFF, keep);
			g += Mul_255((back >> 8) & 0xFF, keep);
			b += Mul_255(back & 0xFF, keep);
			*dst = 0xFF000000u | (std::min(r, 255u) << 16) | (std::min(g, 255u) << 8) | std::min(b, 255u);
		}
	}
	return(true);
}


bool ShellCanvasClass::Tile_Image(char const * name, float x, float y, float width, float height, float tile_w, float tile_h, int alpha)
{
	if (Graphics == nullptr || width <= 0.0f || height <= 0.0f || tile_w <= 0.0f || tile_h <= 0.0f || alpha <= 0) return(false);
	Gdiplus::Bitmap * image = Get_Image(name);
	if (image == nullptr) return(false);
	DrawTimerType timer(STAT_IMAGES);

	float const iw = (float)image->GetWidth();
	float const ih = (float)image->GetHeight();
	if (iw <= 0.0f || ih <= 0.0f) return(false);

	int const tw_px = std::max(1, (int)std::lround(tile_w * Scale));
	int const th_px = std::max(1, (int)std::lround(tile_h * Scale));
	if (tw_px <= 1024 && th_px <= 1024 && width > 0.0f && height > 0.0f && alpha > 0) {
		struct TileCacheEntry {
			std::string Name;
			int W = 0;
			int H = 0;
			std::vector<uint32_t> Pixels;
		};
		static std::vector<TileCacheEntry> tile_cache;
		TileCacheEntry * entry = nullptr;
		for (TileCacheEntry & e : tile_cache) {
			if (e.W == tw_px && e.H == th_px && e.Name == name) {
				entry = &e;
				break;
			}
		}
		if (entry == nullptr) {
			if (tile_cache.size() >= 16) tile_cache.erase(tile_cache.begin());
			TileCacheEntry created;
			created.Name = name;
			created.W = tw_px;
			created.H = th_px;
			created.Pixels.assign((size_t)tw_px * (size_t)th_px, 0u);
			Gdiplus::Bitmap tile_bmp(tw_px, th_px, tw_px * 4, PixelFormat32bppPARGB, (BYTE *)created.Pixels.data());
			Gdiplus::Graphics tg(&tile_bmp);
			tg.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
			tg.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
			tg.DrawImage(image, Gdiplus::Rect(0, 0, tw_px, th_px), 0, 0, (int)iw, (int)ih, Gdiplus::UnitPixel);
			tg.Flush(Gdiplus::FlushIntentionSync);
			tile_cache.push_back(std::move(created));
			entry = &tile_cache.back();
		}

		Sync();
		int const left = std::max((int)floorf(OffX + x * Scale + 0.5f), ClipLeft);
		int const top = std::max((int)floorf(OffY + y * Scale + 0.5f), ClipTop);
		int const right = std::min((int)floorf(OffX + (x + width) * Scale + 0.5f), ClipRight);
		int const bottom = std::min((int)floorf(OffY + (y + height) * Scale + 0.5f), ClipBottom);
		int const org_x = (int)floorf(OffX + 0.5f);
		int const org_y = (int)floorf(OffY + 0.5f);
		unsigned const strength = (unsigned)std::clamp(alpha, 0, 255);
		for (int row = top; row < bottom; ++row) {
			int r0 = left, r1 = right;
			Clip_Row_Span(row, r0, r1);
			if (r0 >= r1) continue;
			int ty = (row - org_y) % th_px;
			if (ty < 0) ty += th_px;
			uint32_t const * trow = entry->Pixels.data() + (size_t)ty * (size_t)tw_px;
			uint32_t * dst = Pixels.data() + (size_t)row * (size_t)Width + r0;
			int tx = (r0 - org_x) % tw_px;
			if (tx < 0) tx += tw_px;
			for (int col = r0; col < r1; ++col, ++dst) {
				uint32_t const pixel = trow[tx];
				if (++tx >= tw_px) tx = 0;
				unsigned a = pixel >> 24;
				if (a == 0) continue;
				if (Alpha) {
					*dst = ShellBlend::Over_Premultiplied(*dst, pixel, strength);
				} else if (a == 255 && strength == 255) {
					*dst = pixel;
				} else {
					unsigned r = (pixel >> 16) & 0xFFu;
					unsigned g = (pixel >> 8) & 0xFFu;
					unsigned b = pixel & 0xFFu;
					if (strength != 255) {
						a = Mul_255(a, strength);
						r = Mul_255(r, strength);
						g = Mul_255(g, strength);
						b = Mul_255(b, strength);
					}
					unsigned const keep = 255 - a;
					uint32_t const back = *dst;
					r += Mul_255((back >> 16) & 0xFFu, keep);
					g += Mul_255((back >> 8) & 0xFFu, keep);
					b += Mul_255(back & 0xFFu, keep);
					*dst = 0xFF000000u | (std::min(r, 255u) << 16) | (std::min(g, 255u) << 8) | std::min(b, 255u);
				}
			}
		}
		return(true);
	}

	Gdiplus::ImageAttributes attrs;
	if (alpha < 255) {
		Gdiplus::REAL const a = std::clamp(alpha, 0, 255) / 255.0f;
		Gdiplus::ColorMatrix cm = {
			1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, a,    0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 1.0f
		};
		attrs.SetColorMatrix(&cm, Gdiplus::ColorMatrixFlagsDefault, Gdiplus::ColorAdjustTypeBitmap);
	}
	Gdiplus::TextureBrush brush(image, Gdiplus::RectF(0.0f, 0.0f, iw, ih), alpha < 255 ? &attrs : nullptr);
	brush.SetWrapMode(Gdiplus::WrapModeTile);
	brush.ScaleTransform(tile_w / iw, tile_h / ih);
	Graphics->FillRectangle(&brush, x, y, width, height);
	return(true);
}


/// <summary>
/// Blends the whole canvas toward black.
/// </summary>
/// <param name="alpha">How much black to blend in, 0 to 255.</param>
void ShellCanvasClass::Darken(int alpha, bool preserve_alpha)
{
	DrawTimerType timer(STAT_DARKEN);
	Sync();

	if (Alpha) {
		unsigned veil = (unsigned)std::clamp(alpha, 0, 255);
		for (uint32_t & pixel : Pixels) {
			pixel = ShellBlend::Darken(pixel, veil, preserve_alpha);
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
		int r0 = x0, r1 = x1;
		Clip_Row_Span(row, r0, r1);
		if (r0 >= r1) continue;
		uint32_t const * source = pixels + (size_t)(row - y) * width + (r0 - x);
		uint32_t * target = Pixels.data() + (size_t)row * Width + r0;
		for (int column = r0; column < r1; column++, source++, target++) {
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
