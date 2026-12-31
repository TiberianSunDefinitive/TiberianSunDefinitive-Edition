/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable dome's geometry and presentation-only animation: the orthographic camera, globe
// projection and picking, the deck plane, the corona needle energies, the light pulses on the
// backdrop lattice and the readout numbers. Every formula follows the approved menu preview
// (menu-reconcile/mock-src/template.html); lengths are shell design units (preview CSS px x 2).
// Nothing here may reach the simulation: the pulse generator is its own xorshift.

#pragma once

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdint>
#include <cstdio>

namespace HoloDome {

double const PI = 3.14159265358979323846;
double const DEG = PI / 180.0;
// The dome's tilt (stage 2 pose `pose-r3`, R5 pose correction): TAU = acos(tan 28) = 57.879 deg, so the deck's
// ellipse ratio cos TAU equals the backdrop lattice's slope LATTICE_SLOPE (tan 28) and the deck lies in the
// lattice's plane: deck circles are circles of the lattice's floor, the deck's 45-deg lines run along the
// lattice's two families (menu-reconcile/stage2/src/js/20-globe.js P.TAU_R3). Was 54.7356 (asin(1/sqrt 3)).
double const TAU_DEG = 57.878972841838;
double const DOME_OFFSET_DEG = 42.0;    // latitude lift of the half dome, DOFF
double const SWEEP_RATE = 0.85;         // radians per second, FS sweep and data nodes
int const CORONA_NEEDLES = 180;

struct RectType {
	double X, Y, W, H;
};

struct LayoutType {
	double CX, CY, R;
	RectType Clip;				// the drawing is cut here
	RectType Hit = {};			// the globe takes clicks only here
	bool Ground = true;			// the #vpbg box behind the clip
};

struct DomeType {
	double CX = 0.0, CY = 0.0, R = 1.0;
	double Lat = 40.0, Lon = -98.0;
	bool Dome = true;
	double M[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // world to view, row-major as the preview's G.M
	double Apex[3] = {0.0, 0.0, 1.0};
};

struct PointType {
	double X, Y;
	bool Visible;
};


// The menu's planet (stage 2 proposal 3.1): centre on card 3's axis (1421.5 CSS), deck line on the W3N bar's top
// edge (772), limb top at the logo band's bottom (R 646). It is cut only by the screen, with no ground box, and
// takes clicks only right of the menu column (720-1920 CSS).
inline LayoutType Layout_Menu(void)
{
	LayoutType l;
	l.Clip = {0.0, 0.0, 3840.0, 2160.0};
	l.Hit = {1440.0, 0.0, 2400.0, 2160.0};
	l.Ground = false;
	l.CX = 2.0 * 1421.5;
	l.CY = 2.0 * 772.0;
	l.R = 2.0 * 646.0;
	return(l);
}


// MenuStudio/Globe enlarged hemisphere pose (renderer.js:3: X=1470, Y=597, R=700 CSS -> 2x design units).
inline LayoutType Layout_Studio(void)
{
	LayoutType l;
	l.Clip = {0.0, 0.0, 3840.0, 2160.0};
	l.Hit = {1440.0, 0.0, 2400.0, 2160.0};
	l.Ground = false;
	l.CX = 2.0 * 1470.0;
	l.CY = 2.0 * 597.0;
	l.R = 2.0 * 700.0;
	return(l);
}


// Which way the menu's call-out box of the given width leaves its reticle: 1 right, -1 left where it would cross the
// page's right edge (1840 CSS).
inline double Callout_Side(double x, double width)
{
	return(x + 2.0 * (70.0 + 22.0) + width > 2.0 * 1840.0 ? -1.0 : 1.0);
}


// A map in a frame left of a sidebar; zoom 1.0-2.4 lifts the centre towards the deck view.
inline LayoutType Layout_Framed(double zoom, double cx, RectType const & clip)
{
	LayoutType l;
	l.Clip = clip;
	double r = 440.0 * zoom;
	double w = std::min(1.0, (zoom - 1.0) / 0.4);
	l.CX = cx;
	l.R = 2.0 * r;
	l.CY = 2.0 * (622.0 * (1.0 - w) + (555.0 + r * std::sin((TAU_DEG - DOME_OFFSET_DEG) * DEG)) * w);
	l.Hit = l.Clip;
	return(l);
}


// The tour: the frame has its lists' height, and the planet stands in the middle of what the theatre list (to 592)
// leaves of it.
inline LayoutType Layout_Tour(double zoom)
{
	return(Layout_Framed(zoom, 1638.0, {160.0, 340.0, 2524.0, 1560.0}));
}


// The campaign's operations map: the frame runs from its list's top to the footer band.
inline LayoutType Layout_Operations(double zoom)
{
	return(Layout_Framed(zoom, 1400.0, {160.0, 340.0, 2524.0, 1576.0}));
}


inline void Orient(DomeType & d)
{
	double th = ((d.Dome ? std::min(88.0, d.Lat + DOME_OFFSET_DEG) : d.Lat) - TAU_DEG) * DEG;
	double l = d.Lon * DEG;
	double c0 = std::cos(l), s0 = std::sin(l), ct = std::cos(th), st = std::sin(th);
	double m[9] = {c0, 0.0, -s0, -st * s0, ct, -st * c0, ct * s0, st, ct * c0};
	std::copy(m, m + 9, d.M);
	d.Apex[0] = 0.0;
	d.Apex[1] = std::sin(TAU_DEG * DEG);
	d.Apex[2] = std::cos(TAU_DEG * DEG);
}


inline void View_Vector(DomeType const & d, double lat, double lon, double v[3])
{
	double f = lat * DEG, l = lon * DEG, cf = std::cos(f);
	double x = cf * std::sin(l), y = std::sin(f), z = cf * std::cos(l);
	double const * M = d.M;
	v[0] = M[0] * x + M[1] * y + M[2] * z;
	v[1] = M[3] * x + M[4] * y + M[5] * z;
	v[2] = M[6] * x + M[7] * y + M[8] * z;
}


inline PointType Project(DomeType const & d, double lat, double lon)
{
	double v[3];
	View_Vector(d, lat, lon, v);
	PointType p;
	p.X = d.CX + d.R * v[0];
	p.Y = d.CY - d.R * v[1];
	p.Visible = v[2] > 0.16 && (!d.Dome || v[1] * d.Apex[1] + v[2] * d.Apex[2] > 0.01);
	return(p);
}


// The view-space point of the globe under a screen point, if the globe (or its upper half) is there.
inline bool On_Globe(DomeType const & d, double sx, double sy, double v[3])
{
	double qx = (sx - d.CX) / d.R, qy = -(sy - d.CY) / d.R, r2 = qx * qx + qy * qy;
	if (r2 >= 1.0) return(false);
	double z = std::sqrt(1.0 - r2);
	if (d.Dome && qy * d.Apex[1] + z * d.Apex[2] < 0.0) return(false);
	v[0] = qx;
	v[1] = qy;
	v[2] = z;
	return(true);
}


inline bool Unproject_LatLon(DomeType const & d, double sx, double sy, double & lat, double & lon)
{
	double v[3];
	if (!On_Globe(d, sx, sy, v)) return(false);
	double const * M = d.M;
	double x = M[0] * v[0] + M[3] * v[1] + M[6] * v[2];
	double y = M[1] * v[0] + M[4] * v[1] + M[7] * v[2];
	double z = M[2] * v[0] + M[5] * v[1] + M[8] * v[2];
	lat = std::asin(std::clamp(y, -1.0, 1.0)) / DEG;
	lon = std::atan2(x, z) / DEG;
	return(true);
}


// -2 off the globe or outside the hit area (the layout's Hit), -1 on the globe with no territory, else the territory slot.
inline int Pick(DomeType const & d, RectType const & hit, double sx, double sy, uint16_t const * ids, int width, int height)
{
	if (sx < hit.X || sy < hit.Y || sx > hit.X + hit.W || sy > hit.Y + hit.H) return(-2);
	double lat, lon;
	if (!Unproject_LatLon(d, sx, sy, lat, lon)) return(-2);
	if (ids == nullptr || width <= 0 || height <= 0) return(-1);
	int u = std::min(width - 1, (int)std::floor((lon / 360.0 + 0.5) * width));
	int w = std::min(height - 1, (int)std::floor((lat / 180.0 + 0.5) * height));
	u = std::max(u, 0);
	w = std::max(w, 0);
	return((int)ids[(size_t)w * width + u] - 1);
}


// Deck-plane bearing of the beam that points at a place on the globe (drawGL's uAz).
inline double Beam_Azimuth(DomeType const & d, double lat, double lon)
{
	double v[3];
	View_Vector(d, lat, lon, v);
	return(std::atan2(v[0], -v[1] * d.Apex[2] + v[2] * d.Apex[1]));
}


// A point in world space (deck at y = 0) on screen, and whether the dome hides it (drawOverlay's W).
inline PointType Deck_Point(DomeType const & d, double x, double y, double z)
{
	double const * A = d.Apex;
	double qy = A[1] * y - A[2] * z, r2 = x * x + qy * qy, zs = r2 < 1.0 ? std::sqrt(1.0 - r2) : 0.0;
	PointType p;
	p.X = d.CX + d.R * x;
	p.Y = d.CY - d.R * qy;
	p.Visible = !(r2 < 1.0 && qy * A[1] + zs * A[2] >= 0.0 && A[2] * y + A[1] * z < zs);
	return(p);
}


inline double Sweep_Angle(double t)
{
	return(t * SWEEP_RATE);
}


// One step of the corona needle energies towards their targets (drawOverlay, Gemini 3947-3984).
inline void Corona_Step(float energy[CORONA_NEEDLES], double t, double dt, double azimuth)
{
	double rate = std::min(1.0, dt * 8.0);
	for (int i = 0; i < CORONA_NEEDLES; i++) {
		double ang = (double)i / CORONA_NEEDLES * 2.0 * PI;
		double da = std::fabs(std::atan2(std::sin(ang - azimuth), std::cos(ang - azimuth)));
		double te = 0.16 + 0.12 * std::sin(t * 2.8 + i * 0.37) + 0.08 * std::cos(t * 5.1 - i * 0.71);
		if (da < 0.34) te += (1.0 - da / 0.34) * 0.78;
		if (i % 15 == 0) te += 0.16;
		energy[i] += (float)((std::max(0.06, std::min(1.0, te)) - energy[i]) * rate);
	}
}


inline double Srgb_To_Linear(unsigned channel)
{
	double v = channel / 255.0;
	return(v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4));
}


// three.js r160 ACES filmic at exposure 1.04, then sRGB encode, as the preview's ACES(); 0xRRGGBB.
inline unsigned Aces_Srgb(double r, double g, double b)
{
	double k = 1.04 / 0.6;
	r *= k;
	g *= k;
	b *= k;
	double v[3] = {
		0.59719 * r + 0.35458 * g + 0.04823 * b,
		0.076 * r + 0.90834 * g + 0.01566 * b,
		0.0284 * r + 0.13383 * g + 0.83777 * b,
	};
	for (double & x : v) {
		x = (x * (x + 0.0245786) - 0.000090537) / (x * (0.983729 * x + 0.432951) + 0.238081);
	}
	double o[3] = {
		1.60475 * v[0] - 0.53108 * v[1] - 0.07367 * v[2],
		-0.10208 * v[0] + 1.10813 * v[1] - 0.00605 * v[2],
		-0.00327 * v[0] - 0.07276 * v[1] + 1.07602 * v[2],
	};
	unsigned out = 0;
	for (double x : o) {
		x = std::min(1.0, std::max(0.0, x));
		double e = x <= 0.0031308 ? 12.92 * x : 1.055 * std::pow(x, 1.0 / 2.4) - 0.055;
		out = (out << 8) | (unsigned)(e * 255.0);
	}
	return(out);
}


inline unsigned Aces_Srgb_Hex(unsigned rgb)
{
	return(Aces_Srgb(Srgb_To_Linear((rgb >> 16) & 0xFF), Srgb_To_Linear((rgb >> 8) & 0xFF), Srgb_To_Linear(rgb & 0xFF)));
}


// The Nod scheme of an 8-bit colour, as the preview's kc(): (g, r * .42, r * .38).
inline unsigned Nod_Derive(unsigned rgb)
{
	unsigned r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF;
	return((g << 16) | ((unsigned)(r * 0.42) << 8) | (unsigned)(r * 0.38));
}


// Decision 26: the Nod scheme's highlights in CABAL's orange. As Nod_Derive keys the red on a
// colour's green, these key an orange on it: HOT_ORANGE #FFB238 (the bright, hot and active
// things), LINE_ORANGE #E8501E (the dome's lines). Sampled from menu-reconcile/nod-refs: the
// cockpit light strips of ref2 (median #FE6829, 90th percentile #FFA65D), the coastlines of ref3
// (hue 7-10 degrees, #892818 at the 90th percentile of brightness).
unsigned const HOT_ORANGE = 0xFFB238;
unsigned const LINE_ORANGE = 0xE8501E;

inline unsigned Orange_Derive(unsigned rgb, unsigned orange)
{
	unsigned const g = (rgb >> 8) & 0xFF;
	unsigned const og = (orange >> 8) & 0xFF, ob = orange & 0xFF, orr = (orange >> 16) & 0xFF;
	return((g << 16) | ((g * og / orr) << 8) | (g * ob / orr));
}

inline unsigned Hot_Derive(unsigned rgb) {return(Orange_Derive(rgb, HOT_ORANGE));}


// GDI globe accent colours (picture 06): warm amber-orange highlights on orbit plane A and the
// relay satellites while orbit plane B, coastlines, bearings and nodal markers stay EVA teal.
unsigned const GDI_GLOBE_ORBIT = 0xD4882E;
unsigned const GDI_GLOBE_BAR = 0xFFB03A;
unsigned const GDI_GLOBE_SAT = 0xFFD88A;
unsigned const GDI_GLOBE_LABEL = 0xE8C27A;

inline unsigned Globe_Orbit_Rgb(int plane, bool nod, unsigned const teal_orbit[2])
{
	if (nod) return(Nod_Derive(teal_orbit[plane & 1]));
	return((plane & 1) == 0 ? GDI_GLOBE_ORBIT : teal_orbit[1]);
}

inline unsigned Globe_Plumb_Rgb(bool nod, unsigned teal_plumb)
{
	return(nod ? Nod_Derive(teal_plumb) : GDI_GLOBE_ORBIT);
}

inline unsigned Globe_Bar_Rgb(bool nod, unsigned raw_bar) {return(nod ? Hot_Derive(raw_bar) : GDI_GLOBE_BAR);}
inline unsigned Globe_Sat_Rgb(bool nod, unsigned raw_sat) {return(nod ? raw_sat : GDI_GLOBE_SAT);}
inline unsigned Globe_Label_Rgb(bool nod, unsigned raw_label) {return(nod ? raw_label : GDI_GLOBE_LABEL);}


// The preview's hsh(): a repeatable fraction for the readout numbers.
inline double Hash(double n)
{
	double x = std::sin(n * 127.1 + 3.7) * 43758.5453;
	return(x - std::floor(x));
}


// One line of the telemetry column: two bits, a dot and a hex byte, for row r at time t.
inline void Telemetry_Line(int row, double t, char out[12])
{
	uint64_t sr = (uint64_t)std::floor(t * 9.0);
	uint64_t seed = (((uint64_t)row + sr) * 2654435761ull) % 4294967296ull;
	unsigned b0 = (unsigned)((seed / 8) % 2), b1 = (unsigned)((seed / 128) % 2);
	std::snprintf(out, 12, "%u%u\xC2\xB7%02X", b0, b1, (unsigned)(seed % 256));
}


// Gemini's background lattice (gemini-exact-css.md section 2, Gemini lines 3803-3874; decision 20):
// two families of lines at +-28 degrees on the 1920 x 1080 css stage, pitchY = clamp(1080 * .068, 54, 108).
double const LATTICE_PITCH_Y = 73.44;
double const LATTICE_SLOPE = 0.53170943166147877;		// tan 28 deg; = cos TAU_DEG (the dome stands on the lattice)
inline double Lattice_Pitch_X(void) {return(LATTICE_PITCH_Y / LATTICE_SLOPE);}

// The lattice's travel in css px before wrapping: driftX = now * 18 + mouse x * 16 + globe yaw * 22,
// driftY = now * 9.5 + mouse y * 10 (mouse -1..1 over the window, yaw in radians as Gemini's curRotY).
inline void Lattice_Shift(double now, double mx, double my, double roty, double & sx, double & sy)
{
	sx = now * 18.0 + mx * 16.0 + roty * 22.0;
	sy = now * 9.5 + my * 10.0;
}

// A shift wrapped on the pitch as Gemini's ((v % pitch) + pitch) % pitch: the pattern it draws is the same.
inline void Lattice_Wrap(double sx, double sy, double & dx, double & dy)
{
	double const px = Lattice_Pitch_X();
	dx = std::fmod(std::fmod(sx, px) + px, px);
	dy = std::fmod(std::fmod(sy, LATTICE_PITCH_Y) + LATTICE_PITCH_Y, LATTICE_PITCH_Y);
}

// The drift Gemini draws with: the shift, wrapped.
inline void Lattice_Drift(double now, double mx, double my, double roty, double & dx, double & dy)
{
	double sx, sy;
	Lattice_Shift(now, mx, my, roty, sx, sy);
	Lattice_Wrap(sx, sy, dx, dy);
}

// Gemini's four travelling streaks (gemini-exact-css.md section 2, Gemini lines 3853-3874), each on a lattice line
// (decision 20, owner's word "align to the grid"). Streak s belongs to family A (+28 degrees, dir +1) when s is even,
// to family B otherwise; it runs along x with prog = ((t * (.11 + s * .025) + s * .27) % 1.24) - .12, idx = s * 5 - 8.
int const LATTICE_STREAKS = 4;
inline int Streak_Dir(int s) {return((s % 2) == 0 ? 1 : -1);}
inline double Streak_Phase(int s, double t) {return(t * (0.11 + s * 0.025) + s * 0.27);}
// Which run across the stage the streak is on: it changes while the streak is off the stage (prog -.12 / 1.12).
inline long long Streak_Pass(int s, double t) {return((long long)std::floor(Streak_Phase(s, t) / 1.24));}
// Where a family's lines cross x = 0, less the i * pitchY: sy - sx tan 28 for A, sy + sx tan 28 for B (css).
inline double Streak_Line_Term(int dir, double sx, double sy) {return(sy - dir * sx * LATTICE_SLOPE);}
// Gemini's extra H * .65 for the family B streaks (702 css, 9.56 pitches: between two lines), snapped to the
// nearest line: 10 pitches, 734.4 css.
inline double Streak_Offset(int dir) {return(dir < 0 ? std::round(1080.0 * 0.65 / LATTICE_PITCH_Y) * LATTICE_PITCH_Y : 0.0);}

struct StreakTrackType {
	long long Pass = LLONG_MIN;	// the run the wrap below was taken for
	double Wrap = 0.0;			// whole pitches taken off the unwrapped line term for that run
};

// Where streak s crosses x = 0 at time t (css), for the lattice's unwrapped shift (sx, sy). At the start of each
// run the streak takes Gemini's place, idx * pitchY + the wrapped line term (+ the snapped offset), which is a
// drawn line; during the run it follows that line's own shift, unwrapped, so it moves with the line and does not
// jump a pitch when the drift wraps.
inline double Streak_Intercept(StreakTrackType & track, int s, double t, double sx, double sy)
{
	int const dir = Streak_Dir(s);
	double const term = Streak_Line_Term(dir, sx, sy);
	long long const pass = Streak_Pass(s, t);
	if (pass != track.Pass) {
		track.Pass = pass;
		double dx, dy;
		Lattice_Wrap(sx, sy, dx, dy);
		track.Wrap = std::round((term - Streak_Line_Term(dir, dx, dy)) / LATTICE_PITCH_Y) * LATTICE_PITCH_Y;
	}
	return((s * 5.0 - 8.0) * LATTICE_PITCH_Y + (term - track.Wrap) + Streak_Offset(dir));
}

// Gemini's globe yaw for a centred longitude (slewToLatLon: desiredY = -PI/2 - lon).
inline double Gemini_Yaw(double lon) {return(-PI * 0.5 - lon * DEG);}

// Pulses: short bright dashes running along the backdrop lattice (decision 10).
struct PulseType {
	double U[2], V[2];
	double OY;
	double P, S;
	double Speed, Length;
	double Birth, Life;
};

// The distance between two lattice lines of one family, measured across them, in design units.
inline double Pulse_Line_Step(void) {return(2.0 * LATTICE_PITCH_Y * std::cos(28.0 * DEG));}

class PulseGenType
{
	public:
		explicit PulseGenType(uint32_t seed = 1) : State(seed ? seed : 1) {}
		void Seed(uint32_t seed) {State = seed ? seed : 1;}

