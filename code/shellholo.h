/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable shell: the presentation state the main menu and the World Domination Tour share
// (clock, page crossfades, the frame handed to gpushell). It outlives both screens, so a change
// from one to the other eases instead of cutting. Presentation only: nothing here reads or writes
// game state, the scenario, the save or the game's random numbers.

#pragma once

#include "gpushell.h"
#include "holodome.h"
#include "savethumb.h"
#include "shelldraw.h"
#include "shellskin.h"
#include "shelltheme.h"
#include "shelltip.h"
#include "wdttour.h"

#include <cstdint>
#include <future>
#include <string>
#include <string_view>
#include <vector>

class ShellScreenClass;

// Additional ShellHitType flag for wheel input handled entirely by the globe layer.
constexpr int HOLO_HIT_ZOOM = 1 << 8;

// The preview's #stage CSS variables, GDI and Nod (template.html:13-14, 43), as 0xRRGGBB.
struct HoloPaletteType {
	unsigned Page;
	unsigned Panel;
	unsigned Panel2;
	unsigned Hair;
	unsigned Rule;
	unsigned Rule2;
	unsigned Muted;
	unsigned Soft;
	unsigned White;
	unsigned Ink;			// text on a white fill, #090c0e
	unsigned InkSoft;		// secondary text on a white fill, #2c353e
	unsigned Green;
	unsigned Amber;
	unsigned Red;
	unsigned Blue;
	unsigned Violet;
	unsigned Ctx;
	unsigned StatusBorder;	// #242d35
	unsigned RowBg;
	int RowBgAlpha;
	unsigned RowHover;
	int RowHoverAlpha;
	unsigned Pr;			// panel tint for rgba(var(--pr), .66)
	uint32_t Lattice;		// 0xAARRGGBB
	unsigned GroundIn;
	unsigned GroundOut;
	unsigned Dot;
	unsigned Gdi;			// GDI's own colour, amber in both schemes as on the globe (decision 19); Amber is the scheme's accent
	unsigned Hot;			// the Nod scheme's highlight, CABAL's orange (decision 26); 0 in the GDI scheme
	unsigned Signal = 0xB9EAFF;		// MenuStudio luminous focus ink
	unsigned WashInk = 0x1F8FFF;	// MenuStudio gradient focus wash RGB
	int WashAlpha = 92;				// MenuStudio wash peak alpha
};

// A highlight: the scheme's orange in the Nod scheme, base in the GDI scheme. Besides the highlights it
// colours the borders of focused or hovered panels and the viewport's corner brackets (decision 30).
inline unsigned Holo_Hi(HoloPaletteType const & pal, unsigned base) {return(pal.Hot != 0 ? pal.Hot : base);}

HoloPaletteType const & Holo_Palette(bool nod);
HoloPaletteType const & Holo_Palette_For(ShellThemeMode theme);
// The skin that draws a flat page in a scheme's colours (shellskin.h, queue/w2/holopages-2520.md).
ShellSkin::SkinType Holo_Skin(bool nod);
ShellSkin::SkinType Holo_Skin_For(ShellThemeMode theme);

// The preview's CSS pieces the holotable screens share, in design units.
// Where a CSS line box's text starts: the em box sits about .15 of the size below the box top.
inline float Holo_Css_Text(float top, float size) {return(top + size * 0.15f);}
// Disabled or unavailable text: the scheme's muted grey at this alpha keeps about 3:1 on the rows' ground in
// both schemes (GDI 3.2:1, Nod 3.1:1), as the HUD's disabled text does (hud.cpp HUD_DISABLED_ALPHA).
int const HOLO_DISABLED_ALPHA = 175;

// A line of text is never cut (decision 31, the HUD's rule, holotext.h): Holo_Line_Fit shrinks it in 1-unit
// steps from size down to floor; what still overflows room scrolls. A canvas that cannot measure yet (not sized)
// is not fitted. digits: measured with its digits in cells of one width (Holo_Number).
struct HoloLineFitType {
	float Size = 0.0f;		// the size it is drawn at
	float Width = 0.0f;		// its width at that size
	bool Scrolls = false;	// wider than room even at the floor
	float Overflow = 0.0f;	// how far it overflows room at that size (0 when it fits)
};
HoloLineFitType Holo_Line_Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float room, float tracking,
	bool digits = false);
// Draws a line in the box from x, room wide: y is the em top at size, and a shrunk line keeps the same middle.
// A line that fits is aligned in the box; one that scrolls starts at x, moves by clock (seconds of the holotable's
// clock) and is clipped to the box (the canvas's clip is cleared afterwards: no caller draws it inside a clip of
// its own). Returns the width taken (at most room); fit, when given, receives the fit, so the caller can tell
// whether it scrolls and draw it again as the clock moves.
float Holo_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
	unsigned rgb, float tracking, double clock, ShellAlignType align = SHELL_ALIGN_LEFT, int alpha = 255, HoloLineFitType * fit = nullptr,
	bool digits = false);
// Wrapped text that is never cut (decision 31): shrunk in 1-unit steps from size to floor until its lines take no more
// height than lines * lead * size did; at the floor every line is kept. Returns the size; lines receives the lines.
float Holo_Wrap_Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float width, int lines, float lead,
	std::vector<std::string> & out);

