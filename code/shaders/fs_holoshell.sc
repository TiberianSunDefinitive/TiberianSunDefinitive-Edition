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
SAMPLER2D(s_hsSat, 4);       // RGB = Blue Marble NG, A = Tiberium density (row 0 south)
SAMPLER2D(s_hsCamp, 5);      // BGRA8 LINEAR: R=GDI fill, G=Nod fill, B=held edge, A=target glow(<=0.38)+edge(>0.38)
SAMPLER2D(s_hsCampId, 6);    // RG8 POINT: R=target fill slot (1..63), G=target edge/glow owner slot (1..63)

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
uniform vec4 u_hsStudio;     // neutral, tiberium exposure, rotor angle (rad), dim globe (0..1)
uniform vec4 u_hsStudio2;    // scanline alpha, mapNod, mapNeutral, hasSat
uniform vec4 u_hsCampBox;    // lonCenterDeg, latCenterDeg, invLonSpanDeg (0=off), invLatSpanDeg
uniform vec4 u_hsCampParams; // selSlot, hovSlot, showAll (0/1), opacity * (campNod ? -1 : 1)

#define PI 3.14159265

vec3 K(vec3 c)
{
	return mix(c, vec3(c.g, c.r * 0.42, c.r * 0.38), u_hsTime.z);
}

