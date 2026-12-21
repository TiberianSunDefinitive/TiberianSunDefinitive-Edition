/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable's marks as Gemini drew them (menu-reconcile/mock-src/gemini_menu_nobloom.html):
// the W3N mark (<symbol id="logo-w3n">, olive-brass gradient under the "w3n-chisel-bevel"
// filter) and the faction marks (<symbol id="logo-gdi">, the falcon, and <symbol id="logo-nod">,
// the scorpion). The path data is Gemini's, verbatim. This header holds the parts that need no
// drawing library: the SVG path reader (absolute M L C Q A Z, the only commands the symbols use)
// and the bevel filter's arithmetic, done the way an SVG renderer does it at device pixels:
// feGaussianBlur, feSpecularLighting with a distant light, feComposite "in", feDropShadow and
// feMerge, in sRGB (color-interpolation-filters="sRGB"). shellholo.cpp rasterises the shapes.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace HoloMark {

// The W3N symbol: viewBox 0 0 276 92; the glyphs are drawn in translate(13,0) skewX(-9.5).
double const W3N_VIEW_W = 276.0;
double const W3N_VIEW_H = 92.0;
double const W3N_SKEW_DEG = -9.5;
double const W3N_SHIFT_X = 13.0;
// The midline split mask: two opaque bands, so 44.4 to 47.6 is cut out of the letters.
double const W3N_SPLIT_TOP = 44.4;
double const W3N_SPLIT_BOTTOM = 47.6;

inline char const * const W3N_PATHS[3] = {
	"M8,10 L31,10 L40,56 L55,10 L76,10 L91,56 L100,10 L123,10 L105,82 L80,82 L65.5,38 L51,82 L26,82 Z",
	"M123,26 C125,14 136,9 154,9 C174,9 185,17 185,29 C185,37 179,43 170,45.5 C181,48 187,55 187,64 C187,77 174,83 153,83 C133,83 121,76 119,62 L142,62 C143,67 147,69.5 153.5,69.5 C160,69.5 164,66.5 164,61.5 C164,56 159,53 147,53 L143,53 L143,39.5 L148,39.5 C158,39.5 162.5,36.8 162.5,31.5 C162.5,26.5 158.8,23.5 153,23.5 C147,23.5 143.5,26 142.5,30 Z",
	"M192,10 L215,10 L236,52 L236,10 L257,10 L257,82 L235,82 L213,39 L213,82 L192,82 Z",
};

// The back layer: fill and a 4.4 round-joined stroke in #111305; the face: the gradient and a 1.2
// stroke in #232207.
unsigned const W3N_BACK_RGB = 0x111305;
double const W3N_BACK_STROKE = 4.4;
unsigned const W3N_EDGE_RGB = 0x232207;
double const W3N_EDGE_STROKE = 1.2;

// linearGradient "w3n-olive-brass": top to bottom of each letter's own bounding box.
struct StopType {double Offset; unsigned Rgb;};
inline StopType const W3N_GRADIENT[7] = {
	{0.0, 0xEFE99C}, {0.14, 0xDCD67A}, {0.46, 0x8C8526}, {0.495, 0x333008}, {0.535, 0xE3DD86}, {0.78, 0x857F24}, {1.0, 0x46420E},
};
// The Nod scheme's copper-orange metal (decision 27, round 4): Gemini's stops with their HSL lightness and
// saturation kept and the hue moved to the round-3 Nod colours, the light stops (L >= .5) to the hot orange
// #FF8A2A (27 deg), the mid and dark ones to the line orange-red #E8501E (15 deg).
inline StopType const W3N_GRADIENT_NOD[7] = {
	{0.0, 0xEFC19C}, {0.14, 0xDCA67A}, {0.46, 0x8C3F26}, {0.495, 0x331308}, {0.535, 0xE3B086}, {0.78, 0x853C24}, {1.0, 0x461C0E},
};

