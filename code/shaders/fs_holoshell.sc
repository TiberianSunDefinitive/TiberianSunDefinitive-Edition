$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * The holotable shell's backdrop, viewport ground, deck, dome, lattice pulses and corona, drawn
 * by gpushell.cpp over the whole frame with vs_glow. A port of the approved menu preview
 * (menu-reconcile/mock-src/template.html FS, drawPulses, the corona of drawOverlay, the #stage
 * and #vpbg CSS). The output is premultiplied (blend ONE, INV_SRC_ALPHA) and opaque.
 *
 * Coordinates: "up" pixels have y running up from the bottom of the frame, as the preview's
 * gl_FragCoord, so the shader maths keeps the preview's signs; "css" units are the preview's
 * 1920 x 1080 stage (u_hsFrame: frame height, device pixels per css unit, offset x, offset y).
 */
SAMPLER2D(s_hsBase, 0);
SAMPLER2D(s_hsIds, 1);       // RG8: slot + 1, low byte in r
SAMPLER2D(s_hsState, 2);     // 512 x 1: texel slot + 1
SAMPLER2D(s_hsCorona, 3);

uniform vec4 u_hsFrame;      // frame height, k, offset x, offset y
uniform vec4 u_hsTime;       // t, mono, nod, beam azimuth
uniform vec4 u_hsDome;       // centre x, centre y (up px), radius px, dome on (0 = globe hidden)
uniform vec4 u_hsClip;       // x0, y0, x1, y1 (up px)
uniform vec4 u_hsApex;       // apex xyz, base textures ready
uniform vec4 u_hsInv0;
uniform vec4 u_hsInv1;
uniform vec4 u_hsInv2;
uniform vec4 u_hsGround;     // #vpbg box in css units: x, y, w, h (w <= 0: none)
uniform vec4 u_hsPage;       // page rgb, lattice on
uniform vec4 u_hsLattice;    // lattice rgba
uniform vec4 u_hsGroundIn;   // radial gradient centre rgb
uniform vec4 u_hsGroundOut;  // radial gradient edge rgb
uniform vec4 u_hsRule;       // ground border rgb, pulse count
uniform vec4 u_hsPulseCol;   // pulse rgb (kc(116,188,148)), corona on
uniform vec4 u_hsPulse[8];   // head x, head y, tail x, tail y (css)
uniform vec4 u_hsPulseA[2];  // alpha of each pulse
uniform vec4 u_hsDrift;      // Gemini's lattice driftX, driftY (css, wrapped on the pitch), streaks on, blur sigma (css; 0 none)
uniform vec4 u_hsBlur;       // the backdrop-filter box in css: x0, y0, x1, y1
uniform vec4 u_hsStreak;     // where each streak's lattice line crosses x = 0 (css), streaks 0-3

#define PI 3.14159265

vec3 K(vec3 c)
{
	return mix(c, vec3(c.g, c.r * 0.42, c.r * 0.38), u_hsTime.z);
}

// Decision 26: the Nod scheme's highlights in CABAL's orange, keyed on the colour's green as K keys the
// red on it: KH #FF8A2A for the bright and active things, KL #E8501E for the dome's lines (holodome.h).
vec3 KH(vec3 c)
{
	return mix(c, vec3(c.g, c.g * 0.54117647, c.g * 0.16470588), u_hsTime.z);
}

vec3 KL(vec3 c)
{
	return mix(c, vec3(c.g, c.g * 0.34482759, c.g * 0.12931034), u_hsTime.z);
}

float ringLine(float r, float target, float widthPx)
{
	float fw = max(fwidth(r), 0.0013);
	return 1.0 - smoothstep(0.0, fw * widthPx, abs(r - target));
}

float hash21(vec2 p)
{
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}

float vnoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x), mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

// GLSL mod (floor based) whatever the back end.
float fmodp(float x, float y)
{
	return x - y * floor(x / y);
}

