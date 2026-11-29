// hudshot: draws parts of the v2 in-game sidebar offline and writes them to PNG files.
//
//   hudshot.exe <output folder>
//
// The drawing functions are the engine's own, cut out of hud.cpp by extract.py; only the game
// state they read is stood in for here. Fonts and Shell art come from the folders linked beside
// the exe (see build.ps1). Nothing of the engine besides shelldraw.cpp is linked.

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "shelldraw.h"


namespace {

// What the extracted code reads of the rest of the engine.
enum RTTIType {RTTI_NONE, RTTI_SPECIAL, RTTI_BUILDINGTYPE, RTTI_UNITTYPE};
struct FactoryClass {enum {STEP_COUNT = 54};};
struct RGBStub {int R, G, B; int Get_Red(void) const {return R;} int Get_Green(void) const {return G;} int Get_Blue(void) const {return B;}};
struct HouseClass {RGBStub RemapColorRGB; bool IsObserver;};
struct MapStub {bool IsCameoText;} Map = {true};
struct OptionsStub {bool ShowKeyHints;} Options = {true};
struct ShapeSet;

HouseClass * PlayerPtr = nullptr;
HouseClass const * _PaintHouse = nullptr;
unsigned _PaintAccent = 0;

int const PIECE_CARD = 0;
int const HUD_COLUMNS = 3;
int const HUD_MAX_ROWS = 16;
int const HUD_CARDS = HUD_COLUMNS * HUD_MAX_ROWS;
float const HUD_CARD_TOP = 4.0f;
float const HUD_CARD_BAR = 8.0f;
float const HUD_POWER_CAUTION = 0.9f;
unsigned const HUD_OBSERVER_GREY = 0xA7ACB3;
unsigned const HUD_OBSERVER_GREY_TEXT = 0xCACDD2;
char const * const _TabKeys[4] = {"Q", "W", "E", "R"};

enum HudCardStateType {CARD_EMPTY, CARD_IDLE, CARD_BUILDING, CARD_HOLD, CARD_READY, CARD_BUSY, CARD_LOCK, CARD_CHARGING};

struct HudPieceStruct {float X; float Y; float W; float H; unsigned long long Key; bool IsValid;};
struct HudCardStruct {int State; RTTIType Type; int ID; int Stage; int Count; int Cost; ShapeSet const * Cameo; FactoryClass * Factory; char Name[64]; char Badge[24];};
struct HudCameoStruct {int Width; int Height; int SourceWidth; int SourceHeight; unsigned Used; std::vector<uint32_t> Normal; std::vector<uint32_t> Dim;};
struct HudGlyphStruct {bool IsParsed; std::vector<std::vector<float>> Paths; std::vector<bool> Closed;};
struct Rect {int X; int Y; int Width; int Height;};

ShellCanvasClass * _Canvas = nullptr;
float _Scale = 1.0f;
int _CameoScale = 2;
float _CameoFit = 1.0f;
char _GridChip[HUD_CARDS][12];
HudPieceStruct _Pieces[HUD_CARDS + 1];

unsigned Accent(void) {return(_PaintHouse != nullptr ? _PaintAccent : HUD_OBSERVER_GREY);}
unsigned Accent_Text(void)
{
	if (_PaintHouse == nullptr) return(HUD_OBSERVER_GREY_TEXT);
	unsigned a = Accent();
	int r = (a >> 16) & 0xFF, g = (a >> 8) & 0xFF, b = a & 0xFF;
	r += (255 - r) * 3 / 10; g += (255 - g) * 3 / 10; b += (255 - b) * 3 / 10;
	return(((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)b);
}
bool Player_Is_Nod(void) {return(false);}
Rect Piece_Rect(HudPieceStruct const & piece)
{
	int left = (int)floorf(piece.X * _Scale);
	int top = (int)floorf(piece.Y * _Scale);
	int right = (int)ceilf((piece.X + piece.W) * _Scale);
	int bottom = (int)ceilf((piece.Y + piece.H) * _Scale);
	return(Rect{left, top, right - left, bottom - top});
}
HudCameoStruct const * Fetch_Cameo(ShapeSet const * shape);

void DebugString(char const * format, ...)
{
	va_list args;
	va_start(args, format);
	printf("  [debug log] ");
	vprintf(format, args);
	va_end(args);
}

// The engine's decoder is WIC; GDI+ reads the same PNG for the preview.
bool Image_Read(char const * path, std::vector<uint32_t> & pixels, int & width, int & height)
{
	wchar_t wide[MAX_PATH];
	MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH);
	Gdiplus::Bitmap bitmap(wide);
	if (bitmap.GetLastStatus() != Gdiplus::Ok) return(false);
	width = (int)bitmap.GetWidth();
	height = (int)bitmap.GetHeight();
	pixels.assign((size_t)width * height, 0);
	Gdiplus::BitmapData data;
	Gdiplus::Rect all(0, 0, width, height);
	if (bitmap.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) return(false);
	for (int y = 0; y < height; y++) memcpy(&pixels[(size_t)y * width], (char *)data.Scan0 + (size_t)y * data.Stride, (size_t)width * 4);
	bitmap.UnlockBits(&data);
	return(true);
}

void Begin_Piece(HudPieceStruct const & piece, unsigned fill)
{
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, fill);
}