// The highlight lines over the letters (in the skewed group, not masked).
struct LineType {double X1, Y1, X2, Y2, Width, Opacity; unsigned Rgb;};
inline LineType const W3N_LINES[8] = {
	{9, 11.2, 30, 11.2, 1.2, 0.85, 0xFFFAC4}, {56, 11.2, 75, 11.2, 1.2, 0.85, 0xFFFAC4}, {101, 11.2, 122, 11.2, 1.2, 0.85, 0xFFFAC4},
	{193, 11.2, 214, 11.2, 1.2, 0.85, 0xFFFAC4}, {237, 11.2, 256, 11.2, 1.2, 0.85, 0xFFFAC4},
	{17, 48.5, 113, 48.5, 1.15, 0.76, 0xFAF3AD}, {143, 48.5, 181, 48.5, 1.15, 0.76, 0xFAF3AD}, {193, 48.5, 256, 48.5, 1.15, 0.76, 0xFAF3AD},
};

// filter "w3n-chisel-bevel", in symbol units where a length is one.
struct BevelType {
	double BlurSigma = 1.25;
	double SurfaceScale = 3.0;
	double SpecularConstant = 0.95;
	double SpecularExponent = 24.0;
	unsigned LightRgb = 0xFFFAD0;
	double Azimuth = 232.0;
	double Elevation = 48.0;
	double ShadowDx = 1.2;
	double ShadowDy = 1.8;
	double ShadowSigma = 1.1;
	unsigned ShadowRgb = 0x040502;
	double ShadowOpacity = 0.88;
};

// The faction marks: viewBox 0 0 100 100, drawn in currentColor.
struct ShapeType {char const * D; bool EvenOdd;};
inline ShapeType const GDI_SHAPES[3] = {
	{"M50,2 A48,48 0 1,1 49.9,2 Z M56.5,16.8 A36.5,36.5 0 1,1 26.5,79.5 A38.5,38.5 0 0,1 56.5,16.8 Z", true},
	{"M23,28 L39,40 L48,64 L35,75 L16,60 Q14,42 23,28 Z", false},
	{"M31.8,7.6 L45.2,17.4 L42.2,23.2 L32.2,17.8 L40.6,25.8 L41.5,32.5 L33.8,27.2 L41.8,35.6 L43.6,44.8 L37.4,41.2 L44.4,47.2 L48.8,63.2 "
	 "L44.5,21.8 L60.8,50.8 L62.5,49.2 L57.6,40.2 L77.5,56.5 L81.8,60.8 L83.4,66.2 L81.2,69.2 L80.2,66.4 L78.6,66.4 L79.8,69.4 L77.4,67.5 L75.6,65.8 "
	 "L69.8,64.2 L64.8,65.2 L59.4,72.2 L65.4,76.2 L73.2,77.6 L80.8,84.4 L79.2,85.6 L72.2,80.2 L68.8,83.6 L74.6,88.4 L73.2,89.4 L65.0,84.2 L64.4,81.4 L53.6,76.8 "
	 "L34.4,91.4 L18.2,78.6 L34.8,74.8 L37.8,70.2 L48.8,63.2 Z", false},
};
// mask "gdi-falcon-cutouts": what the mask makes black, cut out of the falcon. Polygons, then
// stroked lines (points, width).
inline char const * const GDI_CUT_POLYGONS[3] = {
	"M21.5,32.5 L34.5,41.8 L36.2,54.2 L19.2,39.2 Z",
	"M17.8,42.8 L43.2,64.8 L47.6,62.0 L16.5,48.5 Z",
	"M16.8,56.5 L36.4,72.6 L34.4,75.4 L17.5,62.2 Z",
};
struct CutLineType {char const * D; double Width;};
inline CutLineType const GDI_CUT_LINES[4] = {
	{"M44.2,21.5 L39.8,27.8 L47.6,62.4 L37.5,69.5", 1.8},
	{"M23.5,81.8 L37.8,76.6", 1.6},
	{"M27.8,85.8 L39.2,79.2", 1.6},
	{"M32.2,89.4 L40.6,81.8", 1.6},
};
inline ShapeType const NOD_SHAPES[3] = {
	{"M36.2,9.5 L63.8,9.5 L98.8,68.5 L84.8,90.5 L15.2,90.5 L1.2,68.5 Z M40.0,16.4 L60.0,16.4 L90.6,68.2 L80.6,83.6 L19.4,83.6 L9.4,68.2 Z", true},
	{"M34.2,79.2 C34.5,73.2 41.8,69.0 49.4,70.2 C51.2,71.2 51.8,74.5 52.8,74.2 C53.6,67.5 58.2,61.8 62.6,60.4 C64.4,61.6 65.4,64.2 66.0,64.2 "
	 "C64.2,57.5 63.6,50.8 65.8,48.6 C68.6,48.8 70.6,48.2 71.2,46.8 C64.8,47.0 61.2,42.0 60.4,37.4 C62.8,36.2 64.2,33.6 63.8,31.8 "
	 "C61.8,35.6 54.4,37.8 49.0,33.8 C50.6,31.2 51.0,28.2 49.8,27.0 C48.2,32.6 43.2,36.2 39.8,36.6 C38.4,33.8 36.2,31.6 34.4,32.0 "
	 "C32.8,29.0 34.8,25.8 47.6,24.4 C53.4,22.8 58.6,24.8 62.2,30.2 C68.6,30.8 73.2,36.2 73.6,43.8 C77.2,49.4 77.2,57.6 73.4,63.2 "
	 "C73.4,70.8 68.2,77.4 59.8,80.2 C52.6,85.2 41.2,85.6 34.2,79.2 Z", false},
	{"M34.6,32.2 C28.8,33.2 27.6,40.8 28.4,48.6 C29.0,52.8 35.6,55.2 36.2,61.5 C38.4,56.4 37.6,49.8 33.8,44.0 C36.8,41.2 38.4,36.8 37.4,33.2 Z", false},
};