// three.js r160 ACES filmic at exposure 1.04, sRGB encoded, truncated to 8 bits as the preview's ACES().
vec3 acesSrgb(vec3 c)
{
	c *= 1.04 / 0.6;
	vec3 v = vec3(dot(vec3(0.59719, 0.35458, 0.04823), c), dot(vec3(0.076, 0.90834, 0.01566), c), dot(vec3(0.0284, 0.13383, 0.83777), c));
	v = (v * (v + 0.0245786) - 0.000090537) / (v * (0.983729 * v + 0.432951) + 0.238081);
	vec3 o = vec3(dot(vec3(1.60475, -0.53108, -0.07367), v), dot(vec3(-0.10208, 1.10813, -0.00605), v), dot(vec3(-0.00327, -0.07276, 1.07602), v));
	o = clamp(o, 0.0, 1.0);
	vec3 lo = 12.92 * o;
	vec3 hi = 1.055 * pow(max(o, vec3_splat(0.0)), vec3_splat(1.0 / 2.4)) - 0.055;
	vec3 e = mix(hi, lo, step(o, vec3_splat(0.0031308)));
	return floor(e * 255.0) / 255.0;
}

// The preview's kc(): the Nod scheme of an 8-bit colour, truncated, blended by the eased Nod value.
vec3 kc(vec3 c)
{
	vec3 n = floor(vec3(c.g * 255.0, c.r * 255.0 * 0.42, c.r * 255.0 * 0.38)) / 255.0;
	return mix(c, n, u_hsTime.z);
}

// kc's highlight twin (decision 26): CABAL's hot orange.
vec3 kh(vec3 c)
{
	vec3 n = floor(vec3(c.g * 255.0, c.g * 255.0 * 0.54117647, c.g * 255.0 * 0.16470588)) / 255.0;
	return mix(c, n, u_hsTime.z);
}

float erfApprox(float x)
{
	float s = sign(x);
	x = abs(x);
	float t = 1.0 / (1.0 + 0.3275911 * x);
	float y = 1.0 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp(-x * x);
	return s * y;
}

// A line from a to b in css units, w device pixels wide (k device pixels per css unit): its coverage at p and
// the position along it (0 at a). A 1 css-unit line passes w = k; a WebGL LineSegments line passes w = 1.
float segLine(vec2 p, vec2 a, vec2 b, float k, float w, out float along)
{
	vec2 ab = b - a;
	float len2 = max(dot(ab, ab), 1e-6);
	along = clamp(dot(p - a, ab) / len2, 0.0, 1.0);
	float d = length(p - (a + ab * along)) * k;
	return clamp(0.5 * w + 0.5 - d, 0.0, 1.0);
}

// Gemini's bg-lattice-canvas (gemini-exact-css.md section 2, Gemini lines 3822-3851) on the 1920 x 1080
// stage: pitchY = clamp(1080 * .068, 54, 108) = 73.44, slope tan 28. sgn +1 is family A, whose lines
// cross x = 0 at i * pitchY + driftY - driftX * slope and run down-right; sgn -1 is family B,
// i * pitchY + driftY + driftX * slope, running up-right. lineWidth 1 css px, k device pixels.
#define LAT_PITCH_Y 73.44
#define LAT_SLOPE 0.53170943
#define LAT_COS 0.88294759
float latticeLine(vec2 css, float sgn, float k)
{
	float off = css.y - sgn * css.x * LAT_SLOPE - u_hsDrift.y + sgn * u_hsDrift.x * LAT_SLOPE;
	float m = fmodp(off + 0.5 * LAT_PITCH_Y, LAT_PITCH_Y) - 0.5 * LAT_PITCH_Y;
	float d = abs(m) * LAT_COS * k;
	return clamp(0.5 * k + 0.5 - d, 0.0, 1.0);
}

// backdrop-filter: blur(8px) (the W3N box, template.html:106; decision 22) computed in place: CSS blur is a
// Gaussian of standard deviation 8 css px, and everything under the box is this pass's backdrop (the page
// colour, the lattice lines, the streaks and the pulses), so the blurred backdrop is written analytically:
// a 1 css px line becomes a Gaussian profile across it, a line segment that profile times the normal CDF
// difference along it. Coverage enters the compositing linearly, so the blur of the composite is the
// composite of the blurred coverages (exact for the lattice, first order for the faint streaks and pulses).
float gauss1(float x, float s)
{
	return exp(-0.5 * x * x / (s * s)) / (s * 2.50662827);
}