// The lines of a page that scroll (decision 31). While the page is drawn (Begin to End), a line that scrolls is left out of
// it and kept here; each pass draws it into a sprite of its own (FIRST..FIRST+SLOTS-1), again only when its shift
// has moved a whole device pixel. Past the sprites (or while not Open) a line is drawn on the page and Overflowed tells the screen to
// draw its page again as the line moves.
struct HoloMarqueeType {
	float X = 0.0f;
	float Y = 0.0f;
	float Room = 0.0f;
	std::string Text;
	ShellFontType Font = SHELL_FONT_MONO;
	float Size = 0.0f;
	float Floor = 0.0f;
	unsigned Rgb = 0;
	float Tracking = 0.0f;
	int Alpha = 255;
	bool Digits = false;
	float Overflow = 0.0f;
	int Shown = -1;			// the device-pixel shift its sprite holds, -1 none yet
};
class HoloMarqueesClass
{
	public:
		static int const FIRST = 17;
		static int const SLOTS = 7;
		bool Drawing = false;		// the page is being drawn
		bool Open = false;			// lines may be taken (the screen clears it while something is drawn over the page)
		bool Overflowed = false;	// a line not taken scrolls on the page itself
		double Drawn = -10.0;		// when the page was drawn (the holotable's clock)
		void Begin(double now) {Lines.clear(); Overflowed = false; Drawing = Open = true; Drawn = now;}
		void End(void) {Drawing = Open = false;}
		// A line of the page (Holo_Line's arguments): a line that scrolls is taken while the page is open.
		float Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
			unsigned rgb, float tracking, ShellAlignType align = SHELL_ALIGN_LEFT, int alpha = 255, bool digits = false);
		// The lines taken so far are drawn on the page as they stand now and given up: something is drawn over
		// them (a window over a flat page), and a sprite would sit on top of it. They do not move until the page
		// is drawn again.
		void Flush(ShellCanvasClass & canvas);
		// Each pass: draws the sprites whose shift moved and adds them to the frame.
		void Pass(void);
		// The page must be drawn again (lines past the sprites move; 20 a second).
		bool Page_Due(double now) const {return(Overflowed && now - Drawn >= 0.05);}
	private:
		std::vector<HoloMarqueeType> Lines;
};
// The logos that turn, in the order of their layers (HOLO_SPIN_GDI on).
enum HoloSpinType {
	SPIN_GDI,
	SPIN_NOD,
	SPIN_EVA,
	SPIN_CABAL,
	SPIN_GDI_FS,	// Firestorm: the gilt Talon
	SPIN_NOD_FS,	// Firestorm: the red scorpion
	SPIN_COUNT,
};
inline int Holo_Side_Spin(bool nod) {return(nod ? SPIN_NOD : SPIN_GDI);}

// The logos of a page. One turns while its control is pointed at or selected, then finishes its turn and rests facing
// front. While the page is drawn (Begin to End) a logo is left out of it and kept here; each pass draws it over the
// page, so a turning logo never has the page drawn again. Outside Begin and End it is drawn still, on the canvas.
// So it is while the page moves in, so that the logos move with it; they start to turn once it stands.
class HoloLogosClass
{
	public:
		void Begin(double now);
		void End(void);
		// False when the logo has no sheet: the caller draws its own fallback. key tells the page's logos apart.
		bool Add(ShellCanvasClass & canvas, int key, int kind, float x, float y, float size, bool active, int alpha = 255);
		// Something drawn over the page here hides the logos taken so far (a tip, an open list, a notice).
		void Cover(float x, float y, float w, float h) {if (Drawing) Covers.push_back({x, y, w, h, (int)Logos.size()});}
		// Draws the logos taken so far on the page, facing front, and gives them up: a veil comes over them.
		void Flush(ShellCanvasClass & canvas);
		// Each pass: over the page, or over the window whose transform is given.
		void Pass(void);
		void Pass_Modal(float scale, float offx, float offy);
		bool Turning(int key) const;
		// The page must be drawn again: a logo came to rest, its sheet was still being read, or the page has moved in.
		bool Page_Due(double now) const;
	private:
		struct LogoType {int Key; int Kind; float X, Y, Size; int Alpha;};
		struct CoverType {float X, Y, W, H; int Count;};
		struct TurnType {int Key; double Start; double Stop;};	// Stop < 0: still pointed at or selected
		void Collect(float scale, float offx, float offy, std::vector<HoloDrawType> & out);
		std::vector<LogoType> Logos;
		std::vector<CoverType> Covers;
		std::vector<TurnType> Turns;
		double Drawn = -10.0;
		bool Drawing = false;
		bool Moving = false;
		bool Baked = false;
		bool Settled = false;
		bool Waiting = false;
};
// A line whose digits each sit in a cell as wide as the widest digit (hud.cpp Digit_Cell), so a ticking number
// does not shift; tracking as Text. x is the left, middle or right by align. Returns its width.
float Holo_Number_Width(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float tracking);
float Holo_Number(ShellCanvasClass & canvas, float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
	ShellAlignType align = SHELL_ALIGN_LEFT, float tracking = 0.0f, int alpha = 255);
// A bordered chip (.vchips span, .chip, .hint): returns its width; right-aligned at x when right is set.
float Holo_Chip(ShellCanvasClass & canvas, float x, float y, char const * text, float size, float padx, float pady, unsigned ink,
	unsigned border, unsigned fill, int fillalpha, float tracking, bool right);
// Gemini's marks (holomark.h): the W3N mark in its olive brass with the chisel bevel, and the GDI
// falcon and Nod scorpion drawn in one ink. HOLO_MARK_W3N_NOD is the W3N mark in the Nod scheme's
// copper-orange metal (decision 27), same shape and bevel.
enum HoloMarkType {
	HOLO_MARK_W3N,
	HOLO_MARK_GDI,
	HOLO_MARK_NOD,
	HOLO_MARK_W3N_NOD,
	HOLO_MARK_CABAL,
};
// The W3N mark of a scheme.
inline HoloMarkType Holo_W3N_Mark(bool nod) {return(nod ? HOLO_MARK_W3N_NOD : HOLO_MARK_W3N);}
// Width in design units of a mark h design units high.
float Holo_Mark_Width(HoloMarkType mark, float h);
// Draws a mark with its top left at (x, y), h design units high, rasterised at the canvas's device size;
// rgb is the faction marks' ink. Returns the width drawn.
float Holo_Draw_Mark(ShellCanvasClass & canvas, HoloMarkType mark, float x, float y, float h, unsigned rgb = 0xFFFFFF, int alpha = 255);
void Holo_Draw_Epic_Region(ShellCanvasClass & canvas, float x, float y, float radius, int alpha = 255);