// MenuStudio geometric CABAL emblem (MenuStudio/Globe/menu.template.html:124, viewBox 0 0 100 87).
double const CABAL_VIEW_W = 100.0;
double const CABAL_VIEW_H = 87.0;
inline ShapeType const CABAL_SHAPES[1] = {
	{"M0,0 L40.7,0 L20.2,35.4 Z M59,0 L100,0 L79.3,35.4 Z M50,10.2 L66.7,19.8 L66.7,39 L50,48.5 L33.3,39 L33.3,19.8 Z M30,51.4 L70,51.4 L50,87 Z", false},
};

struct PointType {double X, Y;};
struct SubpathType {
	std::vector<PointType> Points;
	bool Closed = false;
};

namespace Detail {

inline void Skip(char const *& p)
{
	while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r') p++;
}

inline bool Number(char const *& p, double & out)
{
	Skip(p);
	char * end = nullptr;
	out = std::strtod(p, &end);
	if (end == p) return(false);
	p = end;
	return(true);
}

inline bool Flag(char const *& p, bool & out)
{
	Skip(p);
	if (*p != '0' && *p != '1') return(false);
	out = *p == '1';
	p++;
	return(true);
}

// SVG 1.1 F.6.5: an endpoint arc to points along it (the start point excluded).
inline void Arc(std::vector<PointType> & pts, PointType a, double rx, double ry, double rotdeg, bool large, bool sweep, PointType b, int steps)
{
	double const pi = 3.14159265358979323846;
	if (rx == 0.0 || ry == 0.0 || (a.X == b.X && a.Y == b.Y)) {
		pts.push_back(b);
		return;
	}
	rx = std::fabs(rx);
	ry = std::fabs(ry);
	double const phi = rotdeg * pi / 180.0;
	double const c = std::cos(phi), s = std::sin(phi);
	double const dx = (a.X - b.X) / 2.0, dy = (a.Y - b.Y) / 2.0;
	double const x1 = c * dx + s * dy, y1 = -s * dx + c * dy;
	double const lambda = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
	if (lambda > 1.0) {
		rx *= std::sqrt(lambda);
		ry *= std::sqrt(lambda);
	}
	double num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
	double den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
	double k = den > 0.0 ? std::sqrt(std::max(0.0, num / den)) : 0.0;
	if (large == sweep) k = -k;
	double const cx1 = k * rx * y1 / ry, cy1 = -k * ry * x1 / rx;
	double const cx = c * cx1 - s * cy1 + (a.X + b.X) / 2.0, cy = s * cx1 + c * cy1 + (a.Y + b.Y) / 2.0;
	auto angle = [](double ux, double uy, double vx, double vy) {
		double const dot = ux * vx + uy * vy;
		double const len = std::sqrt((ux * ux + uy * uy) * (vx * vx + vy * vy));
		double ang = std::acos(std::clamp(len > 0.0 ? dot / len : 1.0, -1.0, 1.0));
		if (ux * vy - uy * vx < 0.0) ang = -ang;
		return(ang);
	};
	double const t1 = angle(1.0, 0.0, (x1 - cx1) / rx, (y1 - cy1) / ry);
	double dt = angle((x1 - cx1) / rx, (y1 - cy1) / ry, (-x1 - cx1) / rx, (-y1 - cy1) / ry);
	if (!sweep && dt > 0.0) dt -= 2.0 * pi;
	if (sweep && dt < 0.0) dt += 2.0 * pi;
	int const n = std::max(4, (int)std::ceil(std::fabs(dt) / (2.0 * pi) * steps * 4));
	for (int i = 1; i <= n; i++) {
		double const t = t1 + dt * i / n;
		double const ex = rx * std::cos(t), ey = ry * std::sin(t);
		pts.push_back(i == n ? b : PointType{c * ex - s * ey + cx, s * ex + c * ey + cy});
	}
}

} // namespace Detail