void End_Piece(HudPieceStruct & piece)
{
	_Canvas->Clear_Clip();
	piece.IsValid = true;
}

#include "_gen/hudparts.inc"


int Save_Png(ShellCanvasClass & canvas, char const * path);
HudPieceStruct Piece(float x, float y, float w, float h);


// Cameo fixtures: the shape pointer carries (index, hd). The HD side goes through the engine's own
// Load_Hd_Cameo (the Cameos folder is linked beside the exe); the original side is the extracted
// 64 x 48 cameo, enlarged by the whole-number scale exactly as Fetch_Cameo does. A cameo with no
// HD file falls back to the original, as in the engine.
char const * const _FixtureNames[5] = {"ORCAICON", "WEAPICON", "SMCHICON", "IONCICON", "BRRKICON"};
char const * const _FixtureTitles[5] = {"Orca Fighter", "War Factory", "Wolverine", "Ion Cannon", "Barracks"};
std::unordered_map<uintptr_t, HudCameoStruct> _FixtureCache;

ShapeSet const * Fixture_Shape(int index, bool hd) {return((ShapeSet const *)(uintptr_t)(1 + index * 2 + (hd ? 1 : 0)));}

bool Build_Original_Cameo(int index, HudCameoStruct & entry)
{
	char path[MAX_PATH];
	sprintf(path, "C:/Westwood/SUN/modernization/graphics/cameos/%s/%s.SHP/frame_0000.png", _FixtureNames[index], _FixtureNames[index]);
	std::vector<uint32_t> big;
	int bw = 0, bh = 0;
	if (!Image_Read(path, big, bw, bh) || bw != 64 || bh != 48) return(false);
	int scale = _CameoScale;
	entry.Width = 64 * scale;
	entry.Height = 48 * scale;
	entry.Normal.resize((size_t)entry.Width * entry.Height);
	entry.Dim.resize((size_t)entry.Width * entry.Height);
	for (int y = 0; y < entry.Height; y++) {
		for (int x = 0; x < entry.Width; x++) {
			uint32_t pixel = big[(size_t)(y / scale) * bw + (size_t)(x / scale)] | 0xFF000000u;
			unsigned red = (pixel >> 16) & 255, green = (pixel >> 8) & 255, blue = pixel & 255;
			unsigned grey = (red * 77 + green * 150 + blue * 29) >> 8;
			unsigned dim = 5 + (grey * 90) / 255;
			entry.Normal[(size_t)y * entry.Width + x] = pixel;
			entry.Dim[(size_t)y * entry.Width + x] = 0xFF000000u | (dim << 16) | ((dim + 1) << 8) | (dim + 2);
		}
	}
	return(true);
}