// A chip naming a side (decision 25): Gemini's faction mark in the chip's ink, left of the text, one
// text size high (Gemini's 10 px mark beside its 10 px chip text), as Holo_Chip otherwise.
float Holo_Side_Chip(ShellCanvasClass & canvas, float x, float y, bool nod, char const * text, float size, float padx, float pady, unsigned ink,
	unsigned border, unsigned fill, int fillalpha, float tracking, bool right);
// The space between a faction mark and the side's name at text size size (Gemini's 4 px at 10 px).
float Holo_Side_Mark_Gap(float size);

// The GPU pass exists and the player has not turned the holotable off.
bool Shell_Holo_Available(void);

// Where the holotable's side colours come from (brief 2.9, owner question 1). Only the first is
// in use; the others are one case each should the owner choose them.
enum ShellSchemeSourceType {
	SCHEME_FOLLOW_TOUR,		// the side of the profile's current tour
	SCHEME_GDI,
	SCHEME_NOD,
};

// The side the holotable wears: 0 GDI, 1 Nod. tourside is the profile's WDT.INI [Tour] Side
// (2 GDI, 3 or 5 Nod, 0 not chosen).
int Shell_Scheme_Side(int tourside);
// 3-state MenuStudio theme honoring Options.ShellTheme (0 Auto, 1 Unassigned, 2 GDI, 3 Nod).
ShellThemeMode Shell_Resolve_Theme(int tourside);
// In-match windows follow the local side in Auto, including direct launches without a front end.
ShellThemeMode Shell_Match_Theme(void);
// WDT locks the theme to the active tour faction when a side is chosen (2=GDI, 3/5=Nod).
ShellThemeMode Wdt_Locked_Theme(int tour_side, int fallback_option);

int const HOLO_TERRITORIES = WDT_TOUR_SLOTS;
static_assert(HOLO_TERRITORIES < GPUSHELL_STATE_TEXELS, "the state texture holds one texel per territory after texel 0");

// One tour territory as the globe shows it. Code is the state texture's owner code: 0 none,
// 1 GDI, 2 Nod, 3 contested leaning GDI, 4 contested leaning Nod (template.html:460).
struct HoloTerritoryType {
	bool Placed = false;
	double Lat = 0.0, Lon = 0.0;
	int Code = 0;
	std::string Tag;		// "NA 07"
	std::string Name;
	std::string Profile;
};

// A CSS transition of one value: a new target starts from wherever the value is now.
struct HoloTweenType {
	double From = 0.0;
	double To = 0.0;
	double Start = -100.0;
	double Length = 0.5;
	bool Out = false;		// cubic-bezier(.2,.7,.2,1); otherwise CSS ease

	double Value(double now) const;
	void Target(double to, double now, double length, bool out);
	void Snap(double to) {From = To = to; Start = -100.0;}
};

enum HoloViewMode {
	HOLO_VIEW_EARTH = 0,
	HOLO_VIEW_TOUR,
	HOLO_VIEW_RELAYS,
	HOLO_VIEW_CHIP,
	HOLO_VIEW_ARCHIVE,
	HOLO_VIEW_SKIRMISH,
	HOLO_VIEW_COUNT
};

struct HoloArchiveItemType {
	std::string File;
	std::string Title;
	std::string Kind;
	std::string Date;
	std::string Hex;
	SaveArtType Art;
	int Layer = -1;
	int Width = 0;
	int Height = 0;
};

namespace HoloArchive {
	// Hit targets stay at the landing positions while the pictures travel.
	enum { MAIN_CARD, NEXT_CARD, PREV_CARD };
	inline constexpr int VISIBLE = 3;
	inline constexpr HoloRectType Cards[VISIBLE] = {
		{1984, 726, 1340, 516},
		{2960, 1510, 406, 207},
		{1736, 350, 406, 207}
	};
	inline constexpr int Step[VISIBLE] = {0, 1, -1};

	inline int Index(int selected, int count, int card)
	{
		return((selected + count + Step[card]) % count);
	}

	inline int Hit(float x, float y, int count)
	{
		for (int card = 0; card < count && card < VISIBLE; ++card) {
			auto const & r = Cards[card];
			if (x >= r.X && x < r.X + r.W && y >= r.Y && y < r.Y + r.H) return(card);
		}
		return(-1);
	}

	struct Image {
		uint32_t const * Pixels = nullptr;
		int Width = 0;
		int Height = 0;
	};

	struct Focus {
		int Index = -1;
		SaveMediaType Media;
		bool ShowingMap = false;
		int Frame = -1;
		std::vector<std::string> Highlights;
		int UploadedFrame = -1;
		bool UploadedMap = false;

		// The enlarged view keeps the exact image shown when it was opened.
		Image Current(int index) const
		{
			if (index != Index) return {};
			if (ShowingMap) return {Media.Map.data(), Media.MapWidth, Media.MapHeight};
			if (Frame >= 0) return {Media.Frames[Frame].data(), Media.Width, Media.Height};
			return {};
		}
	};

	// Both the holotable and in-game dialog use the same carousel path.
	HoloRectType Position(HoloRectType const * slots, int card, int count, float offset, float & opacity);
	HoloRectType Crop(HoloRectType const & rect, int width, int height, double seconds);
	std::string Hex_Sample(std::vector<uint32_t> const & pixels);
}