// Reads absolute M L C Q A Z path data (the commands Gemini's symbols use) into flat subpaths;
// curves are cut into steps segments, a full arc into 4 * steps. False on anything else.
inline bool Parse_Path(char const * d, std::vector<SubpathType> & out, int steps = 16)
{
	out.clear();
	char const * p = d;
	char cmd = 0;
	PointType cur = {0.0, 0.0};
	PointType start = {0.0, 0.0};
	for (;;) {
		Detail::Skip(p);
		if (*p == '\0') break;
		if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) cmd = *p++;
		if (cmd == 'Z') {
			if (!out.empty()) out.back().Closed = true;
			cur = start;
			cmd = 0;
			continue;
		}
		if (cmd == 'M') {
			PointType q;
			if (!Detail::Number(p, q.X) || !Detail::Number(p, q.Y)) return(false);
			out.push_back(SubpathType());
			out.back().Points.push_back(q);
			cur = start = q;
			cmd = 'L';	// further pairs are lines
		} else if (cmd == 'L') {
			PointType q;
			if (!Detail::Number(p, q.X) || !Detail::Number(p, q.Y) || out.empty()) return(false);
			out.back().Points.push_back(q);
			cur = q;
		} else if (cmd == 'C') {
			PointType c1, c2, q;
			if (!Detail::Number(p, c1.X) || !Detail::Number(p, c1.Y) || !Detail::Number(p, c2.X) || !Detail::Number(p, c2.Y)
				|| !Detail::Number(p, q.X) || !Detail::Number(p, q.Y) || out.empty()) return(false);
			for (int i = 1; i <= steps; i++) {
				double const t = (double)i / steps, u = 1.0 - t;
				out.back().Points.push_back({u * u * u * cur.X + 3 * u * u * t * c1.X + 3 * u * t * t * c2.X + t * t * t * q.X,
					u * u * u * cur.Y + 3 * u * u * t * c1.Y + 3 * u * t * t * c2.Y + t * t * t * q.Y});
			}
			cur = q;
		} else if (cmd == 'Q') {
			PointType c1, q;
			if (!Detail::Number(p, c1.X) || !Detail::Number(p, c1.Y) || !Detail::Number(p, q.X) || !Detail::Number(p, q.Y) || out.empty()) return(false);
			for (int i = 1; i <= steps; i++) {
				double const t = (double)i / steps, u = 1.0 - t;
				out.back().Points.push_back({u * u * cur.X + 2 * u * t * c1.X + t * t * q.X, u * u * cur.Y + 2 * u * t * c1.Y + t * t * q.Y});
			}
			cur = q;
		} else if (cmd == 'A') {
			double rx, ry, rot;
			bool large, sweep;
			PointType q;
			if (!Detail::Number(p, rx) || !Detail::Number(p, ry) || !Detail::Number(p, rot) || !Detail::Flag(p, large) || !Detail::Flag(p, sweep)
				|| !Detail::Number(p, q.X) || !Detail::Number(p, q.Y) || out.empty()) return(false);
			Detail::Arc(out.back().Points, cur, rx, ry, rot, large, sweep, q, steps);
			cur = q;
		} else {
			return(false);
		}
	}
	return(true);
}