HudCameoStruct const * Fetch_Cameo(ShapeSet const * shape)
{
	uintptr_t key = (uintptr_t)shape;
	if (key == 0) return(nullptr);
	auto found = _FixtureCache.find(key);
	if (found != _FixtureCache.end()) return(found->second.Width > 0 ? &found->second : nullptr);

	int index = (int)((key - 1) / 2);
	bool hd = (((key - 1) & 1) != 0);
	HudCameoStruct entry = {};
	if (hd) {
		char file[64];
		sprintf(file, "%s.SHP", _FixtureNames[index]);
		Hud_Note_Shape_Name(file, shape);
		if (Load_Hd_Cameo(shape, entry)) {
			entry.Width = 64 * _CameoScale;
			entry.Height = 48 * _CameoScale;
		}
	}
	if (entry.Width == 0) {
		entry = HudCameoStruct{};
		Build_Original_Cameo(index, entry);
	}
	return(&_FixtureCache.emplace(key, std::move(entry)).first->second);
}


// Build cards with the HD picture and the original side by side at the 1080p and 4K card sizes, in
// the normal, locked (greyed) and building states, drawn by the engine's own Paint_Card.
void Cameo_Comparison(char const * folder)
{
	struct SizeType {char const * Name; float Scale; int CameoScale;};
	SizeType const sizes[2] = {{"1080p", 0.5f, 1}, {"4k", 1.0f, 2}};
	int const rowStates[3] = {CARD_IDLE, CARD_LOCK, CARD_BUILDING};
	float const cardw = 134.0f;
	float const cardh = HUD_CARD_TOP + 96.0f + 28.0f + HUD_CARD_BAR;
	float const gap = 6.0f;
	float const pairgap = 16.0f;
	int const pairs = 5;
	float const width = pairs * (2 * cardw + gap + pairgap);
	float const height = 3 * (cardh + gap);
	HouseClass house = {{230, 184, 48}, false};
	for (SizeType const & size : sizes) {
		ShellCanvasClass canvas;
		canvas.Resize((int)ceilf(width * size.Scale), (int)ceilf(height * size.Scale));
		_Canvas = &canvas;
		_Scale = size.Scale;
		_CameoScale = size.CameoScale;
		_CameoFit = 1.0f;
		_FixtureCache.clear();
		_PaintHouse = &house;
		_PaintAccent = 0xE6B830;
		canvas.Set_Transform(_Scale, 0.0f, 0.0f);
		canvas.Clear(SHELL_PANEL);
		for (int row = 0; row < 3; row++) {
			for (int pair = 0; pair < pairs; pair++) {
				for (int side = 0; side < 2; side++) {
					HudCardStruct card = {};
					card.State = rowStates[row];
					card.Type = RTTI_UNITTYPE;
					card.Cost = 1000;
					card.Count = (row == 0 && pair == 1) ? 2 : 0;
					card.Stage = (row == 2) ? 24 : 0;
					card.Cameo = Fixture_Shape(pair, side == 0);
					strcpy(card.Name, _FixtureTitles[pair]);
					strcpy(card.Badge, row == 1 ? "LOCK" : "");
					float x = pair * (2 * cardw + gap + pairgap) + side * (cardw + gap);
					HudPieceStruct piece = Piece(x, row * (cardh + gap), cardw, cardh);
					Paint_Card(piece, card, false, 0, 0);
				}
			}
		}
		_PaintHouse = nullptr;
		std::string path = std::string(folder) + "/cameo_cards_" + size.Name + ".png";
		Save_Png(canvas, path.c_str());
	}
}