struct HoloSkirmishPreviewType {
	std::string MapName;
	std::string OpponentText;
	std::vector<uint32_t> Thumb;
	int ThumbW = 0;
	int ThumbH = 0;
	std::vector<std::pair<float, float>> Starts;
	std::vector<unsigned> StartColors;
	std::vector<bool> ActiveStarts;
	bool LocalObserver = false;
	double DemoTime = -1.0;
};

struct HoloOrderCalloutType {
	bool Active = false;
	bool Nod = false;
	bool Tour = false;
	double Lat = 0.0;
	double Lon = 0.0;
	std::string Origin;
	std::string Operation;
	std::string Verb;
	HoloRectType Hit = {};
};

// What the HUD canvas (layer L4) draws this pass besides the dome's own furniture.
struct HoloHudType {
	bool ContactDown = false;
	bool Menu = true;		// main menu framing
	bool Nod = false;
	bool Neutral = false;
	int Spot = -1;			// the menu's spotlit front territory: hot reticle and callout
	int Selected = -1;		// the tour's selection: hot reticle

	// The tour's #tip at the cursor (design units): a territory under the mouse, -1 none.
	int Tip = -1;
	double TipX = 0.0, TipY = 0.0;
	std::string_view TipHead;
	std::string_view TipName;
	unsigned TipRgb = 0xF4F6F5;
	// MenuStudio campaign overlay on the globe.
	std::string CampaignStage;
	int CampaignTargetKey = -1;
	bool CampaignNod = false;
	bool HasTargetPin = false;
	double TargetLat = 0.0;
	double TargetLon = 0.0;
	bool CampaignShowAllTargets = false;
	int CampaignHoverKey = -1;
	struct CampaignArcType {
		double Lat0 = 0.0, Lon0 = 0.0, Lat1 = 0.0, Lon1 = 0.0;
		float Fraction = 1.0f;
		bool Active = false;
		bool Past = false;
	};
	struct CampaignMarkerType {
		double Lat = 0.0, Lon = 0.0;
		std::string Tag;
		std::string Name;
		float Appear = 1.0f;
		bool Active = false;
		bool Hover = false;
		bool Past = false;
		bool Origin = false;
	};
	std::vector<CampaignArcType> CampaignArcs;
	std::vector<CampaignMarkerType> CampaignMarkers;
	// Optional floating MenuStudio #order callout anchored to a target pin.
	HoloOrderCalloutType Order;
	HoloRectType * OutOrderHit = nullptr;
	bool HideOrbits = false;
	bool ShowRelayRegions = false;
	float HudOpacity = 1.0f;
};

// The globe's rasters and territory outlines, built off the main thread.
struct HoloGlobeDataType {
	bool Ok = false;
	std::vector<uint32_t> Base;
	std::vector<uint16_t> Ids;
	std::vector<uint32_t> Sat;
	int SatW = 0;
	int SatH = 0;
	bool Placed[HOLO_TERRITORIES] = {};
	double Lat[HOLO_TERRITORIES] = {};
	double Lon[HOLO_TERRITORIES] = {};
};

struct WDTTourType;
namespace HoloTour {struct LogEntryType;}

// Fills the globe's territories from a tour record: tags, names, profiles and the state codes,
// contested ones by their lean (holotour.h: battle log, then neighbours, then the tie rule).
void Holo_Load_Territories(WDTTourType const & tour, std::vector<HoloTour::LogEntryType> const & log, HoloTerritoryType * terr);

class HoloShellClass
{
	public:
		static HoloShellClass & Get(void);

		// Seconds of presentation time; frozen while a capture script holds it.
		double Now(void) const;
		// Seconds since the program started, matches and other screens included (the QUIT row's SESSION tile).
		static double Session(void);
		// Advances the clock for this pass and returns the step, at most 0.1 s (the preview's dt).
		double Tick(double media_time = -1.0);
		// Test only (HoloShot): holds the clock at t; each Tick then steps exactly 1/60 s.
		void Freeze(double t);
		// Test only (HoloShot): the pointer a frozen clock leans the lattice towards (-1..1 over the frame);
		// Freeze starts the lattice's eased mouse at the centre and lets it ease towards this one.
		void Shot_Pointer(double x, double y) {ShotPointerX = x; ShotPointerY = y;}

		// The full-frame alpha canvas a screen draws its static layer into, cleared, with its transform set.
		ShellCanvasClass & Begin_Page(int width, int height, float scale, float offx, float offy);
		// Sends the page drawn since Begin_Page; it fades in over seconds (0: at once) over the one before.
		void Commit_Page(double seconds);
		// Every screen draws into the same page. Claim_Page marks the one just committed as owner's; the next Begin_Page
		// clears the mark, so a screen that comes back finds out that another drew over its page.
		void Claim_Page(void const * owner) {PageOwner = owner;}
		// True when the front page is still owner's and can be partially updated without clearing or crossfading.
		bool Can_Reuse_Page(int width, int height, void const * owner) const;
		ShellCanvasClass & Reuse_Page(int width, int height, float scale, float offx, float offy);
		void Commit_Page_Rects(HoloRectType const * rects, int count);

		// True once after the GPU lost its textures (or before the first page): every layer must be sent again.
		bool Layers_Lost(void);

		// A small layer (a clock, a chip) redrawn alone when its text changes: draw into the returned canvas
		// in design units inside rect, then Commit_Sprite; Add_Sprite places it in this pass's frame.
		ShellCanvasClass & Begin_Sprite(int slot, HoloRectType const & rect);
		void Commit_Sprite(int slot);
		void Add_Sprite(int slot, float opacity = 1.0f, float dy = 0.0f);
		bool Has_Sprite(int slot) const;
		// Where a sprite was drawn (design units), for a caller that places it itself; Drop_Sprite forgets one.
		HoloRectType Sprite_Rect(int slot) const {return(slot >= 0 && slot < HOLO_SPRITE_COUNT ? SpriteRect[slot] : HoloRectType());}
		void Drop_Sprite(int slot) {if (slot >= 0 && slot < HOLO_SPRITE_COUNT) SpriteValid[slot] = false;}
		// Device pixels per design unit in this pass's frame.
		float Frame_Scale(void) const {return(Frame.Scale > 0.0f ? Frame.Scale : 1.0f);}
		float Frame_X(void) const {return(Frame.OffX);}
		float Frame_Y(void) const {return(Frame.OffY);}
		void Add_Device_Draw(HoloDrawType draw);	// its rectangle in device pixels