// A Gaussian blur of one plane, separable, sigma in pixels, edges reading as zero (outside the
// filter region is transparent black).
inline void Gaussian_Blur(std::vector<float> & plane, int w, int h, double sigma)
{
	if (sigma <= 0.0 || w <= 0 || h <= 0) return;
	int const r = std::max(1, (int)std::ceil(sigma * 3.0));
	std::vector<float> kernel((size_t)r * 2 + 1);
	double sum = 0.0;
	for (int i = -r; i <= r; i++) sum += kernel[(size_t)(i + r)] = (float)std::exp(-0.5 * i * i / (sigma * sigma));
	for (float & k : kernel) k = (float)(k / sum);
	std::vector<float> tmp((size_t)w * h, 0.0f);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float v = 0.0f;
			for (int i = -r; i <= r; i++) {
				int const xx = x + i;
				if (xx >= 0 && xx < w) v += plane[(size_t)y * w + xx] * kernel[(size_t)(i + r)];
			}
			tmp[(size_t)y * w + x] = v;
		}
	}
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			float v = 0.0f;
			for (int i = -r; i <= r; i++) {
				int const yy = y + i;
				if (yy >= 0 && yy < h) v += tmp[(size_t)yy * w + x] * kernel[(size_t)(i + r)];
			}
			plane[(size_t)y * w + x] = v;
		}
	}
}

// feSpecularLighting on a height plane (0-1) with a distant light, Sobel normals one pixel apart
// (SVG 1.1 15.14, interior kernel): premultiplied rgba out, alpha the largest channel.
inline void Specular(std::vector<float> const & height, int w, int h, BevelType const & bevel, std::vector<float> & rgba)
{
	double const deg = 3.14159265358979323846 / 180.0;
	double const lx = std::cos(bevel.Azimuth * deg) * std::cos(bevel.Elevation * deg);
	double const ly = std::sin(bevel.Azimuth * deg) * std::cos(bevel.Elevation * deg);
	double const lz = std::sin(bevel.Elevation * deg);
	double hx = lx, hy = ly, hz = lz + 1.0;
	double const hl = std::sqrt(hx * hx + hy * hy + hz * hz);
	hx /= hl; hy /= hl; hz /= hl;
	double const lr = ((bevel.LightRgb >> 16) & 0xFF) / 255.0, lg = ((bevel.LightRgb >> 8) & 0xFF) / 255.0, lb = (bevel.LightRgb & 0xFF) / 255.0;
	rgba.assign((size_t)w * h * 4, 0.0f);
	auto at = [&](int x, int y) {
		x = std::clamp(x, 0, w - 1);
		y = std::clamp(y, 0, h - 1);
		return((double)height[(size_t)y * w + x]);
	};
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			double const sx = (at(x + 1, y - 1) + 2.0 * at(x + 1, y) + at(x + 1, y + 1)) - (at(x - 1, y - 1) + 2.0 * at(x - 1, y) + at(x - 1, y + 1));
			double const sy = (at(x - 1, y + 1) + 2.0 * at(x, y + 1) + at(x + 1, y + 1)) - (at(x - 1, y - 1) + 2.0 * at(x, y - 1) + at(x + 1, y - 1));
			double nx = -bevel.SurfaceScale * 0.25 * sx;
			double ny = -bevel.SurfaceScale * 0.25 * sy;
			double nz = 1.0;
			double const nl = std::sqrt(nx * nx + ny * ny + nz * nz);
			double const ndoth = std::max(0.0, (nx * hx + ny * hy + nz * hz) / nl);
			double const spec = bevel.SpecularConstant * std::pow(ndoth, bevel.SpecularExponent);
			double const r = std::min(1.0, spec * lr), g = std::min(1.0, spec * lg), b = std::min(1.0, spec * lb);
			float * o = &rgba[((size_t)y * w + x) * 4];
			o[0] = (float)r;
			o[1] = (float)g;
			o[2] = (float)b;
			o[3] = (float)std::max(r, std::max(g, b));
		}
	}
}

// Premultiplied src over dst, both rgba floats.
inline void Over(float * dst, float const * src)
{
	float const keep = 1.0f - src[3];
	for (int c = 0; c < 4; c++) dst[c] = src[c] + dst[c] * keep;
}