int Save_Png(ShellCanvasClass & canvas, char const * path)
{
	canvas.Sync();
	int const w = canvas.Get_Width();
	int const h = canvas.Get_Height();
	Gdiplus::Bitmap source(w, h, w * 4, PixelFormat32bppRGB, (BYTE *)canvas.Get_Pixels());
	UINT count = 0;
	UINT size = 0;
	Gdiplus::GetImageEncodersSize(&count, &size);
	std::vector<char> buffer(size);
	Gdiplus::ImageCodecInfo * codecs = (Gdiplus::ImageCodecInfo *)buffer.data();
	Gdiplus::GetImageEncoders(count, size, codecs);
	CLSID png = {};
	for (UINT at = 0; at < count; at++) {
		if (wcscmp(codecs[at].MimeType, L"image/png") == 0) png = codecs[at].Clsid;
	}
	wchar_t wide[MAX_PATH];
	MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH);
	return(source.Save(wide, &png, nullptr) == Gdiplus::Ok ? 0 : 1);
}


HudPieceStruct Piece(float x, float y, float w, float h) {return(HudPieceStruct{x, y, w, h, 0, false});}


// The glyph set at the sizes the HUD uses: 40 in the head, about 46 in a bar button, 24 small.
void Glyph_Sheet(char const * folder)
{
	char const * names[GLYPH_COUNT] = {"REPAIR", "SELL", "POWER", "WAY", "GEAR", "BARRACKS", "TURRET", "INF", "TANK", "UP", "DOWN",
		"GDI", "NOD", "FLAGS", "CHAT", "GUARD", "STOP", "SCATTER", "DEPLOY", "GROUP", "BEACON", "TAUNT", "ATTACKMOVE", "HOLDGROUND", "REVERSE", "EYE (NEW)"};
	int const columns = 7;
	float const cell = 150.0f;
	int const rows = (GLYPH_COUNT + columns - 1) / columns;
	ShellCanvasClass canvas;
	canvas.Resize((int)(columns * cell), (int)(rows * cell + 210.0f));
	_Canvas = &canvas;
	canvas.Set_Transform(1.0f, 0.0f, 0.0f);
	canvas.Clear(SHELL_PANEL);
	for (int glyph = 0; glyph < GLYPH_COUNT; glyph++) {
		float x = (glyph % columns) * cell;
		float y = (glyph / columns) * cell;
		bool eye = (glyph == GLYPH_EYE);
		canvas.Frame(x + 6.0f, y + 6.0f, cell - 12.0f, cell - 12.0f, 2.0f, eye ? HUD_OBSERVER_GREY : 0x24252B);
		float size = 72.0f;
		Draw_Glyph(canvas, glyph, x + (cell - size) / 2.0f, y + 18.0f, size, std::max(1.5f, size * 0.065f), eye ? HUD_OBSERVER_GREY : SHELL_WHITE);
		canvas.Text(x + cell / 2.0f, y + cell - 40.0f, names[glyph], SHELL_FONT_MONO, 16.0f, eye ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_CENTER, 0.1f);
	}
	// The eye at the sizes it is drawn: the sidebar head (40, stroke 3) and the switcher cell.
	float y = rows * cell + 20.0f;
	canvas.Text(12.0f, y, "EYE AT USE SIZES: HEAD 40 / SWITCHER 47 / 24 / 16", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
	Draw_Glyph(canvas, GLYPH_EYE, 20.0f, y + 40.0f, 40.0f, 3.0f, HUD_OBSERVER_GREY);
	Draw_Glyph(canvas, GLYPH_EYE, 90.0f, y + 36.0f, 47.0f, 3.05f, HUD_OBSERVER_GREY);
	Draw_Glyph(canvas, GLYPH_EYE, 170.0f, y + 48.0f, 24.0f, 1.56f, HUD_OBSERVER_GREY);
	Draw_Glyph(canvas, GLYPH_EYE, 220.0f, y + 52.0f, 16.0f, 1.5f, HUD_OBSERVER_GREY);
	// Beside the faction marks it replaces, at the head size.
	Draw_Glyph(canvas, GLYPH_GDI, 300.0f, y + 40.0f, 40.0f, 3.0f, 0xE6B422);
	Draw_Glyph(canvas, GLYPH_NOD, 360.0f, y + 40.0f, 40.0f, 3.0f, 0xE04040);
	Draw_Glyph(canvas, GLYPH_EYE, 420.0f, y + 40.0f, 40.0f, 3.0f, HUD_OBSERVER_GREY);
	std::string path = std::string(folder) + "\\glyphs_with_eye.png";
	Save_Png(canvas, path.c_str());
}


struct HouseFixture {char const * Name; unsigned Accent; int R, G, B; bool Nod; bool Defeated;};
HouseFixture const _Houses[4] = {
	{"PLAYER", 0xE6B830, 230, 184, 48, false, false},
	{"BOB", 0xE05050, 224, 80, 80, true, false},
	{"COMPUTER (HARD)", 0x5C8CFF, 92, 140, 255, false, false},
	{"DANA", 0x5CC070, 92, 192, 112, true, true},
};


void Rows(HudWatchRowStruct * rows, int current)
{
	for (int index = 0; index < 4; index++) {
		memset(&rows[index], 0, sizeof(rows[index]));
		strcpy(rows[index].Name, _Houses[index].Name);
		rows[index].Colour = _Houses[index].Accent;
		rows[index].IsNod = _Houses[index].Nod;
		rows[index].IsDefeated = _Houses[index].Defeated;
		rows[index].IsCurrent = (index == current);
	}
}


// The sidebar laid out as Hud_Layout lays it out, in design units (440 x 2160).
void Sidebar(char const * folder, int watched)
{
	ShellCanvasClass canvas;
	canvas.Resize(440, 2160);
	_Canvas = &canvas;
	_Scale = 1.0f;
	canvas.Set_Transform(1.0f, 0.0f, 0.0f);
	canvas.Clear(SHELL_PANEL);
	canvas.Fill(0.0f, 0.0f, 2.0f, 2160.0f, SHELL_RULE);
	float const left = 16.0f;
	float const inner = 440.0f - 32.0f;
	HudPieceStruct brand = Piece(left, 12.0f, 170.0f, 56.0f);
	HudPieceStruct clock = Piece(left + 170.0f, 12.0f, inner - 170.0f, 56.0f);
	HudPieceStruct credits = Piece(left, 76.0f, 248.0f, 112.0f);
	HudPieceStruct power = Piece(left + 256.0f, 76.0f, inner - 256.0f, 112.0f);
	HudPieceStruct radarhead = Piece(left, 200.0f, inner, 36.0f);
	HudPieceStruct radar = Piece(left + 2.0f, 238.0f, inner - 4.0f, 270.0f);
	float const modew = (inner - 7.0f * 4) / 5;
	float const modeh = modew * 169.0f / HUD_MODE_CELL;
	float const modetop = 520.0f;
	HudPieceStruct list = Piece(left, modetop, inner, 2096.0f + 48.0f - modetop);
	HudPieceStruct bar = Piece(left, modetop, inner, modeh);

	HouseClass house = {{_Houses[watched < 0 ? 0 : watched].R, _Houses[watched < 0 ? 0 : watched].G, _Houses[watched < 0 ? 0 : watched].B}, false};
	char const * name = (watched >= 0) ? _Houses[watched].Name : "";
	unsigned colour = (watched >= 0) ? _Houses[watched].Accent : HUD_OBSERVER_GREY;

	canvas.Frame(radar.X - 2.0f, radar.Y - 2.0f, radar.W + 4.0f, radar.H + 4.0f, 2.0f, SHELL_RULE);
	Paint_Brand_Spectator(brand, name, colour);
	Paint_Clock(clock, "T+12:40", "02:47");
	Paint_Radar_Head(radarhead, true);
	Begin_Piece(radar, 0x2A2418);
	canvas.Text(radar.X + radar.W / 2.0f, radar.Y + radar.H / 2.0f - 12.0f, "(radar)", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
	End_Piece(radar);

	HudWatchRowStruct rows[4];
	Rows(rows, watched);
	if (watched < 0) {
		Paint_Off(credits, "CR");
		Paint_Off(power, "PWR");
		Paint_House_List(list, rows, 4, 2);
	} else {
		_PaintHouse = &house;
		_PaintAccent = colour;
		{ char const * s = getenv("HUD_STORED"); char const * c = getenv("HUD_CAPACITY"); Paint_Credits(credits, 4250, 1310, false, s ? atoi(s) : 0, c ? atoi(c) : 0); }
		_PaintHouse = nullptr;
		Paint_Power(power, 300, 240, false);
		Paint_House_Bar(bar, rows, 4, -1);
		float const tabw = (inner - 6.0f * 3) / 4;
		float const tabh = tabw * 251.0f / HUD_TAB_CELL;
		float const tabtop = modetop + modeh + 8.0f;
		_PaintHouse = &house;
		for (int tab = 0; tab < 4; tab++) {
			HudPieceStruct piece = Piece(left + tab * (tabw + 6.0f), tabtop, tabw, tabh);
			Paint_Tab(piece, tab, tab == 3, tab == 0, tab == 2, false);
		}
		float const gridtop = tabtop + tabh + 8.0f;
		float const cardw = (inner - 6.0f * 2) / 3;
		float const cardh = HUD_CARD_TOP + 96.0f + 28.0f + HUD_CARD_BAR;
		HudCardStruct cards[5] = {};
		char const * names[5] = {"Titan", "Wolverine", "Amphibious APC", "Mammoth Mk. II", "Orca Fighter"};
		int states[5] = {CARD_BUILDING, CARD_HOLD, CARD_IDLE, CARD_IDLE, CARD_READY};
		for (int at = 0; at < 5; at++) {
			cards[at].State = states[at];
			cards[at].Type = RTTI_UNITTYPE;
			cards[at].Stage = (at == 0) ? 30 : ((at == 1) ? 12 : 0);
			cards[at].Cost = 800 + at * 100;
			cards[at].Count = (at == 2) ? 3 : ((at == 0) ? 2 : 0);
			strcpy(cards[at].Name, names[at]);
			strcpy(cards[at].Badge, at == 0 ? "55%" : (at == 1 ? "ON HOLD" : (at == 4 ? "READY" : "QUEUED")));
		}
		for (int slot = 0; slot < 15; slot++) {
			HudPieceStruct piece = Piece(left + (slot % 3) * (cardw + 6.0f), gridtop + (slot / 3) * (cardh + 6.0f), cardw, cardh);
			HudCardStruct empty = {};
			Paint_Card(piece, slot < 5 ? cards[slot] : empty, false, 0, 0);
		}
		float const queuew = (inner - 8.0f * 5) / 6;
		for (int at = 0; at < 6; at++) {
			HudPieceStruct piece = Piece(left + at * (queuew + 8.0f), 2020.0f, queuew, 64.0f);
			HudCardStruct empty = {};
			Paint_Queue(piece, at < 5 ? cards[at] : empty, false);
		}
		_PaintHouse = nullptr;
		Paint_Pager(_Pieces[0] = Piece(left, 2096.0f, inner, 48.0f), 1, 1, 0);
	}
	std::string path = std::string(folder) + (watched < 0 ? "\\sidebar_observer_no_house.png" : "\\sidebar_observer_watching.png");
	Save_Png(canvas, path.c_str());
}

}


int main(int argc, char ** argv)
{
	if (argc < 2) {
		printf("usage: hudshot <output folder>\n");
		return(2);
	}
	if (!Shell_Graphics_Startup()) {
		printf("GDI+ did not start\n");
		return(1);
	}
	if (argc > 2 && strcmp(argv[2], "cameos") == 0) {
		Cameo_Comparison(argv[1]);
		printf("written to %s\n", argv[1]);
		return(0);
	}
	Glyph_Sheet(argv[1]);
	Sidebar(argv[1], -1);
	Sidebar(argv[1], 1);
	printf("written to %s\n", argv[1]);
	return(0);
}