		// Starts this pass's frame: backdrop, transform, time. The screen then adds its dome and draws.
		HoloFrameType & Begin_Frame(float scale, float offx, float offy);
		// The whole screen in design units: the page, and on a screen of another shape the bands beside it.
		HoloRectType Screen_Rect(void) const;
		void Add_Page(void);
		void Add_Draw(HoloDrawType const & draw);
		void Add_Fill(float x, float y, float w, float h, uint32_t argb, float opacity = 1.0f);
		void Add_Radial(float cx, float cy, float rx, float ry, uint32_t rgb, int alpha_center, int alpha_mid, float mid_stop, int alpha_edge, float opacity = 1.0f);
		// Hands the frame to the GPU and presents it.
		void Present(void);

		// Forgets every GPU layer and canvas (leaving the menus for a game, or shutting down).
		void Release(void);
		// A 16-bit screen takes over from the holotable (brief 2.10): the last frame is read back into
		// HiddenSurface, where the next screen takes its backdrop from, and fades out over that screen.
		void Hand_Over(void);

		// The modal layer (L10, brief item 11). The screen under the holotable registers its pass
		// (which ends in Present) while it runs; a dialog opened over it then draws into its own
		// canvas, sends it with Set_Modal and runs that pass, so the holotable keeps moving under it.
		void Set_Under(void (*pass)(void *), void * context) {UnderPass = pass; UnderContext = context;}
		void Get_Under(void (*&pass)(void *), void *& context) const {pass = UnderPass; context = UnderContext;}
		bool Can_Modal(void) const;
		void Set_Modal(bool on) {Modal = on; if (!on) ModalLogos.clear();}
		// The window's logos, drawn over it; their rectangles are in device pixels.
		void Set_Modal_Logos(std::vector<HoloDrawType> const & logos) {ModalLogos = logos;}
		void Set_Modal_Panels(HoloAnim::Panels const & parts, unsigned fill) {ModalParts = parts; ModalFill = fill;}
		void Run_Under(void);

		// The globe. Start_Globe builds the rasters on a worker thread the first time; until they
		// arrive the dome shows its deck and ocean. Territories are set by the screen (owners, names).
		void Start_Globe(void);
		void Wait_Globe_Briefly(int max_ms);
		bool Globe_Ready(void) const {return(GlobeReady);}
		HoloTerritoryType * Territories(void) {return(Terr);}
		HoloTerritoryType const & Territory(int slot) const {return(Terr[slot]);}
		void Set_Highlight(int selected, int hot);
		// Eases the dome towards a layout (design units) and, in monochrome, drifts it (template.html:758-762).
		void Step_Globe(double dt, HoloDome::LayoutType const & target, bool mono, bool nod, bool hold_aim = false, bool neutral = false);
		ShellTip::MapLabels const & Hud_Labels() const {return HudLabels;}
		bool Globe_Settled() const;
		void Aim(double lat, double lon) {TLat = lat; TLon = lon;}
		// MenuStudio view crossfades (earth / tour / relays / chip / archive / skirmish).
		void Set_View_Mode(HoloViewMode mode);
		HoloViewMode View_Mode(void) const {return(ViewMode);}
		float View_Weight(HoloViewMode mode) const {return((float)ViewWeight[mode]);}
		void Step_Relays(int delta);
		// Draws the MenuStudio silicon die board (cached static layer) and animated overlay.
		void Fill_Chip(double dt, bool nod, bool dim_for_reader, float opacity = 1.0f);
		void Fill_Chip_Theme(double dt, ShellThemeMode theme, bool dim_for_reader, float opacity = 1.0f);
		// Shared MenuStudio dimmed backdrop for subpages (Earth, Relays, Chip).
		void Fill_Studio_Backdrop(double dt, HoloViewMode mode, ShellThemeMode theme, float dim = 0.50f);
		// MenuStudio archive (Saves) & skirmish viewfinder row previews.
		void Draw_Archive_View(std::vector<HoloArchiveItemType> const & items, int active_index, int hover, ShellThemeMode theme,
			float opacity, HoloAnim::ArchiveTurn const & turn, HoloArchive::Focus * focus = nullptr);
		void Draw_Skirmish_Preview(HoloSkirmishPreviewType const & preview, ShellThemeMode theme, float opacity = 1.0f);
		void Draw_Skirmish_Scrim(float opacity);
		// Animated 3D metallic flame title wordmark (falls back to static TITLE_CAST.PNG or false if missing).
		bool Add_Title_Wordmark(float x, float y, float w, bool animated);
		// Field-worn 3D spinning faction medallion (FieldHUD spec: 120 frames, 30 fps, opposite spin).
		bool Add_Spinning_Emblem(int slot, bool nod, float x, float y, float size, bool animate = false, float opacity = 1.0f);
		// A logo (HoloSpinType) after so many seconds of turning, for the caller to place.
		bool Spin_Draw(int kind, double seconds, HoloDrawType & draw);
		void Put_Logos_On_Page(void);	// for the copy of a page that moves out
		// The mouse in design units: the lattice leans towards it (Gemini's bgMouse; ignored while frozen).
		void Set_Pointer(double x, double y);
		// A drag on the globe (design units; template.html:726): longitude follows x, latitude y, at once.
		void Rotate(double dx, double dy);
		// The territory under a design point: -2 off the globe or the clip, -1 no territory, else its slot.
		int Pick(double x, double y) const;
		// The backdrop colours of a scheme into this pass's frame.
		void Set_Scheme(HoloPaletteType const & pal, bool nod);
		void Set_Scheme_Theme(ShellThemeMode theme);
		// The scheme last set: the main menu's (decision 17), which the flat pages drawn on the holotable wear.
		bool Scheme_Nod(void) const {return(SchemeNod);}
		ShellThemeMode Scheme_Theme(void) const {return(SchemeTheme);}
		// Keep the profile's Auto choice even while an explicit scheme is selected.
		void Set_Tour_Side(int side) {TourSide = side;}
		int Tour_Side(void) const {return(TourSide);}
		// The lattice backdrop alone (a flat page on the holotable): page colour, drift, streaks, pulses; no dome.
		// dt: the pass's step, which eases the lattice's lean towards the mouse as the dome's passes do.
		void Fill_Backdrop(double dt);
		// Snapshot the outgoing frame before its textures are reused by the next screen.
		HoloLayoutType & Navigation_Layout(void) {return Frame.Layout;}
		void Set_Navigation_Origin(float x, float y, float w, float h) {PendingOrigin = {x, y, w, h};}
		HoloRectType Take_Cover(HoloAnim::Navigation motion = HoloAnim::Navigation::Forward,
			HoloAnim::Panel destination = {}, float dim = 0.0f);
		void Start_Cover(void);
		bool Cover_Active(void) const;
		// The page itself moves; under a window that opens or closes it stands.
		bool Page_Moving(void) const {return(Cover_Active() && CoverMotion != HoloAnim::Navigation::OpenDialog && CoverMotion != HoloAnim::Navigation::CloseDialog);}
		bool Changing_Tab(void) const {return HoloAnim::Direction(CoverMotion) != 0;}
		HoloDome::DomeType const & Dome(void) const {return(Globe);}
		HoloDome::RectType const & Clip(void) const {return(GlobeClip);}
		double Mono(void) const {return(MonoMix);}
		// The globe in one colour at once, for a page that shows no territories.
		void Snap_Mono(void) {MonoMix = 1.0;}
		// Puts the backdrop, ground, dome, corona and pulses into this pass's frame; beam = slot or -1.
		void Fill_Globe(int beam, float dim = 1.0f, bool map_nod = false, bool map_neutral = false, bool use_map_theme = false, bool territories = true);
		// Draws the dome's HUD (layer L4) for this pass and adds it to the frame.
		void Draw_Hud(HoloHudType const & hud);