// Decision 26: the Nod scheme's highlights in CABAL's amber, keyed on the colour's green as K keys the
// red on it: KH #FFB238 for the bright and active things, KL #E8501E for the dome's lines (holodome.h).
vec3 KH(vec3 c)
{
	return mix(c, vec3(c.g, c.g * 0.69803922, c.g * 0.21960784), u_hsTime.z);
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

// "precise": see water_common.sh Wc_Hash. Without it the noise can jump along the edge of a square of its grid.
float hash21(vec2 p)
{
	precise vec2 q = fract(p * vec2(123.34, 456.21));
	q += dot(q, q + 45.32);
	precise float h = fract(q.x * q.y);
	return h;
}

float vnoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	return mix(mix(hash21(i), hash21(ib), f.x), mix(hash21(ic), hash21(id), f.x), f.y);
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

	/* ---- backdrop: #stage background, starfield, and Gemini's lattice ---- */
	vec4 outc = vec4(u_hsPage.rgb, 1.0);
	if (!blurHere && u_hsPage.w > 0.5) {
		vec2 cell = floor(css / 24.0);
		float sh = hash21(cell * 1.13 + vec2(17.1, 31.7));
		if (sh > 0.72) {
			vec2 sp = (cell + vec2(hash21(cell + 3.1), hash21(cell + 9.7))) * 24.0;
			float sd = length(css - sp);
			float bright = pow(max(0.0, (sh - 0.72) / 0.28), 2.2);
			float sr = sh > 0.975 ? 1.55 : 0.85;
			float star = clamp(1.0 - sd / max(sr, 0.5), 0.0, 1.0);
			float halo = sh > 0.985 ? exp(-sd * sd * 0.08) * 0.22 : 0.0;
			outc = over(outc, vec3(0.86, 0.93, 0.88), (star * (0.09 + 0.36 * bright) + halo));
		}
	}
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

	/* ---- deck, divided projector rotor, and Blue Marble / Tiberium dome ---- */
	{
		float uR = u_hsDome.z;
		float uNod = u_hsTime.z;
		float uNeutral = u_hsStudio.x;
		float uTib = u_hsStudio.y;
		float uRotorAng = u_hsStudio.z;
		float uDimGlobe = u_hsStudio.w;
		float uScanAlpha = u_hsStudio2.x;
		float uMapNod = u_hsStudio2.y;
		float uMapNeutral = u_hsStudio2.z;
		float uHasSat = u_hsStudio2.w;
		vec3 uApex = u_hsApex.xyz;
		vec2 q = (f - u_hsDome.xy) / uR;
		float r2 = dot(q, q);
		vec2 xz = vec2(q.x, -q.y / uApex.z);
		float r = length(xz);
		float c45 = 0.70710678;
		vec3 themeW = vec3(max(0.0, 1.0 - uNod - uNeutral), uNod, uNeutral);
		vec3 mountCol = vec3(1.0, 0.690, 0.235) * themeW.x + vec3(1.0, 0.204, 0.094) * themeW.y + vec3(0.310, 0.957, 0.553) * themeW.z;
		// Left fade keeps the command column clear of the projector mount & rotor (menu.template.html:21, orbits.js:46-48).
		float mfT = clamp((css.x - 490.0) / (796.0 - 490.0), 0.0, 1.0);
		float mountFade = mfT < 0.56 ? mix(0.0, 0.29, mfT / 0.56) : mix(0.29, 1.0, (mfT - 0.56) / 0.44);
		vec2 lg = vec2(css.y - css.x * LAT_SLOPE - u_hsDrift.y + u_hsDrift.x * LAT_SLOPE,
			css.y + css.x * LAT_SLOPE - u_hsDrift.y - u_hsDrift.x * LAT_SLOPE) / LAT_PITCH_Y;
		vec2 g = abs(fract(lg - 0.5) - 0.5) / max(fwidth(lg) * k, vec2_splat(0.001));
		float isoGrid = 1.0 - min(min(g.x, g.y), 1.0);
		vec3 col = K(vec3(0.013, 0.025, 0.024));
		float alpha = 0.0;
		// Exact 4-arc concave divided projector rotor disc (projector.mjs, orbits.js:12-23).
		float dr = 1.22;
		float cr = cos(uRotorAng);
		float sr = sin(uRotorAng);
		vec2 rp = vec2(xz.x * cr - xz.y * sr, xz.x * sr + xz.y * cr);
		float fwR = max(fwidth(r), 0.002);
		float cutA = length(rp - vec2(-dr, dr));
		float cutB = length(rp - vec2(dr, -dr));
		float rotorFill = (1.0 - smoothstep(dr - fwR, dr + fwR, r))
			* smoothstep(dr - fwR, dr + fwR, cutA)
			* smoothstep(dr - fwR, dr + fwR, cutB);
		float rotorEdge = max(ringLine(r, dr, 1.3) * step(dr - fwR, cutA) * step(dr - fwR, cutB),
			max(ringLine(cutA, dr, 1.3), ringLine(cutB, dr, 1.3)) * step(r, dr + fwR));
		float rotorArcs = ringLine(r, dr * 1.05, 1.9) * step(0.0, rp.x * rp.y) * 0.54;
		float rotorGrad = mix(0.34, 0.18, smoothstep(0.0, 0.74 * dr, r));
		rotorGrad = mix(rotorGrad, 0.38, smoothstep(0.74 * dr, dr, r));
		if (r <= 1.0) {
			alpha = 0.88;
			col += K(vec3(0.025, 0.064, 0.050)) * isoGrid * 0.24;
		} else {
			float fade = 1.0 - smoothstep(1.02, 1.80, r);
			alpha = fade * 0.56;
			col = K(vec3(0.010, 0.019, 0.017));
			col += mountCol * isoGrid * 0.14 * fade;
		}
		// Divided rotor disc & exact deckMount() precision instrument mount (orbits.js:24-45, R=700 CSS px).
		float pxR = 1.0 / 700.0;
		float rotorGlow = (rotorFill * rotorGrad + rotorEdge * 0.68 + rotorArcs) * mountFade;
		col += mountCol * rotorGlow;
		alpha = max(alpha, rotorGlow * 0.85);
		// Double horizontal and vertical crosshairs.
		float fwX = max(fwidth(xz.x), 0.0013);
		float fwY = max(fwidth(xz.y), 0.0013);
		float chMaskH = step(r, dr * 1.2);
		float chMaskV = step(r, dr * 1.23);
		float chH0 = (1.0 - smoothstep(0.0, fwY * 1.8, abs(xz.y))) * 0.69 * chMaskH;
		float chH1 = (1.0 - smoothstep(0.0, fwY * 1.7, abs(xz.y - 6.0 * pxR))) * 0.38 * chMaskH;
		float chV0 = (1.0 - smoothstep(0.0, fwX * 2.0, abs(xz.x))) * 0.63 * chMaskV;
		float chV1 = (1.0 - smoothstep(0.0, fwX * 1.0, abs(xz.x - 4.0 * pxR))) * 0.31 * chMaskV;
		float crosshairs = max(max(chH0, chH1), max(chV0, chV1)) * mountFade;
		col += mountCol * crosshairs;
		alpha = max(alpha, crosshairs);
		// Concentric mount rings + bold 19px segmented collar arcs + outer split collars.
		float m12 = ringLine(r, dr + 12.0 * pxR, 1.6) * 0.57;
		float m26 = ringLine(r, dr + 26.0 * pxR, 1.5) * 0.33;
		float m60 = ringLine(r, dr + 60.0 * pxR, 1.6) * 0.50;
		float r48 = dr + 48.0 * pxR;
		float halfW = 9.5 * pxR;
		float quadPos = step(0.0, xz.x * xz.y) * step(0.014 * r, abs(xz.x)) * step(0.014 * r, abs(xz.y));
		float quadNeg = step(xz.x * xz.y, 0.0);
		float m48Bold = (1.0 - smoothstep(halfW - fwR, halfW + fwR, abs(r - r48))) * 0.58 * quadPos;
		float m48Thin = ringLine(r, r48, 1.6) * 0.30 * quadNeg;
		float splitGap = step(0.04 * r, abs(xz.y));
		float m77 = ringLine(r, dr + 77.0 * pxR, 3.2) * 0.44 * splitGap;
		float m87 = ringLine(r, dr + 87.0 * pxR, 1.6) * 0.28 * splitGap;
		float mountRings = max(max(max(m12, m26), max(m60, max(m48Bold, m48Thin))), max(m77, m87)) * mountFade;
		col += mountCol * mountRings;
		alpha = max(alpha, mountRings);
		// Center bullseye hub (orbits.js:40): dark disc + 9px ring + core disc.
		float hubR = dr * 0.134;
		float coreR = dr * 0.082;
		float hubRingHalf = 4.5 * pxR;
		float hubDisc = (1.0 - smoothstep(hubR - fwR, hubR + fwR, r)) * mountFade;
		col = mix(col, vec3(0.008, 0.016, 0.027), hubDisc * 0.69);
		alpha = max(alpha, hubDisc * 0.69);
		float hubRing = (1.0 - smoothstep(hubRingHalf - fwR, hubRingHalf + fwR, abs(r - hubR))) * 0.66 * mountFade;
		float hubCore = (1.0 - smoothstep(coreR - fwR, coreR + fwR, r)) * 0.48 * mountFade;
		col += mountCol * max(hubRing, hubCore);
		alpha = max(alpha, max(hubRing, hubCore));
		// Soft contact halo around dome foot (R-3..R+99) + graduation rings r=1.0 and r=1.46.
		float haloT = clamp((r - 0.996) / (1.141 - 0.996), 0.0, 1.0);
		float contactHalo = step(0.996, r) * step(r, 1.141)
			* (haloT < 0.05 ? mix(0.0, 0.46, haloT / 0.05) : (haloT < 0.28 ? mix(0.46, 0.15, (haloT - 0.05) / 0.23) : mix(0.15, 0.0, (haloT - 0.28) / 0.72)))
			* mountFade;
		col += mountCol * contactHalo;
		alpha = max(alpha, contactHalo);
		float r102 = ringLine(r, 1.024, 1.0);
		float r116 = ringLine(r, 1.16, 1.0);
		float r146 = ringLine(r, 1.46, 1.3);
		float r149 = ringLine(r, 1.49, 1.0);
		float r180 = ringLine(r, 1.80, 1.0);
		float rimCore = ringLine(r, 1.000, 1.75);
		float rimHalo = exp(-abs(r - 1.000) * 44.0);
		col += mountCol * (rimCore * 0.96 + rimHalo * 0.38);
		alpha = max(alpha, rimCore * 0.96 + rimHalo * 0.45);
		col += mountCol * ((r102 * 0.35 + r116 * 0.25 + r146 * 0.50 + r149 * 0.22 + r180 * 0.18) * mountFade);
		alpha = max(alpha, (r102 + r116 + r146 + r149) * 0.42 * mountFade);
		// Degree ticks on r=1.0 and r=1.46: 1 deg minor, 5 deg medium, 15 deg major.
		float degAng = atan2(xz.x, xz.y) * 57.2957795;
		float dWrap = degAng + 360.0;
		float m1 = 1.0 - smoothstep(0.0, 0.28, abs(fmodp(dWrap + 0.5, 1.0) - 0.5));
		float m5 = 1.0 - smoothstep(0.0, 0.35, abs(fmodp(dWrap + 2.5, 5.0) - 2.5));
		float m15 = 1.0 - smoothstep(0.0, 0.42, abs(fmodp(dWrap + 7.5, 15.0) - 7.5));
		float rBand = step(1.0, r) + step(1.46, r);
		float t1 = (step(1.0, r) * step(r, 1.011) + step(1.46, r) * step(r, 1.471)) * m1 * 0.18;
		float t5 = (step(1.0, r) * step(r, 1.024) + step(1.46, r) * step(r, 1.484)) * m5 * 0.36;
		float t15 = (step(1.0, r) * step(r, 1.042) + step(1.46, r) * step(r, 1.502)) * m15 * 0.62;
		float inTick = max(t1, max(t5, t15)) * (rBand > 0.0 ? 1.0 : 0.0) * mountFade;
		col += mountCol * inTick;
		alpha = max(alpha, inTick * 0.90);
		vec2 dir = vec2(sin(uAz), cos(uAz));
		float along = dot(xz, dir);
		float perp = abs(xz.x * dir.y - xz.y * dir.x);
		float beam = 1.0 - smoothstep(0.0, max(fwidth(perp), 0.0014) * 1.4, perp);
		if (u_hsPulseCol.w > 0.5 && along > 0.0 && r < 1.44) {
			float pulse = 0.74 + 0.26 * sin(uT * 4.0 - r * 8.0);
			col += mix(vec3(0.98, 0.72, 0.26), vec3(0.88, 0.93, 0.95), uNod) * beam * 0.56 * pulse;
			alpha = max(alpha, beam * 0.62);
		}
		float da = r > 1.86 ? 0.0 : clamp(alpha, 0.0, 0.96);
		vec3 dc = r > 1.86 ? vec3_splat(0.0) : min(col, vec3_splat(1.0));
		// Outer upper/sunward limb atmospheric bloom (~54px CSS halo outside sphere rim).
		float srLen = sqrt(r2);
		if (srLen > 1.0 && srLen < 1.085) {
			float upSun = max(0.0, dot(normalize(q + vec2(0.0, 1e-4)), normalize(vec2(-0.56, 0.69))));
			float bloom = exp(-(srLen - 1.0) * 42.0) * (0.14 + 0.44 * upSun);
			vec3 atmoCol = mix(vec3(0.56, 0.78, 1.0), vec3(1.0, 0.56, 0.26), uMapNod);
			atmoCol = mix(atmoCol, vec3(0.53, 1.0, 0.80), uMapNeutral);
			dc = min(dc + atmoCol * bloom, vec3_splat(1.0));
			da = max(da, bloom * 0.82);
		}

		vec3 pv = vec3(q, sqrt(max(1.0 - r2, 0.0)));
		float dz = dot(pv, uApex);
		vec3 pw = vec3(dot(u_hsInv0.xyz, pv), dot(u_hsInv1.xyz, pv), dot(u_hsInv2.xyz, pv));
		float plat = asin(clamp(pw.y, -1.0, 1.0));
		float plon = atan2(pw.x, pw.z);
		vec2 uv = vec2(plon / (2.0 * PI) + 0.5, plat / PI + 0.5);
		vec2 st = vec2(fract(uv.x), clamp(uv.y, 0.0005, 0.9995));
		vec2 uvdx = dFdx(uv);
		vec2 uvdy = dFdy(uv);
		uvdx.x -= floor(uvdx.x + 0.5);
		uvdy.x -= floor(uvdy.x + 0.5);
		float lodBase = max(0.0, log2(max(1.0, max(length(uvdx * vec2(2048.0, 1024.0)), length(uvdy * vec2(2048.0, 1024.0))))) - 0.25);
		float lodSat = max(0.0, log2(max(1.0, max(length(uvdx * vec2(4096.0, 2048.0)), length(uvdy * vec2(4096.0, 2048.0))))) - 0.25);
		vec4 b = texture2DLod(s_hsBase, st, lodBase) * u_hsApex.w;
		vec2 idb = floor(texture2DLod(s_hsIds, st, 0.0).rg * 255.0 + 0.5);
		float id = (idb.x + idb.y * 256.0) * u_hsApex.w;
		vec4 stt = texture2DLod(s_hsState, vec2((id + 0.5) / 512.0, 0.5), 0.0);
		int own = int(floor(stt.r * 255.0 / 40.0 + 0.5));
		float hl = stt.g;
		vec2 gq = vec2(uv.x * 360.0, uv.y * 180.0) / 15.0;
		vec2 g15 = abs(fract(gq - 0.5) - 0.5) / max(fwidth(gq) * k, vec2_splat(0.0008));
		float polarFade = 1.0 - smoothstep(1.12, 1.48, abs(plat));
		float grat = max((1.0 - min(g15.x, 1.0)) * polarFade, 1.0 - min(g15.y, 1.0)) * 0.20;
		float landW = b.r;
		float edge = b.b;
		float coastGlow = b.a * (1.0 - smoothstep(1.1, 1.525, abs(plat)));
		float shade = 1.0;
		vec3 fc;
		float fa;
		vec3 mapW = vec3(max(0.0, 1.0 - uMapNod - uMapNeutral), uMapNod, uMapNeutral);
		vec3 phosphor = vec3(0.59, 0.79, 1.0) * mapW.x + vec3(1.0, 0.68, 0.265) * mapW.y + vec3(0.53, 1.0, 0.80) * mapW.z;
		if (uHasSat > 0.5) {
			vec4 sat = texture2DLod(s_hsSat, st, lodSat);
			vec3 rgb = sat.rgb;
			float l = dot(rgb, vec3(0.256, 0.635, 0.109));
			float altitude = pow(clamp((l - 0.021) / 0.96, 0.0, 1.0), 0.7);
			float sun = max(0.0, dot(pv, normalize(vec3(-0.56, 0.69, 0.25))));
			float rim = pow(1.0 - clamp(pv.z, 0.0, 1.0), 4.0);
			float dry = smoothstep(0.028, 0.184, rgb.r - rgb.b);
			vec3 plains = vec3(0.018, 0.091, 0.065) + l * vec3(0.62, 1.15, 0.79);
			vec3 desert = vec3(0.134, 0.046, 0.012) + l * vec3(1.14, 0.755, 0.53);
			float snow = smoothstep(0.39, 0.72, l) * (1.0 - smoothstep(0.055, 0.22, abs(rgb.r - rgb.b)));
			float frost = smoothstep(0.98, 1.32, abs(plat));
			vec3 ice = vec3(0.035, 0.062, 0.092) + vec3(0.87, 0.89, 0.91) * l;
			vec3 reliefCol = mix(mix(plains, desert, dry), ice, max(snow, frost * 0.84));
			vec3 sea = vec3(0.018, 0.052, 0.127) + vec3(0.41, 0.71, 0.86) * coastGlow;
			vec3 gdiColSat = mix(sea, reliefCol, landW);
			float negative = 1.0 - altitude;
			vec3 redLand = mix(vec3(0.17, 0.008, 0.013), vec3(1.0, 0.165, 0.064), negative);
			vec3 cabalCol = mix(vec3(0.053, 0.009, 0.008), mix(redLand, vec3(1.0, 0.62, 0.15), smoothstep(0.71, 0.97, negative)), landW);
			vec3 legacyCol = mix(vec3(0.009, 0.037, 0.035), vec3(0.105, 0.23, 0.164) + vec3(0.65, 0.77, 0.51) * min(l, 0.6), landW);
			fc = (gdiColSat * mapW.x + cabalCol * mapW.y + legacyCol * mapW.z) * (0.28 + 0.90 * sun);
			fc += phosphor * rim * (0.10 + 0.54 * sun);
			fc += phosphor * (4.0 * landW * (1.0 - landW)) * mix(0.31, 0.51, uMapNod);
			vec3 borderCol = vec3(0.72, 0.49, 0.19) * mapW.x + vec3(0.37, 0.10, 0.063) * mapW.y + (vec3(0.46, 0.86, 0.64) * 0.32) * mapW.z;
			fc += borderCol * b.g * landW;
			// Constant 20% Tiberium crystal survey layer beneath WDT territories & borders.
			float tib = sat.a;
			if (tib > 0.01 && uTib > 0.0) {
				float core = smoothstep(0.52, 1.0, tib);
				vec3 crystal = mix(vec3(0.025, 0.81, 0.31), vec3(0.69, 1.0, 0.30), core) * (0.77 + 0.37 * negative);
				fc = mix(fc, crystal, landW * uTib * min(1.0, 1.33 * tib));
			}
			fc = mix(fc, phosphor * 0.85, b.g * (0.42 - 0.18 * (1.0 - uMono)));
			fc += phosphor * grat * (0.55 - 0.35 * (1.0 - uMono));
			float eqRing = abs(plat) / max(fwidth(plat), 0.0001);
			fc += vec3(1.0, 0.68, 0.28) * (1.0 - smoothstep(0.2, 1.35, eqRing)) * (0.42 - 0.28 * (1.0 - uMono));
			shade = 0.60 + 0.45 * sun;
			// Exact lower-hemisphere translucency mask (menu.template.html:25) so the rotor and center bullseye show through.
			float vy = clamp(css.y / 1080.0, 0.0, 1.0);
			float planetMask = vy < 0.32 ? 1.0
				: (vy < 0.42 ? mix(1.0, 0.933, (vy - 0.32) / 0.10)
				: (vy < 0.55 ? mix(0.933, 0.733, (vy - 0.42) / 0.13)
				: (vy < 0.76 ? 0.733
				: mix(0.733, 0.867, (vy - 0.76) / 0.24))));
			fa = planetMask;
		} else {
			float relief = vnoise(uv * vec2(140.0, 70.0)) * 0.65 + vnoise(uv * vec2(320.0, 160.0)) * 0.35;
			vec3 L = vec3(0.44899, 0.77825 * uApex.y - 0.43901 * uApex.z, 0.77825 * uApex.z + 0.43901 * uApex.y);
			float ndl = clamp(dot(pv, L), 0.16, 1.0);
			shade = (0.72 + 0.34 * ndl) * (0.86 + 0.24 * relief);
			fc = K(vec3(0.016, 0.034, 0.036));
			fa = mix(0.86, 0.68, smoothstep(0.30, 0.02, dz));
			if (landW > 0.2) fc = mix(fc, K(vec3(0.022, 0.044, 0.042)) * shade, landW * 0.55);
			fc += KL(vec3(0.10, 0.24, 0.20)) * grat;
			if (id <= 0.5) fc = mix(fc, KL(vec3(0.349, 0.519, 0.451)), b.g * 0.78);
			float fresnel = pow(1.0 - clamp(pv.z, 0.0, 1.0), 3.0);
			fc += K(vec3(0.22, 0.46, 0.36)) * fresnel * 0.32;
		}
		vec3 gdiCol = vec3(1.0, 0.68, 0.075) * shade;
		vec3 nodCol = vec3(1.0, 0.067, 0.052) * shade;
		// WDT uses the side pressing each front, independently of the menu theme.
		vec3 gdiConBase = vec3(0.016, 0.235, 0.145);
		vec3 gdiConStripe = vec3(0.275, 0.929, 0.506);
		vec3 gdiConEdge = vec3(0.608, 1.0, 0.741);
		vec3 nodConBase = vec3(0.471, 0.082, 0.796);
		vec3 nodConStripe = vec3(1.0, 0.188, 0.220);
		vec3 nodConEdge = vec3(1.0, 0.514, 0.475);
		bool con = own >= 3;
		bool conNod = own == 4;
		float fW = (id > 0.5 ? 1.0 : 0.0) * (1.0 - uMono);
		if (fW > 0.04) {
			vec3 baseInk = own == 1 ? gdiCol : nodCol;
			if (con) {
				// Anchor the two hatch directions to the same longitude/latitude as the territory IDs.
				// Whole cycles across the date line keep the join invisible. Average subpixel stripes at the limb.
				vec2 rate = vec2(240.0, conNod ? -120.0 : 120.0);
				float phase = abs(fract(dot(uv, rate)) - 0.5);
				float span = abs(dot(uvdx, rate)) + abs(dot(uvdy, rate));
				float aa = max(0.001, 0.5 * span);
				float stripe = 1.0 - smoothstep(0.16 - aa, 0.16 + aa, phase);
				stripe = mix(stripe, 0.32, smoothstep(0.35, 0.85, span));
				baseInk = mix(conNod ? nodConBase : gdiConBase, conNod ? nodConStripe : gdiConStripe, stripe);
			}
			float fillOpacity = con ? mix(0.72, 0.90, edge) : mix(0.28, 0.82, edge);
			fc = mix(fc, baseInk, fillOpacity * fW);
			fa = max(fa, mix(fa, 0.82 + 0.14 * edge, fW));
			if (con) fc = mix(fc, conNod ? nodConEdge : gdiConEdge, edge * 0.94 * fW);
			else fc = mix(fc, own == 1 ? vec3(1.0, 0.68, 0.075) : vec3(1.0, 0.067, 0.052), edge * 0.84 * fW);
		}
		// Campaign stage territories (CAMPAIGNMAP.TXT) rendered on the GPU in the exact WDT color scheme
		// (GDI targets: emerald/green, Nod targets: violet-purple/crimson). Zero per-frame CPU rasterization.
		if (u_hsCampBox.z > 0.0) {
			float campOp = abs(u_hsCampParams.w);
			bool campNod = u_hsCampParams.w < 0.0;
			float plonDeg = plon * 57.2957795;
			float platDeg = plat * 57.2957795;
			float dlon = fmodp(plonDeg - u_hsCampBox.x + 540.0, 360.0) - 180.0;
			vec2 cuv = vec2(dlon * u_hsCampBox.z + 0.5, (u_hsCampBox.y - platDeg) * u_hsCampBox.w + 0.5);
			if (campOp > 0.005 && cuv.x >= 0.0 && cuv.x <= 1.0 && cuv.y >= 0.0 && cuv.y <= 1.0) {
				vec4 cm = texture2DLod(s_hsCamp, cuv, 0.0);
				vec2 cid = floor(texture2DLod(s_hsCampId, cuv, 0.0).rg * 255.0 + 0.5);
				float gMask = cm.r;
				float nMask = cm.g;
				float hEdge = cm.b;
				if (gMask > 0.01) {
					float gFill = gMask * mix(0.32, 0.80, hEdge) * campOp;
					fc = mix(fc, gdiCol, gFill);
					fa = max(fa, mix(fa, 0.84, gMask * campOp));
				}
				if (nMask > 0.01) {
					float nFill = nMask * mix(0.30, 0.80, hEdge) * campOp;
					fc = mix(fc, nodCol, nFill);
					fa = max(fa, mix(fa, 0.84, nMask * campOp));
				}
				if (hEdge > 0.01) {
					vec3 hCol = gMask >= nMask ? vec3(1.0, 0.68, 0.075) : vec3(1.0, 0.067, 0.052);
					fc = mix(fc, hCol, hEdge * 0.84 * campOp);
				}
				float selSlot = u_hsCampParams.x;
				float hovSlot = u_hsCampParams.y;
				bool showAll = u_hsCampParams.z > 0.5;
				vec3 cBase = campNod ? nodConBase : gdiConBase;
				vec3 cStripe = campNod ? nodConStripe : gdiConStripe;
				vec3 cEdge = campNod ? nodConEdge : gdiConEdge;
				float tGlow = clamp(cm.a / 0.38, 0.0, 1.0);
				float tEdge = smoothstep(0.38, 0.85, cm.a);
				vec2 cRate = vec2(240.0, campNod ? -120.0 : 120.0);
				float cPhase = abs(fract(dot(uv, cRate)) - 0.5);
				float cSpan = abs(dot(uvdx, cRate)) + abs(dot(uvdy, cRate));
				float cAa = max(0.001, 0.5 * cSpan);
				float cStripeW = 1.0 - smoothstep(0.16 - cAa, 0.16 + cAa, cPhase);
				cStripeW = mix(cStripeW, 0.32, smoothstep(0.35, 0.85, cSpan));
				if (cid.x > 0.5) {
					bool fSel = selSlot > 0.5 && abs(cid.x - selSlot) < 0.5;
					bool fHov = !fSel && hovSlot > 0.5 && abs(cid.x - hovSlot) < 0.5;
					if (showAll || fSel) {
						float stripeStrength = fSel ? 1.0 : (fHov ? 0.82 : 0.45);
						vec3 tInk = mix(cBase, cStripe, cStripeW * stripeStrength);
						float fillA = fSel ? mix(0.76, 0.92, tEdge)
							: (fHov ? mix(0.58, 0.82, tEdge) : mix(0.36, 0.62, tEdge));
						fc = mix(fc, tInk, fillA * campOp);
						fa = max(fa, mix(fa, fSel ? 0.94 : (fHov ? 0.88 : 0.82), campOp));
					}
				}
				if (cid.y > 0.5 && cm.a > 0.01) {
					bool eSel = selSlot > 0.5 && abs(cid.y - selSlot) < 0.5;
					bool eHov = !eSel && hovSlot > 0.5 && abs(cid.y - hovSlot) < 0.5;
					if (showAll || eSel) {
						float glowK = eSel ? 0.52 : (eHov ? 0.34 : 0.14);
						float edgeK = eSel ? 0.96 : (eHov ? 0.86 : 0.64);
						fc = min(fc + cEdge * tGlow * glowK * campOp, vec3_splat(1.0));
						fc = mix(fc, cEdge, tEdge * edgeK * campOp);
						if (eSel) {
							fc += vec3(1.0, 0.97, 0.92) * tEdge * 0.55 * campOp;
						} else if (eHov) {
							fc += vec3(1.0, 0.97, 0.92) * tEdge * 0.28 * campOp;
						}
						fa = max(fa, mix(fa, 0.94, tEdge * campOp));
					}
				}
			}
		}
		float act = hl > 0.9 ? 1.0 : (hl > 0.3 ? 0.45 : 0.0);
		fc += vec3(1.0, 0.97, 0.92) * edge * 0.86 * act;
		float sl = 0.5 + 0.5 * cos(gl_FragCoord.y / max(k, 0.5) * 1.5707963);
		fc *= 1.0 - uScanAlpha * (0.06 + 0.06 * sl);
		fc += mix(vec3(0.96, 0.72, 0.34), vec3(1.0, 0.65, 0.27), uMapNod) * exp(-max(dz, 0.0) * 65.0) * 0.42;
		float limb = 1.0 - smoothstep(0.0, 2.1, (1.0 - sqrt(min(r2, 1.0))) * uR);
		vec3 limbCol = vec3(1.0, 0.80, 0.49) * mapW.x + vec3(1.0, 0.65, 0.27) * mapW.y + vec3(0.79, 0.87, 0.54) * mapW.z;
		fc += limbCol * limb * 0.78;
		fa = clamp(fa, 0.0, 0.96);
		float inS = step(r2, 1.0) * (dz >= -0.001 ? 1.0 : 0.0) * clamp((1.0 - sqrt(min(r2, 1.0))) * uR, 0.0, 1.0);
		fa *= inS;
		vec3 P = dc * da;
		float A = da;
		P = min(fc, vec3_splat(1.0)) * fa + P * (1.0 - fa);
		A = fa + A * (1.0 - fa);
		if (inClip && u_hsDome.w > 0.5) outc = vec4(P * uDimGlobe + outc.rgb * (1.0 - A * uDimGlobe), 1.0);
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
				outc = over(outc, cc, cov * 0.88 * u_hsStudio.w);
			}
		}
	}

	gl_FragColor = vec4(outc.rgb, 1.0);
}