// The whole "w3n-chisel-bevel" filter on a premultiplied rgba source graphic (0-1 floats), scale
// device pixels per symbol unit. The result replaces the source:
//   blur = feGaussianBlur(SourceAlpha, 1.25); specOut = feSpecularLighting(blur);
//   specMask = specOut in SourceAlpha; shadowed = feDropShadow(specMask) (its input is the previous
//   result); feMerge(shadowed, SourceGraphic, specMask).
inline void Bevel(std::vector<float> & rgba, int w, int h, double scale, BevelType const & bevel = BevelType())
{
	size_t const n = (size_t)w * h;
	std::vector<float> alpha(n);
	for (size_t i = 0; i < n; i++) alpha[i] = rgba[i * 4 + 3];
	std::vector<float> blur = alpha;
	Gaussian_Blur(blur, w, h, bevel.BlurSigma * scale);
	std::vector<float> spec;
	Specular(blur, w, h, bevel, spec);
	for (size_t i = 0; i < n; i++) {
		for (int c = 0; c < 4; c++) spec[i * 4 + c] *= alpha[i];
	}
	// The drop shadow: the mask's alpha blurred, offset, flooded.
	std::vector<float> shadow(n);
	for (size_t i = 0; i < n; i++) shadow[i] = spec[i * 4 + 3];
	Gaussian_Blur(shadow, w, h, bevel.ShadowSigma * scale);
	double const ox = bevel.ShadowDx * scale, oy = bevel.ShadowDy * scale;
	float const fr = ((bevel.ShadowRgb >> 16) & 0xFF) / 255.0f, fg = ((bevel.ShadowRgb >> 8) & 0xFF) / 255.0f, fb = (bevel.ShadowRgb & 0xFF) / 255.0f;
	auto sample = [&](double x, double y) {
		// Bilinear, outside reads zero.
		int const x0 = (int)std::floor(x), y0 = (int)std::floor(y);
		double const tx = x - x0, ty = y - y0;
		auto px = [&](int xx, int yy) {return((xx < 0 || yy < 0 || xx >= w || yy >= h) ? 0.0 : (double)shadow[(size_t)yy * w + xx]);};
		return((px(x0, y0) * (1 - tx) + px(x0 + 1, y0) * tx) * (1 - ty) + (px(x0, y0 + 1) * (1 - tx) + px(x0 + 1, y0 + 1) * tx) * ty);
	};
	std::vector<float> out(n * 4, 0.0f);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			size_t const i = (size_t)y * w + x;
			float const sa = (float)(sample(x - ox, y - oy) * bevel.ShadowOpacity);
			float const sh[4] = {fr * sa, fg * sa, fb * sa, sa};
			float * o = &out[i * 4];
			Over(o, sh);
			Over(o, &spec[i * 4]);	// shadowed = specMask over its shadow
			Over(o, &rgba[i * 4]);	// SourceGraphic
			Over(o, &spec[i * 4]);	// specMask
		}
	}
	rgba.swap(out);
}

// The vertical stops of the gradient at t (0 top, 1 bottom), 0xRRGGBB; nod: the copper-orange one.
inline unsigned Gradient_At(double t, bool nod = false)
{
	StopType const * const stops = nod ? W3N_GRADIENT_NOD : W3N_GRADIENT;
	t = std::clamp(t, 0.0, 1.0);
	for (int i = 1; i < 7; i++) {
		if (t <= stops[i].Offset) {
			StopType const & a = stops[i - 1];
			StopType const & b = stops[i];
			double const f = (t - a.Offset) / std::max(1e-9, b.Offset - a.Offset);
			unsigned out = 0;
			for (int shift = 16; shift >= 0; shift -= 8) {
				double const v = ((a.Rgb >> shift) & 0xFF) * (1.0 - f) + ((b.Rgb >> shift) & 0xFF) * f;
				out |= (unsigned)std::lround(v) << shift;
			}
			return(out);
		}
	}
	return(stops[6].Rgb);
}

// How much of a device row [y, y + 1) the midline split leaves (1 outside the cut band).
inline double Split_Keep(double y, double scale)
{
	double const top = W3N_SPLIT_TOP * scale, bottom = W3N_SPLIT_BOTTOM * scale;
	double const cut = std::max(0.0, std::min(y + 1.0, bottom) - std::max(y, top));
	return(1.0 - std::min(1.0, cut));
}

} // namespace HoloMark