	private:
		HoloShellClass(void);
		~HoloShellClass(void);
		void Fill_Lattice(bool globe);

		long long Origin;
		long long Frequency;
		double Last;
		double Clock;
		bool Frozen;
		double ShotPointerX = 0.0;
		double ShotPointerY = 0.0;

		ShellCanvasClass Page;
		int PageFront;			// HOLO_PAGE_A or HOLO_PAGE_B: the newest page
		void const * PageOwner = nullptr;	// the screen whose page this is (Claim_Page); compared, never followed
		bool PageValid[2];
		double PageStart;
		double PageLength;
		unsigned Generation;

		ShellCanvasClass Sprite;
		HoloRectType SpriteRect[HOLO_SPRITE_COUNT];
		bool SpriteValid[HOLO_SPRITE_COUNT];

		HoloFrameType Frame;
		double EntryStart;
		bool HandedOver = false;
		bool SchemeNod = false;
		ShellThemeMode SchemeTheme = SHELL_THEME_UNASSIGNED;
		int TourSide = 0;
		HoloAnim::Navigation CoverMotion = HoloAnim::Navigation::Forward;
		HoloRectType PendingOrigin;
		HoloRectType CoverOrigin;
		HoloLayoutType CoverLayout;
		HoloAnim::Panel CoverDestination;
		float CoverDim = 0.0f;
		bool CoverTaken = false;
		float CoverFrom = 0.0f;
		double CoverStart = -10.0;
		void (*UnderPass)(void *);
		void * UnderContext;
		bool InUnder;
		bool Modal;
		HoloAnim::Panels ModalParts;
		unsigned ModalFill = 0;