		double Next(void)
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return((State >> 8) / 16777216.0);
		}

		// template.html:489-490 in design units, on Gemini's lattice (decision 20): family A runs down-right at
		// 28 degrees (y - x tan 28 = i pitch), family B up-right (y + x tan 28 = i pitch), pitch 2 x 73.44.
		// sx, sy: the lattice's shift (design units, unwrapped) when the pulse is born; the pulse is placed
		// in the unshifted lattice and drawn shifted (Pulse_At + the shift), so it stays on its line.
		PulseType Spawn(double t, double sx = 0.0, double sy = 0.0)
		{
			PulseType q;
			int f = Next() < 0.5 ? 0 : 1;
			double const a = 28.0 * DEG;
			double const sgn = f ? -1.0 : 1.0;
			q.U[0] = -sgn * std::sin(a);
			q.U[1] = std::cos(a);
			q.V[0] = std::cos(a);
			q.V[1] = sgn * std::sin(a);
			q.OY = 0.0;
			double x = Next() * 3840.0 - sx, y = Next() * 2160.0 - sy;
			double const step = Pulse_Line_Step();
			q.P = std::round((x * q.U[0] + y * q.U[1]) / step) * step;
			q.S = x * q.V[0] + y * q.V[1];
			q.Speed = (Next() < 0.5 ? -1.0 : 1.0) * (220.0 + Next() * 340.0);
			q.Length = 120.0 + Next() * 180.0;
			q.Birth = t + Next() * 2.5;
			q.Life = 1.6 + Next() * 2.0;
			return(q);
		}

	private:
		uint32_t State;
};

// Head and tail of a live pulse, and its alpha (0 before birth); false once it has died.
inline bool Pulse_At(PulseType const & q, double t, double & hx, double & hy, double & tx, double & ty, double & alpha)
{
	double a = t - q.Birth;
	alpha = 0.0;
	if (a > q.Life) return(false);
	double s1 = q.S + q.Speed * std::max(a, 0.0);
	double s0 = s1 - (q.Speed < 0 ? -1.0 : 1.0) * q.Length;
	hx = q.U[0] * q.P + q.V[0] * s1;
	hy = q.OY + q.U[1] * q.P + q.V[1] * s1;
	tx = q.U[0] * q.P + q.V[0] * s0;
	ty = q.OY + q.U[1] * q.P + q.V[1] * s0;
	if (a >= 0.0) alpha = std::sin(PI * a / q.Life) * 0.5;
	return(true);
}

} // namespace HoloDome