float ncdf(float x)
{
	return 0.5 * (1.0 + erfApprox(x * 0.70710678));
}

// Blurred coverage of one lattice family (1 css px lines), sigma css px: the three nearest lines.
float latticeBlur(vec2 css, float sgn, float sigma)
{
	float off = css.y - sgn * css.x * LAT_SLOPE - u_hsDrift.y + sgn * u_hsDrift.x * LAT_SLOPE;
	float m = fmodp(off + 0.5 * LAT_PITCH_Y, LAT_PITCH_Y) - 0.5 * LAT_PITCH_Y;
	float sum = 0.0;
	for (int j = -1; j <= 1; j++) {
		sum += gauss1((m + float(j) * LAT_PITCH_Y) * LAT_COS, sigma);
	}
	return sum;
}

// A segment a -> b of width w css px whose value runs linearly from q0 at a to q1 at b, blurred: the
// weights of q0 and q1 at p (the value there is q0 * w.x + q1 * w.y).
vec2 blurSeg(vec2 p, vec2 a, vec2 b, float w, float sigma)
{
	vec2 ab = b - a;
	float L = max(length(ab), 1e-3);
	vec2 dir = ab / L;
	vec2 ap = p - a;
	float u = dot(ap, dir);
	float d = ap.x * dir.y - ap.y * dir.x;
	float i0 = ncdf(u / sigma) - ncdf((u - L) / sigma);
	float i1 = u * i0 + sigma * sigma * (gauss1(u, sigma) - gauss1(u - L, sigma));
	float kk = w * gauss1(d, sigma);
	return vec2(kk * (i0 - i1 / L), kk * i1 / L);
}

vec4 over(vec4 dst, vec3 rgb, float a)
{
	return vec4(rgb * a + dst.rgb * (1.0 - a), a + dst.a * (1.0 - a));
}

// A point on the deck plane (world x, y, z) in up pixels, and whether the dome hides it (drawOverlay's W).
vec2 deckPoint(vec3 w, out float behind)
{
	vec3 A = u_hsApex.xyz;
	float qy = A.y * w.y - A.z * w.z;
	float r2 = w.x * w.x + qy * qy;
	float zs = r2 < 1.0 ? sqrt(1.0 - r2) : 0.0;
	behind = (r2 < 1.0 && qy * A.y + zs * A.z >= 0.0 && A.z * w.y + A.y * w.z < zs) ? 1.0 : 0.0;
	return u_hsDome.xy + u_hsDome.z * vec2(w.x, qy);
}