		std::future<HoloGlobeDataType *> GlobeJob;
		bool GlobeStarted;
		bool GlobeReady;
		unsigned GlobeGeneration;
		std::vector<uint16_t> Ids;
		HoloTerritoryType Terr[HOLO_TERRITORIES];
		uint8_t State[GPUSHELL_STATE_TEXELS * 4];
		int Selected;
		int Hot;
		HoloDome::DomeType Globe;
		HoloDome::RectType GlobeClip;
		HoloDome::RectType GlobeHit = {};
		bool GlobeGround = true;
		bool GlobePlaced;
		double TLat;
		double TLon;
		double TargetR = 1400.0;
		double MonoMix;
		double NodMix;
		double NeutralMix = 0.0;
		float Corona[HoloDome::CORONA_NEEDLES];
		double CoronaTime;
		HoloDome::PulseGenType PulseGen;
		double PointerX;		// the mouse, -1..1 over the frame (Gemini's bgMouse.tx/ty)
		double PointerY;
		double LatticeMouseX;	// eased towards the pointer (bgMouse.x/y)
		double LatticeMouseY;
		double Yaw;				// the globe's yaw as Gemini's curRotY, unwrapped (radians)
		double YawLon;			// the longitude Yaw was last taken from
		bool YawSet;
		std::vector<HoloDome::PulseType> Pulses;
		HoloDome::StreakTrackType Streaks[HoloDome::LATTICE_STREAKS];
		ShellCanvasClass Hud;
		struct GlobeLabel {
			std::string Name;
			unsigned Ink;
			bool Orbit;
			bool operator==(GlobeLabel const &) const = default;
		};
		std::vector<GlobeLabel> GlobeLabels;
		std::vector<HoloDrawType> GlobeLabelDraws;
		float GlobeLabelScale = 0.0f;
		std::string CampaignStageName;
		unsigned CampaignStageGen = 0;
		float CampaignBox[4] = {};
		std::vector<int> CampaignTargetKeys;
		struct CampaignCardSpec {
			std::string Tag;
			std::string Name;
			unsigned Ink = 0;
			unsigned Bar = 0;
			unsigned Bg = 0;
			unsigned Accent = 0;
			unsigned Hair = 0;
			int BgAlpha = 220;
			float Width = 0.0f;
			float Height = 0.0f;
			bool Expanded = false;
			bool Hover = false;
			bool operator==(CampaignCardSpec const &) const = default;
		};
		std::vector<CampaignCardSpec> CampaignCards;
		std::vector<HoloDrawType> CampaignCardDraws;
		float CampaignCardScale = 0.0f;
		unsigned CampaignCardGen = 0;
		bool Ensure_Campaign_Stage_Gpu(std::string const & stage_name);
		// Slots 8-14 are menu tiles/cards, 15-16 emblems, 17-23 marquees.
		static constexpr int TOUR_TIP_SLOT = 7;
		ShellTip::MapLabels HudLabels;
		int TipRegion = -1;
		bool TipIsLine = false;		// The name on one line at the foot of the globe, with no room beside the mouse.
		bool Front_Under(ShellTip::Box const & box, int except) const;
		unsigned TipColor = 0;
		std::string TipHeading, TipTitle;
		std::string OrderLabelKey;
		std::string HudLastInteractKey;
		std::string HudLastPoseKey;
		HoloRectType HudLastArea = {};
		HoloRectType HudLastOrderHit = {};
		unsigned HudLastGen = 0;
		bool HudLastScrimActive = false;
		bool HudLastScrimTour = false;
		float HudLastScrimCX = 0.0f;
		float HudLastScrimCY = 0.0f;
		float HudLastScrimRX = 0.0f;
		float HudLastScrimRY = 0.0f;
		// MenuStudio view crossfade state.
		HoloViewMode ViewMode = HOLO_VIEW_EARTH;
		double ViewSince = -10.0;
		double ViewFrom[HOLO_VIEW_COUNT] = {1.0};
		double ViewWeight[HOLO_VIEW_COUNT] = {1.0};
		bool ViewFading = false;
		double RelayStart = 0.0;
		int RelayIndex = 0;
		bool RelayStepped = false;
		// MenuStudio silicon die cached board + animated elements.
		struct ChipLeadType { float AX, AY, BX, BY, Offset, Rate; bool Reverse; };
		struct ChipBankType { float X, Y, W, H, Delay; };
		std::vector<ChipLeadType> ChipLeads;
		std::vector<ChipBankType> ChipBanks;
		int ChipBoardTheme = -1;
		int ChipBoardW = 0;
		int ChipBoardH = 0;
		unsigned ChipBoardGen = 0;
		double ChipOverlayTime = -10.0;
		ShellCanvasClass ChipBoard;
		ShellCanvasClass ChipOverlay;
		ShellCanvasClass ArchiveCanvas;
		std::string ArchiveOverlayKey;
		float ArchiveOverlayScale = 0.0f;
		unsigned ArchiveOverlayGen = 0;
		float ArchiveTitleOverflow = 0.0f;
		double ArchiveTitleStart = 0.0;
		int ArchiveTitleStep = 0;
		ShellCanvasClass WordmarkCanvas;
		int WordmarkFrame = -999;
		unsigned WordmarkGen = 0;
		struct SpinCacheType { int Nod = -1; int Frame = -1; unsigned Gen = 0; };
		SpinCacheType SpinCache[HOLO_SPRITE_COUNT];
		unsigned SpinAtlasGen[SPIN_COUNT] = {};
		std::vector<HoloDrawType> ModalLogos;
		void Ensure_Chip_Board(ShellThemeMode theme);
};

// Shared 3D field-worn spinning faction medallion helpers (Shell\EMBLEM_{GDI,NOD}_SPIN.PNG, Shell\EVA_SPIN.PNG).
// Flat / unfocused callers pass animate=false for frame 0; live holotable passes call Add_Spinning_Emblem.
bool Shell_Has_Spin_Emblem(bool nod);
bool Shell_Has_Spin(int kind);
bool Shell_Spin_Pending(int kind);	// its sheet is still being read by the start-up worker
bool Shell_Get_Spin_Frame(bool nod, int frame, uint32_t const *& out_px, int & out_cell);
bool Shell_Draw_Spin(ShellCanvasClass & canvas, int kind, float x, float y, float size, int alpha = 255);	// facing front
bool Shell_Draw_Spin_Emblem(ShellCanvasClass & canvas, bool nod, float x, float y, float size, double clock_sec = 0.0, bool animate = false, int alpha = 255);

void Shell_Holo_Release(void);
// Called by every 16-bit shell screen as it opens, and by the menu as it returns; nothing when the
// holotable was not the last thing presented.
void Shell_Holo_Hand_Over(void);

// Test only: [Benchmark] HoloShot=<folder> in SUN.INI, read once. The menu then saves a still of each of its
// holotable states there and the game exits. HoloShotClock= is the clock each still is taken at (default 12 s).
char const * Holo_Shot_Folder(void);
double Holo_Shot_Clock(void);
// Test only: [Benchmark] HoloShotSet=previews records the option previews in a match (previewfilm.h).
bool Holo_Shot_Previews(void);
// Test only: [Benchmark] HoloShotSet=r3 shoots only round 3's stills (queue/w2/holoshell-2500-r3.md).
bool Holo_Shot_Round3(void);
// Test only: [Benchmark] HoloShotSet=r4 shoots only round 4's stills (queue/w2/holoshell-2500-r4.md).
bool Holo_Shot_Round4(void);
// Test only: [Benchmark] HoloShotSet=r5 shoots only round 5's stills (queue/w2/holoshell-2500-r5.md).
bool Holo_Shot_Round5(void);
// Test only: [Benchmark] HoloShotSet=r6 shoots only round 6's stills (queue/w2/holoshell-2500-r6.md): the focus mark.
bool Holo_Shot_Round6(void);
// Test only: [Benchmark] HoloShotSet=p1 shoots only the pilot pages' stills (queue/w2/holopages-2520.md).
bool Holo_Shot_Pages(void);
// Test only: [Benchmark] HoloShotSet=p2a: the backdrop under the interface (P1) and the online pages, part 2 group A
// (queue/w2/holopages-2520.md).
bool Holo_Shot_Pages_A(void);
bool Holo_Shot_Multiplayer(void);
bool Holo_Shot_Archive(void);
bool Holo_Shot_Logos(void);
// Test only: [Benchmark] HoloShotSet=p2b: the top bar (P5) and the campaign pages, part 2 group B
// (queue/w2/holopages-2520.md).
bool Holo_Shot_Pages_B(void);
// Test only: [Benchmark] HoloShotSet=p2c: the remaining pages, part 2 group C (queue/w2/holopages-2520.md).
bool Holo_Shot_Pages_C(void);
// Test only: [Benchmark] HoloShotSet=p2r: the part 2 review's checks (a window over a page opened from a page; the
// credits opened from the menu).
bool Holo_Shot_Pages_R(void);
// Test only: [Benchmark] HoloShotSet=ach: the achievement badges (queue/w2/achicons-2541.md): the achievements page in
// each scheme, on the holotable and flat, the menu's achievements preview, and the unlock notice.
bool Holo_Shot_Ach_Badges(void);
// Test only: [Benchmark] HoloShotSet=hdr: the main menu with each row focused, 4 s of the focus stepping through the
// rows, and the HDR output row stepped to Off and back to Auto (queue/w2/wave-3000.md, hdrmenu-3002).
bool Holo_Shot_Hdr(void);
// Test only: [Benchmark] HoloShotSet=options (queue/w2/wave-3600.md, options-3607): every page of Options on the
// holotable at the run's own size, then the options saved as leaving the screen saves them.
bool Holo_Shot_Options(void);
// Test only: [Benchmark] HoloShotSet=optprev, or hudtrial with a HudTrialTag that starts with optprev: the Options
// pages with their preview pictures, on the holotable or over the match.
bool Holo_Shot_Options_Preview(void);
// Test only: [Benchmark] HoloShotSet=unbox (queue/w2/wave-3600.md, unbox-3608): Options, Skirmish and the campaign page
// with their hovered, open and claimed states.
bool Holo_Shot_Open(void);
bool Holo_Shot_Back(void);
// Test only: [Benchmark] HoloShotSet=p2cmatch: the match hand-over from Skirmish (part 2 group C): the menu opens the
// skirmish setup on the holotable, START is clicked through Step, and Holo_Shot_Match_Tick (each pass of the game's
// main loop) takes the first game frame and the 60th, then ends the run.
bool Holo_Shot_Match(void);
bool Holo_Shot_Live_Play(void);
void Holo_Shot_Match_Tick(void);
// Test only: [Benchmark] HoloShotSet=s3001 (queue/w2/wave-3000.md, shellstyle-3001) in a -SPAWN campaign run: the briefing
// (while loading and when ready) and the operations map take stills of themselves and go on by themselves, and
// Holo_Shot_Briefing_Tick (each pass of the game's main loop) takes the first game frame, wins the first mission at pass
// 90 without its debrief, and ends the run 60 passes into the second.
bool Holo_Shot_Briefing(void);
void Holo_Shot_Briefing_Tick(void);
// Test only: HoloShotSet=s3001w (1) or s3001l (2) runs the s3001 set, but mission one (campaign or skirmish) is won or
// lost at pass 90 with its score card shown: the debrief or score card takes stills of itself and goes on (a campaign
// debrief to the map or to the mission played again, which ends the run 60 passes in; a score card ends the run when
// it closes). 0 for any other set.
int Holo_Shot_Score(void);
// Test only: [Benchmark] HoloShotSet=s3001g captures the main menu globe (monochrome and WDT row) and the tour globe
// in both GDI and Nod schemes.
bool Holo_Shot_Globe(void);
// Test only: [Benchmark] HoloShotSet=w3300 captures the main menu's WDT row and the tour at global scale: the opening
// view, every theatre on its card, a contested territory of the last theatre in both schemes and the side choice,
// with the dome's hit-test of every theatre and pass times in the log.
bool Holo_Shot_World(void);
// Test only: [Benchmark] HoloShotSet=w3300b: one tour battle started as the player would: the menu opens the tour, the
// first contested territory of the last theatre is deployed (WdtScreenClass::Shot_Deploy), and
// Holo_Shot_World_Battle_Tick (each pass of the game's main loop, through Holo_Shot_Match_Tick) takes the first frame,
// the 75th and the 300th, logs the challenge's facts at the 300th and ends the run. The record must have its side chosen.
bool Holo_Shot_World_Battle(void);
void Holo_Shot_World_Battle_Tick(void);
// Test only: [Benchmark] HoloShotSet=studio captures the full MenuStudio/Globe shell across all themes & subpages.
bool Holo_Shot_Studio(void);
bool Holo_Shot_Hud_Trial(void);
// Test only (s3001): a still of a page as it stands, named <name>.png in the HoloShot folder; on the holotable through
// Holo_Shot_Still, flat as the 16-bit surface (<name>.bmp).
void Holo_Shot_Page_Still(ShellScreenClass & screen, bool holo, char const * name);