void main()
{
	float frameH = u_hsFrame.x;
	float k = u_hsFrame.y;
	vec2 f = vec2(gl_FragCoord.x, frameH - gl_FragCoord.y);
	vec2 css = (gl_FragCoord.xy - u_hsFrame.zw) / k;
	float uT = u_hsTime.x;
	float uMono = u_hsTime.y;
	float uAz = u_hsTime.w;

	float sigma = u_hsDrift.w;
	bool blurHere = sigma > 0.0 && css.x >= u_hsBlur.x && css.y >= u_hsBlur.y && css.x < u_hsBlur.z && css.y < u_hsBlur.w;
	// The blurred layers' premultiplied colour and alpha, laid over the blurred lattice at the end.
	vec4 blurAdd = vec4_splat(0.0);

	/* ---- backdrop: #stage background and Gemini's lattice ---- */
	vec4 outc = vec4(u_hsPage.rgb, 1.0);
	float lat = blurHere ? min(1.0, latticeBlur(css, 1.0, sigma) + latticeBlur(css, -1.0, sigma))
		: max(latticeLine(css, 1.0, k), latticeLine(css, -1.0, k));
	outc = over(outc, u_hsLattice.rgb, u_hsLattice.a * lat * u_hsPage.w);

	/* ---- Gemini's four travelling streaks on the lattice (lines 3853-3874), Nod by kc() ---- */
	// Each lies on a drawn line of its family (decision 20): yBase, where that line crosses x = 0, comes from
	// HoloDome::Streak_Intercept (idx * pitchY + the line's shift, Gemini's H * .65 snapped to 10 pitches).
	if (u_hsDrift.z > 0.5 && u_hsPage.w > 0.5) {
		for (int s = 0; s < 4; s++) {
			float fp = float(s);
			float prog = fmodp(uT * (0.11 + fp * 0.025) + fp * 0.27, 1.24) - 0.12;
			float xA = prog * 1920.0;
			float xB = xA + 160.0;
			float dir = fmodp(fp, 2.0) < 0.5 ? 1.0 : -1.0;
			float yBase = u_hsStreak[s];
			vec2 a = vec2(xA, yBase + dir * xA * LAT_SLOPE);
			vec2 b = vec2(xB, yBase + dir * xB * LAT_SLOPE);
			if (blurHere) {
				// Two linear pieces of premultiplied colour, 0 - .7 and .7 - 1.
				vec2 m7 = mix(a, b, 0.7);
				vec4 p0 = vec4_splat(0.0);
				vec4 p1 = vec4(kh(vec3(98.0, 210.0, 155.0) / 255.0) * 0.26, 0.26);
				vec4 p2 = vec4(kh(vec3(244.0, 246.0, 245.0) / 255.0) * 0.36, 0.36);
				vec2 w1 = blurSeg(css, a, m7, 1.35, sigma);
				vec2 w2 = blurSeg(css, m7, b, 1.35, sigma);
				blurAdd += p0 * w1.x + p1 * (w1.y + w2.x) + p2 * w2.y;
				continue;
			}
			float t;
			float cov = segLine(css, a, b, k, 1.35 * k, t);
			if (cov <= 0.0) continue;
			// Gradient tail to head: rgba(72,168,124,0) at 0, rgba(98,210,155,.26) at .7, rgba(244,246,245,.36) at 1.
			vec4 g0 = vec4(72.0, 168.0, 124.0, 0.0 * 255.0) / 255.0;
			vec4 g1 = vec4(98.0, 210.0, 155.0, 0.26 * 255.0) / 255.0;
			vec4 g2 = vec4(244.0, 246.0, 245.0, 0.36 * 255.0) / 255.0;
			vec4 gc = t < 0.7 ? mix(g0, g1, t / 0.7) : mix(g1, g2, (t - 0.7) / 0.3);
			outc = over(outc, kh(gc.rgb), gc.a * cov);
		}
	}

	/* ---- lattice pulses (drawPulses) ---- */
	// Part of the backdrop with the lattice and the streaks (queue/w2/holopages-2520.md, P1): drawn before the
	// viewport ground, the dome and every layer, so nothing of the interface is ever under a pulse.
	int pulses = int(u_hsRule.w + 0.5);
	for (int i = 0; i < 8; i++) {
		if (i >= pulses) break;
		vec4 pl = u_hsPulse[i];
		float pa = i < 4 ? u_hsPulseA[0][i] : u_hsPulseA[1][i - 4];
		if (pa <= 0.0) continue;
		if (blurHere) {
			// The dash (alpha 0 at the tail to pa at the head) and the 2 x 2 head square, blurred.
			vec2 w = blurSeg(css, pl.zw, pl.xy, 1.0, sigma);
			vec2 hd = css - pl.xy;
			float sq = 4.0 * gauss1(hd.x, sigma) * gauss1(hd.y, sigma) * min(1.0, pa * 1.4);
			blurAdd += vec4(u_hsPulseCol.rgb, 1.0) * (pa * w.y + sq);
			continue;
		}
		float t;
		float cov = segLine(css, pl.zw, pl.xy, k, k, t);
		outc = over(outc, u_hsPulseCol.rgb, cov * pa * t);
		vec2 hd = abs(css - pl.xy);
		if (hd.x <= 1.0 && hd.y <= 1.0) outc = over(outc, u_hsPulseCol.rgb, min(1.0, pa * 1.4));
	}
	if (blurHere) {
		float ba = min(blurAdd.a, 1.0);
		outc = vec4(outc.rgb * (1.0 - ba) + blurAdd.rgb * (ba / max(blurAdd.a, 1e-6)), 1.0);
	}

	/* ---- #vpbg: border, radial gradient, inset shadow ---- */
	vec4 gb = u_hsGround;
	if (gb.z > 0.0 && css.x >= gb.x && css.y >= gb.y && css.x < gb.x + gb.z && css.y < gb.y + gb.w) {
		vec2 inner0 = gb.xy + 1.0;
		vec2 inner1 = gb.xy + gb.zw - 1.0;
		if (css.x < inner0.x || css.y < inner0.y || css.x >= inner1.x || css.y >= inner1.y) {
			outc = vec4(u_hsRule.rgb, 1.0);
		} else {
			vec2 gsize = inner1 - inner0;
			vec2 gc = inner0 + gsize * vec2(0.44, 0.58);
			vec2 far = max(abs(inner0 - gc), abs(inner1 - gc));
			float rad = length(far) * 0.78;
			float gt = clamp(length(css - gc) / max(rad, 1.0), 0.0, 1.0);
			vec3 g = mix(u_hsGroundIn.rgb, u_hsGroundOut.rgb, gt);
			float s = 24.0 * 1.41421356;
			float bx = 0.5 * (erfApprox((css.x - inner0.x) / s) - erfApprox((css.x - inner1.x) / s));
			float by = 0.5 * (erfApprox((css.y - inner0.y) / s) - erfApprox((css.y - inner1.y) / s));
			float shadow = 0.78 * (1.0 - bx * by);
			outc = vec4(g * (1.0 - shadow), 1.0);
		}
	}

	bool inClip = !(f.x < u_hsClip.x || f.y < u_hsClip.y || f.x > u_hsClip.z || f.y > u_hsClip.w);

	/* ---- deck and dome (the preview's FS, Gemini deck lines 1776-1849, dome lines 1976-2063) ---- */
	{
		float uR = u_hsDome.z;
		float uNod = u_hsTime.z;
		vec3 uApex = u_hsApex.xyz;
		vec2 q = (f - u_hsDome.xy) / uR;
		float r2 = dot(q, q);
		vec2 xz = vec2(q.x, -q.y / uApex.z);
		float r = length(xz);
		float c45 = 0.70710678;
		// Stage 2 pose `pose-r3` (map M4): with TAU = acos(tan 28) (holodome.h TAU_DEG) the deck lies in the
		// backdrop lattice's plane, so the deck's grid is the lattice itself (same lines, same drift as
		// latticeLine, 1 css px wide), and the deck's cross axes are its 45-degree lines, which fall on the
		// lattice's two directions (20-globe.js uPoseR3 branch).
		vec2 lg = vec2(css.y - css.x * LAT_SLOPE - u_hsDrift.y + u_hsDrift.x * LAT_SLOPE,
			css.y + css.x * LAT_SLOPE - u_hsDrift.y - u_hsDrift.x * LAT_SLOPE) / LAT_PITCH_Y;
		vec2 g = abs(fract(lg - 0.5) - 0.5) / max(fwidth(lg) * k, vec2_splat(0.001));
		float isoGrid = 1.0 - min(min(g.x, g.y), 1.0);
		vec2 dd = vec2(xz.x - xz.y, xz.x + xz.y) * c45;
		vec3 col = K(vec3(0.013, 0.025, 0.024));
		float alpha = 0.0;
		float r25 = ringLine(r, 0.25, 1.15);
		float r50 = ringLine(r, 0.50, 1.25);
		float r75 = ringLine(r, 0.75, 1.25);
		float ax = 1.0 - smoothstep(0.0, max(fwidth(dd.x), 0.0015) * 1.1, abs(dd.x));
		float az = 1.0 - smoothstep(0.0, max(fwidth(dd.y), 0.0015) * 1.1, abs(dd.y));
		float sonarPhase = fract(uT * 0.26);
		float sonarRing = ringLine(r, 1.0 + sonarPhase * 0.80, 1.35) * (1.0 - sonarPhase);
		float sweepAng = atan2(xz.x, xz.y);
		float sweepDelta = fmodp(sweepAng - uT * 0.85 + 6.2831853, 6.2831853);
		vec2 sDir = vec2(sin(uT * 0.85), cos(uT * 0.85));
		float sPerp = abs(xz.x * sDir.y - xz.y * sDir.x);
		float sweepLead = dot(xz, sDir) > 0.0 ? (1.0 - smoothstep(0.0, max(fwidth(sPerp), 0.0014) * 1.35, sPerp)) : 0.0;
		if (r <= 1.0) {
			alpha = 0.88;
			col += K(vec3(0.025, 0.064, 0.050)) * isoGrid * 0.30;
			col += K(vec3(0.14, 0.31, 0.24)) * (r25 * 0.45 + r50 * 0.55 + r75 * 0.65);
			col += K(vec3(0.12, 0.26, 0.20)) * max(ax, az) * 0.42;
		} else {
			float fade = 1.0 - smoothstep(1.02, 1.80, r);
			alpha = fade * 0.66;
			col = K(vec3(0.010, 0.019, 0.017));
			col += K(vec3(0.08, 0.20, 0.14)) * isoGrid * 0.34 * fade;
			float sweepTrail = exp(-sweepDelta * 3.0) * fade;
			col += mix(vec3(0.62, 0.34, 0.08), KH(vec3(0.05, 0.22, 0.15)), uNod) * sweepTrail * 0.58;
			col += vec3(0.98, 0.76, 0.32) * (sweepLead * fade * 0.82 * (1.0 - uNod));
			col += mix(vec3(0.92, 0.56, 0.18), KH(vec3(0.22, 0.58, 0.42)), uNod) * sonarRing * 0.48;
			alpha = max(alpha, (sweepTrail * 0.38 + sweepLead * fade * 0.78) * (1.0 - uNod));
		}
		float rimCore = ringLine(r, 1.000, 1.65);
		float rimHalo = exp(-abs(r - 1.000) * 52.0);
		vec3 rimCoreCol = mix(vec3(0.96, 0.70, 0.24), KH(vec3(0.47, 0.76, 0.60)), uNod);
		vec3 rimHaloCol = mix(vec3(0.92, 0.56, 0.16), KH(vec3(0.47, 0.76, 0.60)), uNod);
		col += rimCoreCol * (rimCore * 0.96) + rimHaloCol * (rimHalo * 0.35);
		alpha = max(alpha, rimCore * 0.96 + rimHalo * 0.42);
		float t118 = ringLine(r, 1.18, 1.15);
		float t132 = ringLine(r, 1.32, 1.35);
		float t144 = ringLine(r, 1.44, 1.10);
		vec3 innerTickCol = mix(vec3(0.76, 0.48, 0.16), K(vec3(0.26, 0.50, 0.38)), uNod);
		col += innerTickCol * (t118 * 0.52 + t132 * 0.74) + K(vec3(0.26, 0.50, 0.38)) * (t144 * 0.44);
		alpha = max(alpha, (t118 + t132 + t144) * 0.68);
		vec2 dir = vec2(sin(uAz), cos(uAz));
		float along = dot(xz, dir);
		float perp = abs(xz.x * dir.y - xz.y * dir.x);
		float beam = 1.0 - smoothstep(0.0, max(fwidth(perp), 0.0014) * 1.4, perp);
		if (along > 0.0 && r < 1.44) {
			float pulse = 0.74 + 0.26 * sin(uT * 4.0 - r * 8.0);
			col += mix(vec3(0.98, 0.72, 0.26), vec3(0.88, 0.93, 0.95), uNod) * beam * 0.56 * pulse;
			alpha = max(alpha, beam * 0.62);
		}
		float da = r > 1.86 ? 0.0 : clamp(alpha, 0.0, 0.96);
		vec3 dc = min(col, vec3_splat(1.0));

		vec3 pv = vec3(q, sqrt(max(1.0 - r2, 0.0)));
		float dz = dot(pv, uApex);
		vec3 pw = vec3(dot(u_hsInv0.xyz, pv), dot(u_hsInv1.xyz, pv), dot(u_hsInv2.xyz, pv));
		float plat = asin(clamp(pw.y, -1.0, 1.0));
		float plon = atan2(pw.x, pw.z);
		vec2 uv = vec2(plon / (2.0 * PI) + 0.5, plat / PI + 0.5);
		vec4 b = texture2DLod(s_hsBase, uv, 0.0) * u_hsApex.w;
		vec2 idb = floor(texture2DLod(s_hsIds, uv, 0.0).rg * 255.0 + 0.5);
		float id = (idb.x + idb.y * 256.0) * u_hsApex.w;
		vec4 st = texture2DLod(s_hsState, vec2((id + 0.5) / 512.0, 0.5), 0.0);
		int own = int(floor(st.r * 255.0 / 40.0 + 0.5));
		float hl = st.g;
		// Stage 2 `grat-on` (map M5): a faint graticule every 30 degrees, 1 css px wide (was 15 degrees at .24,
		// 1 device px), laid over sea and land alike (20-globe.js, reading 25).
		vec2 gq = vec2(uv.x * 360.0, uv.y * 180.0) / 30.0;
		vec2 g30 = abs(fract(gq - 0.5) - 0.5) / max(fwidth(gq) * k, vec2_splat(0.0008));
		float grat = (1.0 - min(min(g30.x, g30.y), 1.0)) * 0.40;
		float relief = vnoise(uv * vec2(140.0, 70.0)) * 0.65 + vnoise(uv * vec2(320.0, 160.0)) * 0.35;
		vec3 L = vec3(0.44899, 0.77825 * uApex.y - 0.43901 * uApex.z, 0.77825 * uApex.z + 0.43901 * uApex.y);
		float ndl = clamp(dot(pv, L), 0.16, 1.0);
		float shade = (0.72 + 0.34 * ndl) * (0.86 + 0.24 * relief);
		float landW = b.r;
		float edge = b.b;
		vec3 fc = K(vec3(0.016, 0.034, 0.036));
		float fa = 0.63 + landW * 0.08;
		if (landW > 0.2) fc = mix(fc, K(vec3(0.022, 0.044, 0.042)) * shade, landW * 0.55);
		fc += KL(vec3(0.10, 0.24, 0.20)) * grat;
		vec3 gdiCol = vec3(0.831, 0.631, 0.204) * shade;
		vec3 nodCol = vec3(0.776, 0.157, 0.157) * shade;
		vec3 green = vec3(0.388, 0.824, 0.592);
		vec3 violet = vec3(0.545, 0.431, 1.0);
		float diagCoord = (uv.x * 260.0 + uv.y * 130.0) - uT * 0.55;
		float fwS = max(fwidth(diagCoord), 0.015);
		float stripeMix = smoothstep(0.5 - fwS, 0.5 + fwS, fract(diagCoord));
		vec2 sGridUV = uv * vec2(520.0, 260.0);
		vec2 sg = abs(fract(sGridUV - 0.5) - 0.5) / max(fwidth(sGridUV), vec2_splat(0.001));
		float fineScanGrid = 1.0 - min(min(sg.x, sg.y), 1.0);
		bool con = own >= 3;
		vec3 lean = own == 3 ? green : violet;
		float fW = (id > 0.5 ? 1.0 : 0.0) * (1.0 - uMono);
		if (fW > 0.04) {
			vec3 facCol = own == 1 ? gdiCol : (own == 2 ? nodCol : mix((own == 3 ? gdiCol : nodCol) * 1.08, lean * shade, stripeMix));
			float fillOpacity = con ? mix(0.48, 0.88, edge) : mix(0.44, 0.84, edge);
			fc = mix(fc, facCol, fillOpacity * fW);
			fa = max(fa, mix(fa, 0.76 + 0.16 * edge, fW));
		}
		if (id > 0.5) {
			if (con) fc = mix(fc, mix(lean, K(vec3(0.47, 0.76, 0.60)), uMono), edge * 0.96);
			else fc = mix(fc, mix(K(vec3(0.689, 0.770, 0.742)), KL(vec3(0.349, 0.519, 0.451)), uMono), edge * mix(0.52, 0.78, uMono));
		} else {
			fc = mix(fc, KL(vec3(0.349, 0.519, 0.451)), b.g * 0.78);
		}
		float act = hl > 0.9 ? 1.0 : (hl > 0.3 ? 0.45 : 0.0);
		fc += vec3(1.0, 0.90, 0.52) * (fineScanGrid * 0.13 + edge * 0.82) * act;
		// Stage 2 `shd-scan` (map M20, settled R5): phosphor treatment of the surface only, scan lines every 3 css
		// px (x .78-1.0) and a three-stripe colour mask in device pixels (20-globe.js uShd.y 1). The full-screen
		// form of `ui-fx-1` (map M24) is not ported, so the scan lines stay here.
		float sl = 0.5 + 0.5 * cos(gl_FragCoord.y / k * 2.0943951);
		float xm = fmodp(floor(gl_FragCoord.x), 3.0);
		vec3 msk = xm < 0.5 ? vec3(1.10, 0.95, 0.95) : (xm < 1.5 ? vec3(0.95, 1.10, 0.95) : vec3(0.95, 0.95, 1.10));
		fc *= (0.78 + 0.22 * sl) * msk;
		float fresnel = pow(1.0 - clamp(pv.z, 0.0, 1.0), 3.0);
		fc += K(vec3(0.22, 0.46, 0.36)) * fresnel * 0.32;
		fc += mix(vec3(0.96, 0.66, 0.22), K(vec3(0.47, 0.76, 0.60)), uNod) * exp(-max(dz, 0.0) * 65.0) * 0.46;
		fa = clamp(fa, 0.0, 0.96);
		float inS = step(r2, 1.0) * (dz >= -0.001 ? 1.0 : 0.0) * clamp((1.0 - sqrt(min(r2, 1.0))) * uR, 0.0, 1.0);
		fa *= inS;
		vec3 P = dc * da;
		float A = da;
		P = min(fc, vec3_splat(1.0)) * fa + P * (1.0 - fa);
		A = fa + A * (1.0 - fa);
		if (inClip && u_hsDome.w > 0.5) outc = vec4(P + outc.rgb * (1.0 - A), 1.0);
	}

	/* ---- corona flux needles (Gemini lines 3947-3984), on the deck under the dome's rim ---- */
	if (inClip && u_hsDome.w > 0.5 && u_hsPulseCol.w > 0.5) {
		float uR = u_hsDome.z;
		vec2 q = (f - u_hsDome.xy) / uR;
		vec2 xz = vec2(q.x, -q.y / u_hsApex.z);
		float r = length(xz);
		if (r > 0.98 && r < 1.2) {
			float a = atan2(xz.x, xz.y);
			float step2 = 2.0 * PI / 180.0;
			float centre = floor(a / step2 + 0.5);
			for (int j = -1; j <= 1; j++) {
				float idx = fmodp(centre + float(j), 180.0);
				float ang = idx * step2;
				float e = texture2DLod(s_hsCorona, vec2((idx + 0.5) / 180.0, 0.5), 0.0).r;
				float r1 = 1.016 + 0.022 + e * 0.118;
				float behind;
				vec2 p0 = deckPoint(vec3(sin(ang) * 1.016, 0.002, cos(ang) * 1.016), behind);
				if (behind > 0.5) continue;
				float unused;
				vec2 p1 = deckPoint(vec3(sin(ang) * r1, 0.002, cos(ang) * r1), unused);
				// Up pixels to css units for the line test.
				float t;
				float cov = segLine(f / k, p0 / k, p1 / k, k, 1.0, t);
				if (cov <= 0.0) continue;
				float su = max(0.0, (e - 0.48) / 0.52);
				vec3 cGdi = vec3(0.28 + su * 0.72, 0.56 + su * 0.14, 0.42 - su * 0.30);
				vec3 c = mix(cGdi, vec3(0.28 + su * 0.66, 0.56 + su * 0.32, 0.42 + su * 0.38), u_hsTime.z);
				// Base in the scheme's red, tip in CABAL's orange (decision 26).
				vec3 cc = mix(kc(acesSrgb(c * 0.55)), kh(acesSrgb(c)), t);
				outc = over(outc, cc, cov * 0.88);
			}
		}
	}

	gl_FragColor = vec4(outc.rgb, 1.0);
}
