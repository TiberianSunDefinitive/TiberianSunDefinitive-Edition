$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "viewgrid.sh"

/*
 * GPU world view effects that read the picture after the sprites (gpupost.cpp, the scene list,
 * drawn with vs_glow on the scene target right after the world target, before the grade): the
 * sonic and laser waves (wave.cpp) and the MODERN_HD optical camouflage (cloak.cpp). They read
 * s_fxScene, a copy of the world target taken in the same view (after every sprite and the
 * world effects), and test depth per pixel against the world depth target as the CPU tested
 * its depth buffer ((z + 0.25) / 65535 < buffer, so a tie fails; z < 0 = no test).
 *
 * v_texcoord1.x = kind, .w = depth (z-buffer units of the world pass).
 *  0  gain:  dst * (1 + rgb), drawn with (DST_COLOR, ONE): the laser wave's red gain.
 *  1  sonic: texcoord0 = (TacticalRect.X - point.X, TacticalRect.Y - point.Y), y = WaveEC,
 *            z = column step + 1 + 3 * (row step + 1). Refract the scene along the wave.
 *            The combat pass supplies the colour of the pressure fronts.
 *  5  heat shimmer, 6 shock ring, 7 atmosphere, 8 standing bend: see their branches below.
 *  2  camouflage: texcoord0 = unit bounds top left (composite pixels), y z = its size;
 *            v_color0 = (phase, distortion strength, chromatic aberration, sweep progress).
 *            StealthEngineClass::Render_Optical_Camouflage per pixel.
 * u_fxView:  xy = the world target's top left in frame pixels, zw = TacticalRect's top left in
 *            composite pixels (the CPU effects work in composite pixels).
 * u_fxCopy:  xy = 1 / view size, zw = view size (the copy and the depth cover the view), in map pixels; the target, the
 *            copy and the depth may have several pixels to one of them (viewgrid.sh).
 * u_fxTable: xy = 1 / wave table size (R16: rows 0..299 RadiusTable, rows 300 and 301 the
 *            absolute SineTable entries 0..299 and 300..499).
 */
SAMPLER2D(s_fxScene, 0);
SAMPLER2D(s_fxDepth, 1);
SAMPLER2D(s_fxTable, 2);
SAMPLER2D(s_fxAtlas, 3);
SAMPLER2D(s_fxWorld, 5);
SAMPLER2D(s_fxAir, 6);		// The fliers' depth (gpusprite.h GpuSprite_Set_Air_Cover), of the world depth's extent; read by kind 5 alone.
uniform vec4 u_fxView;
uniform vec4 u_fxCopy;
uniform vec4 u_fxTable;		// z: 1 / sprite atlas size (kind 3).
/*
 * Kind 3, stealth silhouette refraction (gpupost.h GpuCloakLook, docs/gpu_water_stealth.md 2):
 *   [0] ripple px per strength, bend px per strength, ripple wave number, ripple speed
 *   [1] highlight, highlight per strength, blend per strength, blend max
 *   [2] sweep band half height px, sweep glow, halo px, unused
 * texcoord0 = atlas texel minus view pixel; y = w + 1024 h; z = ay + 4096 edge level (0..15);
 * colour = (phase, strength, sweep progress, ax). The atlas is the 8-bit sprite atlas: index 0
 * is empty, anything else is the object.
 */
uniform vec4 u_fxCloak[3];
/*
 * Kind 4, a building's silhouette (docs/gpu_water_stealth.md 2.1): the union of up to 16 of its
 * images. [0] = (top row of the building's drawn parts, their height, member count, unused);
 * member i: [1 + 2i] = (image top left x, y in view pixels, its place x, y in the atlas),
 * [2 + 2i] = the drawn part (x0, y0, x1, y1, view pixels, end exclusive). Colour = (phase,
 * strength, sweep progress, edge level 0..1). u_fxCloak[2].w: blend max for buildings.
 */
uniform vec4 u_fxGroup[33];
/*
 * Atmosphere (gpupost.h GpuAtmosphere, docs/gpu_lighting.md section 20), applied by Scene_At to
 * every fetch so effects drawn after the kind 7 pass keep it:
 *   [0] sky colour over noon's (luma 1), share in the darkest tones
 *   [1] sun colour over noon's (luma 1), share in the brightest tones
 *   [2] desaturate, fog veil, interference 0..1, clock (s)
 *   [3] fog colour, static share
 *   [4] row shift px, colour split px, burst seed, on (1)
 *   [5] ion storm 0..1 (0 none), its exposure gain, flash light in the sky, share of its colour on the scene
 *   [6] that flash's centre x, y (world target px), the view's top left on the map x, y (map px; fog uses it too)
 *   [7] the flash light's colour, aurora gain (0 none)
 *   [8] aurora clock (s), surge after a strike 0..1 (around [11].zw), storm darkness including precipitation and dust, share of its colour bright ground gives up at night
 *   [9] aurora curtain heading (rad), the sky's warmth (green 0 .. amber 1), activity, how much of the night it is (0 day .. 1)
 *   [10] the playable map's box in world target px: left, top, right, bottom (the aurora's light stops there)
 *   [11] aurora light as a multiple of the colour under it, as glow in the air, the surge's centre x, y (world target px)
 *   [12] the storm's colour where it is greenest (a multiply per channel at luma 1), share of the aurora's colour held back on bright ground
 *   [13] the storm's colour where it is most amber, how far toward it the colour is at the least
 *   [14] topographic fog height mix (0..1), depth bias, z pixels per lepton, fog height span (leptons)
 *   [15] moonlight added for each part of brightness the picture has (atmosphere.h MoonLiftLook), 1 over the brightness [17] ends at
 *   [16] the brightness where it begins to be less and where none is added, and the same two for how coloured a place is
 *   [17] a theatre's own storm (stormlight.h SplitLook): the light of its sky at luma 1, its share (0 none)
 *   [18] its shadow, how much of its own colour the picture gives up
 *   [19] the brightness from which on something is lit and from which on fully, gain of the light, gain of strong colours
 *   [20] coastal color-space: rich linear fog (0 off .. 1), selective vibrance, Blue->Yellow olive shift, valley fog mult
 *   [21] backlit/sunlit upper fog scatter colour (rgb), ridge fog floor
 *   [22] 3D colour-grading LUT (colorlut.h): strength (0 off .. 1), cube size (16), neon/emissive protect (0..1), world material buffer available (1)
 */
uniform vec4 u_fxAtmos[24];	// [23].xy integrated fog offset in ground-scaled screen pixels.
#ifndef FX_MUTANT_FIELD
SAMPLER2D(s_fxLut, 7);
SAMPLER2D(s_fxGeom, 8);
#endif
#ifndef FX_MUTANT
/*
 * Ground light of the Temperate and Desert environments (atmosdemo.h Ground_Params); zero draws nothing:
 *   [0] relief share (0 off), split, gap gain, patch share (0 off)
 *   [1] gap colour, unused   [2] patch colour, patch cut   [3] patch field offset x, y (noise units), 1 / patch size (px), patch gain
 */
uniform vec4 u_fxGround[4];
#endif

float Atmos_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

// "precise": every square of a grid must get the same value for a corner they share (water_common.sh Wc_Hash), or the noise
// jumps along the edge of a square, here an upright line that wanders over the map with the storm.
float Aurora_Hash(vec2 p)
{
	precise vec3 p3 = fract(vec3(p.x, p.y, p.x) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	precise float h = fract((p3.x + p3.y) * p3.z);
	return h;
}

// Value noise 0..1, one hashed knot per unit, quintic fade.
float Aurora_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	precise vec2 ib = i + vec2(1.0, 0.0);
	precise vec2 ic = i + vec2(0.0, 1.0);
	precise vec2 id = i + vec2(1.0, 1.0);
	float a = Aurora_Hash(i);
	float b = Aurora_Hash(ib);
	float c = Aurora_Hash(ic);
	float d = Aurora_Hash(id);
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// The curtain of lattice cell j at lattice position c and time t (ionaurora.h Curtain).
float Aurora_Curtain(vec2 c, vec2 j, float t)
{
	precise vec2 j2 = j + vec2(37.0, 11.0);
	precise vec2 j3 = j + vec2(71.0, 53.0);
	precise vec2 j4 = j + vec2(113.0, 29.0);
	precise vec2 j5 = j + vec2(5.0, 89.0);
	float h1 = Aurora_Hash(j);
	float h2 = Aurora_Hash(j2);
	float h3 = Aurora_Hash(j3);
	float h4 = Aurora_Hash(j4);
	float h5 = Aurora_Hash(j5);
	vec2 o = (c - (j + 0.5 + (vec2(h1, h2) - 0.5) * 0.60)) * vec2(1.10, 0.62);
	float ang = (h3 - 0.5) * 1.10;
	float ca = cos(ang);
	float sa = sin(ang);
	float u = ca * o.x + sa * o.y;
	float half_len = mix(0.30, 0.46, h4);
	float v = (-sa * o.x + ca * o.y) - (h5 - 0.5) * 1.2 * u * u / half_len;
	float d = v / mix(0.21, 0.29, fract(h4 * 7.0 + h1 * 3.0));
	d = (d > 0.0) ? d * (1.0 / 1.3) : d;
	float ends = 1.0 - smoothstep(0.0, 1.0, abs(u) / half_len);
	float life = smoothstep(0.10, 0.42, Aurora_Noise(vec2(t * (1.0 / 19.0) + h2 * 91.0, h3 * 57.0 + j.x * 0.37)));
	return exp(-d * d) * ends * life;
}

/*
 * The ion storm's aurora as a share of light at ground point g (map pixels, y doubled) and time t: short curved
 * curtains, one at most in each cell of a warped lattice, each with its own place, heading, length, width, bend and
 * life, one side fading quickly and the other slowly, with unlit ground between them. Everything is hashed from the
 * lattice cell or is value noise at unrelated scales, so nothing repeats in space or time. surge is the strike's
 * surge that reaches the point (0..1) and warm where the storm's colour is there (green 0 .. amber 1). ionaurora.h
 * Light is the same field with the same numbers (its tests cover the repeat distance, the range, the curtains'
 * length, the steadiness and the colours); change both together. wash returns the curtains alone.
 */
vec3 Aurora_Light(vec2 g, float t, float surge, float warm, out float wash)
{
	vec2 q = g * (1.0 / 960.0);
	vec2 w1 = vec2(Aurora_Noise(q * 0.47 + vec2(t * 0.006, 7.3)), Aurora_Noise(q * 0.47 + vec2(31.7, -t * 0.005))) - 0.5;
	float ca = cos(u_fxAtmos[9].x);
	float sa = sin(u_fxAtmos[9].x);
	vec2 p = vec2(ca * q.x + sa * q.y, -sa * q.x + ca * q.y) + w1 * 0.45 + vec2(t * 0.006, t * 0.016);
	// The curtains of the nine lattice cells around the point; every other row is shifted half a cell.
	float cv = p.y * (1.0 / 0.62);
	float iv = floor(cv);
	float dark = 1.0;
	for (int dj = -1; dj <= 1; dj++) {
		precise float jv = iv + float(dj);
		float cu = p.x * (1.0 / 1.10) + 0.5 * (jv - 2.0 * floor(jv * 0.5));
		float iu = floor(cu);
		for (int di = -1; di <= 1; di++) {
			precise vec2 j = vec2(iu + float(di), jv);
			dark *= 1.0 - Aurora_Curtain(vec2(cu, cv), j, t);
		}
	}
	wash = 1.0 - dark;
	// How active the sky is: a slow, large gate on rotated, warped coordinates, never shut.
	vec2 ap = vec2(0.4267 * q.x + 0.9044 * q.y, -0.9044 * q.x + 0.4267 * q.y) * 0.17 + w1 * 0.3;
	float act = clamp(mix(0.85, 1.0, smoothstep(0.14, 0.40, Aurora_Noise(ap + vec2(91.0 - t * 0.004, t * 0.003)))) * u_fxAtmos[9].z, 0.0, 1.0);

	float calm = act * wash * 0.45;
	// A green core that leans amber with the storm's warmth; amber where a curtain fades out (ionaurora.h Band_Rgb).
	float edge = 1.0 - smoothstep(0.08, 0.40, wash);
	vec3 band = mix(vec3(0.52, 0.96, 0.30), vec3(1.00, 0.74, 0.30), clamp(max(0.40 * warm, edge * (0.45 + 0.55 * warm)), 0.0, 1.0));
	// The surge's own light is amber-white.
	return band * calm + vec3(1.00, 0.90, 0.66) * (calm * 0.60 * surge + 0.10 * surge);
}

// Where the storm's colour is between green (0) and amber (1) at ground point g and time t (ionaurora.h Warmth).
float Aurora_Warmth(vec2 g, float t)
{
	vec2 h = g * (0.31 / 960.0) + vec2(60.0 + t * 0.014, 3.0 - t * 0.011);
	return clamp((Aurora_Noise(h) - 0.5) * 1.6 + u_fxAtmos[9].y, 0.0, 1.0);
}

#ifdef FX_MUTANT
#ifndef FX_MUTANT_FIELD
SAMPLER2D(s_fxMutant, 4);
#endif
/*
 * The Mutated environment's moving light (mutatedlook.h Look; zero strength draws nothing). Fields lie on the ground
 * plane (map pixels, rows doubled), so they stay on the ground as the view scrolls:
 *   [0] strength, cloud cover 0..1, edge half width, split (share of light and shade taken from the picture's tones)
 *   [1] cloud layer A offset, layer B offset (noise units)
 *   [2] gap colour, gain   [3] shade colour, depth   [4] edge colour, gain   [5] toxic colour, gain
 *   [6] toxic field offset (noise units), toxic cut, ion flicker 0..1
 *   [7] flicker colour, shaft gain   [8] shaft colour (light in the air), mid-tone gain   [9] mid-tone colour, unused
 *   [10] shaft heading on the ground plane, unused, unused   [11] 1 / size of layer A, B, toxic field, shaft tap step (px)
 */
uniform vec4 u_fxMutant[12];

vec2 Mutant_Turn(vec2 p, float c, float s)
{
	return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}

#if defined(FX_MUTANT) && !defined(FX_MUTANT_FIELD)
vec3 Mutant_Light(vec3 c, vec2 at, float lo, float hi, out float bank_n)
{
	vec2 muv = (at + 0.5) * u_fxCopy.xy;
	vec4 mf = texture2DLod(s_fxMutant, vec2(muv.x, mix(muv.y, 1.0 - muv.y, u_fxTable.w)), 0.0);
	float shade_w = lo * u_fxMutant[0].w;
	float gap_w = hi * u_fxMutant[0].w;
	vec3 one = vec3(1.0, 1.0, 1.0);
	vec3 m = mix(one, u_fxMutant[2].rgb, clamp(gap_w * u_fxMutant[2].w, 0.0, 1.5));
	float tox = mf.g * u_fxMutant[5].w * (1.0 - 0.5 * hi);
	m *= mix(one, u_fxMutant[5].rgb, clamp(tox, 0.0, 1.5));
	m *= mix(one, u_fxMutant[9].rgb, clamp((1.0 - lo - hi) * u_fxMutant[8].w, 0.0, 1.0));
	m *= mix(one, u_fxMutant[7].rgb, u_fxMutant[6].w * (0.4 + 0.6 * shade_w));
	c *= mix(one, m, u_fxMutant[0].x);
	bank_n = mf.a;
	return c;
}
#endif
#endif

// 1 inside the playable map's box, 0 past it, fading over the last 64 pixels so ground drawn past the box shows no seam.
float Atmos_In_Map(vec2 at)
{
	vec2 near = min(at - u_fxAtmos[10].xy, u_fxAtmos[10].zw - at);
	return clamp(min(near.x, near.y) / 64.0, 0.0, 1.0);
}

#ifndef FX_MUTANT_FIELD
// Trilinear 2D-strip 3D LUT lookup (256x16 for size 16: slice z spans [z*sz .. (z+1)*sz-1], half-texel inset prevents slice bleed).
vec4 Sample_Lut3D(vec3 rgb, float sz)
{
	vec3 c = clamp(rgb, 0.0, 1.0);
	float z = c.b * (sz - 1.0);
	float z0 = floor(z);
	float z1 = min(z0 + 1.0, sz - 1.0);
	float fz = z - z0;
	float inv_sz = 1.0 / max(sz, 1.0);
	float u_in = (c.r * (sz - 1.0) + 0.5) * inv_sz;
	float v = (c.g * (sz - 1.0) + 0.5) * inv_sz;
	vec4 s0 = texture2DLod(s_fxLut, vec2((z0 + u_in) * inv_sz, v), 0.0);
	vec4 s1 = texture2DLod(s_fxLut, vec2((z1 + u_in) * inv_sz, v), 0.0);
	return mix(s0, s1, fz);
}
#endif

#ifndef FX_MUTANT_FIELD
float Fog_Key(vec2 at)
{
	vec2 p = Grid_Inside(at, u_fxCopy.zw);
	// Past the view's edge the edge pixel's height stands in.
	return texture2DLod(s_fxDepth, (p + 0.5) * u_fxCopy.xy, 0.0).r * 65535.0 + floor(p.y + 0.5) - floor(at.y + 0.5);
}
#define GROUND_KEY(at) Fog_Key(at)
#include "ground_rise.sh"

// Leptons over the lowest level, -1 where nothing was drawn.
float Fog_Height(vec2 at)
{
	if (Fog_Key(at) >= 65534.5) return -1.0;
	return max(Ground_Rise(at, 32768.0 + u_fxAtmos[14].y), 0.0) / max(u_fxAtmos[14].z, 0.0001);
}


vec3 Atmos(vec3 c, vec2 at)
{
	if (u_fxAtmos[4].w < 0.5) {
		return c;
	}
	float w_ground = 1.0;
	float w_env_grade = 1.0;
	if (u_fxAtmos[22].w > 0.5) {
		vec2 uv = (at + 0.5) * u_fxCopy.xy;
		uv.y = mix(uv.y, 1.0 - uv.y, u_fxTable.w);
		// gpumaterial.h: top 3 bits are the material. Class-5 marks above 160 are meshes.
		float mark = floor(texture2DLod(s_fxGeom, uv, 0.0).a * 255.0 + 0.5);
		float mat_id = floor(mark / 32.0);
		bool mesh = mat_id == 5.0 && mark > 160.5;
		// World alpha 1..6 denotes water, ice, pavement or a bridge, never unit coverage.
		float world_a = texture2DLod(s_fxWorld, uv, 0.0).a * 255.0;
		bool unit_px = world_a > 6.5;
		if (mat_id == 3.0) {
			w_env_grade = 0.15; // Infantry.
		} else if (mat_id == 5.0) {
			w_env_grade = (mesh && !unit_px) ? 0.45 : 0.22; // Buildings share the vehicle class.
		} else if (unit_px) {
			// Per-object sprites normally leave the underlying material intact. Class 6
			// with coverage is a unit, without coverage it is a building animation.
			w_env_grade = (mat_id == 6.0 || abs(world_a - 204.0) < 0.5) ? 0.22 : 0.15;
		} else if (mat_id == 2.0 || mat_id == 4.0 || mat_id == 6.0) {
			w_env_grade = 0.45;
		}
		w_ground = (w_env_grade == 1.0) ? 1.0 : 0.0;
		if (mesh) {
			// The material pass measured what was drawn over this mesh.
			// Opaque water and smoke must keep one grade across its outline.
			// The low bit distinguishes a bridge (at most 14) from the rest.
			float over = floor((mark - 161.0) * 0.5);
			w_ground = smoothstep(5.0, 14.0, over);
			w_env_grade = mix(w_env_grade, 1.0, w_ground);
		}
	}
	float storm_override = smoothstep(0.65, 1.0, max(u_fxAtmos[5].x, u_fxAtmos[8].z));
	float env_grade = mix(w_env_grade, 1.0, storm_override);
	float desaturate = u_fxAtmos[2].x * env_grade;
	float bank_n = -1.0;
#ifdef FX_MUTANT
	vec3 c0 = c;
	float lum0 = dot(c0, vec3(0.299, 0.587, 0.114));
	float g_exc = c0.g - max(c0.r, c0.b);
	float b_exc = c0.b - max(c0.r, c0.g);
	float tib_prot = clamp(
		smoothstep(0.08, 0.21, g_exc) * smoothstep(0.22, 0.44, lum0) +
		smoothstep(0.06, 0.18, b_exc) * smoothstep(0.18, 0.40, lum0),
		0.0, 1.0);
	float vein_prot = smoothstep(0.14, 0.28, c0.r - c0.g) * smoothstep(0.24, 0.42, c0.r - c0.b);

	// Option B (Red Zone: Rust & Ash) graded across actual TS terrain luminance (0.15..0.41) so sunlit ground
	// receives the full scorching rust-amber sun grade while cliff/cloud shadows stay cool slate-umber.
	float mut_k = clamp(u_fxMutant[0].x, 0.0, 1.0);
	float day_k = clamp(1.0 - u_fxAtmos[9].w, 0.0, 1.0);
	float sun_m = smoothstep(0.15, 0.41, lum0);
	float shad_m = 1.0 - sun_m;
	vec3 gs = u_fxAtmos[1].rgb / max(dot(u_fxAtmos[1].rgb, vec3(0.299, 0.587, 0.114)), 0.1);
	vec3 gk = u_fxAtmos[0].rgb / max(dot(u_fxAtmos[0].rgb, vec3(0.299, 0.587, 0.114)), 0.1);
	float rel_exp = mix(1.0, mix(0.86, 1.10, sun_m), day_k);
	vec3 graded = c0 * rel_exp * (sun_m * gs + shad_m * gk);
	graded = mix(graded, c0, 0.74 * tib_prot);
	float grade_w = w_ground * clamp(max(u_fxAtmos[0].w, mut_k), 0.0, 1.0);
	c = mix(c0, graded, grade_w);

	float lum = dot(c, vec3(0.299, 0.587, 0.114));
	float desat_k = desaturate * (1.0 - 0.84 * tib_prot) * (1.0 - 0.65 * vein_prot);
	c = mix(c, vec3(lum, lum, lum), desat_k);

	float lo = 1.0 - smoothstep(0.0, 0.30, lum0);
	float hi = smoothstep(0.45, 0.90, lum0);
	if (mut_k > 0.0) {
		vec3 lit = Mutant_Light(c, at, lo, hi, bank_n);
		c = mix(c, lit + c0 * (0.09 * tib_prot * mut_k * day_k), w_ground);
	}
#else
	float rel_k = u_fxGround[0].x * w_ground;
	if (rel_k > 0.0) {
		// Relief: the Mutated program's split grade and gap light in the environment's colours (FX_MUTANT above).
		vec3 c0 = c;
		float lum0 = dot(c0, vec3(0.299, 0.587, 0.114));
		float g_exc = c0.g - max(c0.r, c0.b);
		float b_exc = c0.b - max(c0.r, c0.g);
		float tib_prot = clamp(smoothstep(0.08, 0.21, g_exc) * smoothstep(0.22, 0.44, lum0) + smoothstep(0.06, 0.18, b_exc) * smoothstep(0.18, 0.40, lum0), 0.0, 1.0);
		float vein_prot = smoothstep(0.14, 0.28, c0.r - c0.g) * smoothstep(0.24, 0.42, c0.r - c0.b);
		float day_k = clamp(1.0 - u_fxAtmos[9].w, 0.0, 1.0);
		float sun_m = smoothstep(0.15, 0.41, lum0);
		vec3 gs = u_fxAtmos[1].rgb / max(dot(u_fxAtmos[1].rgb, vec3(0.299, 0.587, 0.114)), 0.1);
		vec3 gk = u_fxAtmos[0].rgb / max(dot(u_fxAtmos[0].rgb, vec3(0.299, 0.587, 0.114)), 0.1);
		vec3 graded = c0 * mix(1.0, mix(0.86, 1.10, sun_m), day_k) * (sun_m * gs + (1.0 - sun_m) * gk);
		graded = mix(graded, c0, 0.74 * tib_prot);
		c = mix(c0, graded, clamp(max(u_fxAtmos[0].w, rel_k), 0.0, 1.0));
		float lum = dot(c, vec3(0.299, 0.587, 0.114));
		c = mix(c, vec3(lum, lum, lum), desaturate * (1.0 - 0.84 * tib_prot) * (1.0 - 0.65 * vein_prot));
		float hi0 = smoothstep(0.45, 0.90, lum0);
		vec3 m = mix(vec3(1.0, 1.0, 1.0), u_fxGround[1].rgb, clamp(hi0 * u_fxGround[0].y * u_fxGround[0].z, 0.0, 1.5));
		c *= mix(vec3(1.0, 1.0, 1.0), m, rel_k);
		c += c0 * (0.09 * tib_prot * rel_k * day_k);
	} else {
		float lum = dot(c, vec3(0.299, 0.587, 0.114));
		c = mix(c, vec3(lum, lum, lum), desaturate);
		float lo = 1.0 - smoothstep(0.0, 0.30, lum);
		float hi = smoothstep(0.55, 1.0, lum) * (1.0 - 0.65 * smoothstep(0.72, 0.96, lum));
		c *= mix(vec3(1.0, 1.0, 1.0), u_fxAtmos[0].rgb, lo * u_fxAtmos[0].w);
		c *= mix(vec3(1.0, 1.0, 1.0), u_fxAtmos[1].rgb, hi * u_fxAtmos[1].w);
	}
	if (w_ground * u_fxGround[0].w > 0.0) {
		// Patches: still patches of ground colour where the map's seed puts them, with their own share.
		vec2 pg = (at + u_fxAtmos[6].zw) * vec2(1.0, 2.0) * u_fxGround[3].z + u_fxGround[3].xy;
		float pn = Aurora_Noise(vec2(pg.x * 0.951 - pg.y * 0.309, pg.x * 0.309 + pg.y * 0.951));
		float pl = dot(c, vec3(0.299, 0.587, 0.114));
		float tox = smoothstep(u_fxGround[2].w, u_fxGround[2].w + 0.18, pn) * u_fxGround[3].w * (1.0 - 0.5 * smoothstep(0.45, 0.90, pl));
		c *= mix(vec3(1.0, 1.0, 1.0), mix(vec3(1.0, 1.0, 1.0), u_fxGround[2].rgb, clamp(tox, 0.0, 1.5)), u_fxGround[0].w);
	}
	float pnw_rich = u_fxAtmos[20].x;
	float pnw_tib = 0.0;
	if (pnw_rich > 0.0) {
		float pnw_lum = dot(c, vec3(0.299, 0.587, 0.114));
		float pnw_hi = max(c.r, max(c.g, c.b));
		float pnw_lo = min(c.r, min(c.g, c.b));
		float pnw_sat = pnw_hi - pnw_lo;
		pnw_tib = clamp(
			smoothstep(0.08, 0.21, c.g - max(c.r, c.b)) * smoothstep(0.22, 0.44, pnw_lum) +
			smoothstep(0.06, 0.18, c.b - max(c.r, c.g)) * smoothstep(0.16, 0.38, pnw_lum),
			0.0, 1.0);
		float pnw_keep = clamp(pnw_tib + smoothstep(0.32, 0.54, pnw_sat) * 0.65, 0.0, 1.0);
		vec3 clin = c * c;
		// A quadratic onset keeps the slope continuous through the linear-light knee.
		vec3 over = max(clin - vec3_splat(0.90), vec3_splat(0.0));
		clin -= over * over * (0.28 * pnw_rich * (1.0 - 0.70 * pnw_tib)) / (vec3_splat(0.10) + over);
		float vib = u_fxAtmos[20].y * pnw_rich;
		if (abs(vib) > 0.001) {
			float llin = dot(clin, vec3(0.2126, 0.7152, 0.0722));
			float chroma_room = (vib > 0.0) ? (1.0 - smoothstep(0.18, 0.55, pnw_sat)) * (1.0 - pnw_keep) : (1.0 - 0.85 * pnw_tib);
			clin = max(mix(vec3(llin, llin, llin), clin, 1.0 + vib * chroma_room), vec3(0.0, 0.0, 0.0));
		}
		float olive = u_fxAtmos[20].z * pnw_rich * w_ground;
		if (olive > 0.001) {
			float mid_w = smoothstep(0.05, 0.25, pnw_lum) * (1.0 - smoothstep(0.60, 0.90, pnw_lum)) * (1.0 - pnw_keep);
			clin *= mix(vec3(1.0, 1.0, 1.0), vec3(1.06, 1.03, 0.82), olive * 0.55 * mid_w);
		}
		c = sqrt(max(clin, vec3(0.0, 0.0, 0.0)));
	}
	if (u_fxAtmos[15].g > 0.0) {
		float moon_l = dot(c, vec3(0.299, 0.587, 0.114));
		float moon_c = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
		c += u_fxAtmos[15].rgb * (min(moon_l, u_fxAtmos[16].x) * clamp((u_fxAtmos[16].y - moon_l) / (u_fxAtmos[16].y - u_fxAtmos[16].x), 0.0, 1.0)
			* (1.0 - smoothstep(u_fxAtmos[16].z, u_fxAtmos[16].w, moon_c)));
	}
#endif
	if (u_fxAtmos[2].y > 0.0) {
		// Banks drifting slowly over the map: fixed to the ground, without a period.
		float n = bank_n;
		if (n < 0.0) {
			vec2 drift = u_fxAtmos[23].xy;
			vec2 fg = (at + u_fxAtmos[6].zw) * vec2(1.0, 2.0);
			n = 0.6 * Aurora_Noise((fg - drift) / 1400.0) + 0.4 * Aurora_Noise((fg - drift * 0.64) / 610.0 + vec2(23.0, 0.0));
		}
#ifdef FX_MUTANT
		float haze_mod = mix(0.95, 1.05, n);
		float h_k = 0.0;
#else
		float haze_mod = mix(mix(0.7, 1.2, n), mix(0.65, 1.32, n), pnw_rich);
		float h_k = 0.0;
#endif
		if (u_fxAtmos[14].x > 0.0 && u_fxAtmos[14].z > 0.0001) {
			float h_lep = Fog_Height(at);
			if (h_lep >= 0.0) {
				h_k = clamp(h_lep / max(u_fxAtmos[14].w, 1.0), 0.0, 1.0);
#ifndef FX_MUTANT
				float h_lo = mix(1.30, u_fxAtmos[20].w, pnw_rich);
				float h_hi = mix(0.45, u_fxAtmos[21].w, pnw_rich);
				haze_mod *= mix(1.0, mix(h_lo, h_hi, h_k), u_fxAtmos[14].x);
#else
				haze_mod *= mix(1.0, mix(1.30, 0.45, h_k), u_fxAtmos[14].x);
#endif
			}
		}
		vec3 plain_fog = mix(c, u_fxAtmos[3].rgb, clamp(u_fxAtmos[2].y * haze_mod, 0.0, 0.62));
#ifndef FX_MUTANT
		if (pnw_rich > 0.0) {
			float f_lum = dot(c, vec3(0.299, 0.587, 0.114));
			float f_hi = max(c.r, max(c.g, c.b));
			float f_sat = f_hi - min(c.r, min(c.g, c.b));
			float neon_punch = smoothstep(0.22, 0.50, f_sat) * smoothstep(0.28, 0.62, f_hi) * u_fxAtmos[22].z;
			float em_punch = clamp(pnw_tib + smoothstep(0.68, 0.94, f_lum) * smoothstep(0.18, 0.45, f_sat) + neon_punch * 0.85, 0.0, 1.0);
			float punch_share = mix(0.45, 0.68, u_fxAtmos[22].z);
			float density = clamp(u_fxAtmos[2].y * haze_mod, 0.0, 0.62) * (1.0 - punch_share * em_punch);
			float scatter_k = clamp(0.55 * h_k + 0.45 * smoothstep(0.22, 0.65, f_lum), 0.0, 1.0);
			vec3 fog_col = mix(u_fxAtmos[3].rgb, u_fxAtmos[21].rgb, scatter_k);
			float trans = exp(-density * 1.35);
			plain_fog = mix(plain_fog, sqrt(max(c * c * trans + fog_col * fog_col * (1.0 - trans), vec3(0.0, 0.0, 0.0))), pnw_rich);
		}
#endif
		// The air in front of a house or a tree is as thick as in front of the ground beside it.
		c = plain_fog;
	}
	if (u_fxAtmos[5].x > 0.0) {
		/*
		 * Ion storm. One even exposure over the view sets how dark the storm is: above 1 it lifts the dark and
		 * middle tones, bright ground a little less, and leaves 1 at 1, so lights and Tiberium keep their place over
		 * the ground (ionaurora.h Expose). Firelight takes none of the gain above 1 (ionaurora.h Fire_Hold). Then the
		 * storm's colour, a multiply between green and amber that drifts over the map and in time (ionaurora.h Grade).
		 */
		float gain = u_fxAtmos[5].y;
		vec2 g = (at + u_fxAtmos[6].zw) * vec2(1.0, 2.0);
		float warm = Aurora_Warmth(g, u_fxAtmos[8].x);
		if (gain > 1.0) {
			gain = mix(gain, 1.0, smoothstep(0.35, 0.65, c.r) * smoothstep(0.22, 0.45, c.r - c.b));
			float g2 = gain * gain;
			vec3 c2 = c * c;
			c = c * gain / sqrt(sqrt(vec3(1.0, 1.0, 1.0) + (g2 * g2 - 1.0) * c2 * c2));
		} else {
			c *= gain;
		}
		vec3 storm_rgb = mix(u_fxAtmos[12].rgb, u_fxAtmos[13].rgb, mix(u_fxAtmos[13].w, 1.0, warm));
		c *= mix(vec3(1.0, 1.0, 1.0), storm_rgb, u_fxAtmos[5].w);
		if (u_fxAtmos[17].w > 0.0) {
			// Crystals and the colours of the houses are stronger than any plant's: they keep theirs.
			float sl = dot(c, vec3(0.299, 0.587, 0.114));
			float hi_c = max(c.r, max(c.g, c.b));
			float strong = smoothstep(0.08, 0.21, c.g - max(c.r, c.b)) * smoothstep(0.22, 0.44, sl) + smoothstep(0.10, 0.20, c.b - max(c.r, c.g)) * smoothstep(0.12, 0.30, sl)
				+ smoothstep(0.30, 0.50, hi_c - min(c.r, min(c.g, c.b)));
			float lit = smoothstep(u_fxAtmos[19].x, u_fxAtmos[19].y, sl);
			float held = sl * u_fxAtmos[19].z * u_fxAtmos[15].w;
			held *= held;
			vec3 parted = mix(c, vec3(sl, sl, sl), u_fxAtmos[18].w) * mix(u_fxAtmos[18].rgb, u_fxAtmos[17].rgb * (u_fxAtmos[19].z / sqrt(sqrt(1.0 + held * held))), lit);
			c = mix(c, mix(parted, c * u_fxAtmos[19].w, clamp(strong, 0.0, 1.0)), u_fxAtmos[17].w);
		}
		float inside = Atmos_In_Map(at);
		if (inside > 0.0 && (u_fxAtmos[7].w > 0.0 || u_fxAtmos[5].z > 0.0)) {
			// The aurora and the flash in the sky are light on what is there: mostly a multiple of the picture's own colour.
			float storm_lum = dot(c, vec3(0.299, 0.587, 0.114));
			// At night snow is no brighter than middle ground by day, so ground counts as bright from a lower level (ionaurora.h Night_Bright).
			float bright = smoothstep(mix(0.20, 0.10, u_fxAtmos[9].w), mix(0.60, 0.40, u_fxAtmos[9].w), storm_lum);
			float wash = 0.0;
			// The surge after a strike reaches the ground around where the bolt landed (ionaurora.h Surge_Local).
			vec2 sd = (at - u_fxAtmos[11].zw) * vec2(1.0, 2.0) * (1.0 / 1200.0);
			float surge = u_fxAtmos[8].y * exp(-dot(sd, sd));
			vec3 light = Aurora_Light(g, u_fxAtmos[8].x, surge, warm, wash) * u_fxAtmos[7].w;
			light = mix(light, u_fxAtmos[17].rgb * dot(light, vec3(0.299, 0.587, 0.114)), u_fxAtmos[17].w);
			if (u_fxAtmos[5].z > 0.0) {
				vec2 d = (at - u_fxAtmos[6].xy) * vec2(1.0, 2.0) / 600.0;
				light += u_fxAtmos[7].rgb * (0.30 * u_fxAtmos[5].z * exp(-2.0 * dot(d, d)) * (0.5 + 0.5 * wash));
			}
			// Bright ground would show the light's colour in full (lime snow) and blow out: there it goes toward its own grey and is held back (ionaurora.h Light_Taken).
			float grey = dot(light, vec3(0.299, 0.587, 0.114));
			light = mix(light, vec3(grey, grey, grey), u_fxAtmos[12].w * bright) * (1.0 - mix(0.40, 0.85, smoothstep(0.60, 0.90, storm_lum)) * bright) * inside;
			// Under the light at night, bright ground gives up part of its own colour: a green light on the moon's blue snow is teal (ionaurora.h Neutral).
			c = mix(c, vec3(storm_lum, storm_lum, storm_lum), u_fxAtmos[8].w * bright * clamp(grey * 4.0, 0.0, 1.0));
			c += (c * u_fxAtmos[11].x + vec3(u_fxAtmos[11].y, u_fxAtmos[11].y, u_fxAtmos[11].y)) * light;
		}
	} else if (u_fxAtmos[5].z > 0.0) {
		float inside = Atmos_In_Map(at);
		if (inside > 0.0) {
			vec2 d = (at - u_fxAtmos[6].xy) * vec2(1.0, 2.0) / 620.0;
			float glow = 0.24 * u_fxAtmos[5].z * exp(-1.8 * dot(d, d)) * inside;
			c += (c * 0.65 + vec3(0.18, 0.18, 0.18)) * u_fxAtmos[7].rgb * glow;
		}
	}
	float lut_k = u_fxAtmos[22].x * env_grade;
	if (lut_k > 0.001) {
		vec4 lut_c = Sample_Lut3D(c, u_fxAtmos[22].y);
		// Strip alpha is dry coverage. Only ground takes the wet-asphalt tint.
		float asphalt = (1.0 - lut_c.a) * w_ground;
		c = mix(c, lut_c.rgb * (vec3_splat(1.0) - vec3(0.060, 0.045, 0.012) * asphalt), lut_k);
	}
#ifdef FX_MUTANT
	float dither_k = lut_k;
#else
	float dither_k = max(pnw_rich, lut_k);
#endif
	if (dither_k > 0.0) {
		float dn = dither_k * (fract(52.9829189 * fract(dot(Grid_Index(at), vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
		c = max(c + vec3(dn, dn, dn), vec3(0.0, 0.0, 0.0));
	}
	return min(c, vec3(1.0, 1.0, 1.0));
}

float Atlas_Cover(vec2 t, vec4 box)
{
	vec2 q = t + 0.5;
	if (q.x < box.x || q.y < box.y || q.x >= box.z || q.y >= box.w) {
		return 0.0;
	}
	float idx = texture2DLod(s_fxAtlas, (t + 0.5) * u_fxTable.z, 0.0).r;
	return (idx > 0.5 / 255.0) ? 1.0 : 0.0;
}

float Group_Cover(vec2 p)
{
	float c = 0.0;
	float n = u_fxGroup[0].z;
	for (int i = 0; i < 16; ++i) {
		if (float(i) < n && c < 0.5) {
			vec4 m0 = u_fxGroup[1 + i * 2];
			vec4 m1 = u_fxGroup[2 + i * 2];
			vec2 q = p + 0.5;
			if (q.x >= m1.x && q.y >= m1.y && q.x < m1.z && q.y < m1.w) {
				vec2 t = m0.zw + (p - m0.xy);
				float idx = texture2DLod(s_fxAtlas, (t + 0.5) * u_fxTable.z, 0.0).r;
				c = (idx > 0.5 / 255.0) ? 1.0 : 0.0;
			}
		}
	}
	return c;
}

vec3 Scene_At(vec2 at)
{
	return Atmos(texture2DLod(s_fxScene, (at + 0.5) * u_fxCopy.xy, 0.0).rgb, at);
}

/*
 * Silhouette refraction shared by kinds 3 (one image) and 4 (a building): the field and its
 * inward gradient from five coverage taps, the ripple and edge bend, a one pixel fringe, the
 * edge highlight and the (de)cloak sweep band from top over height ih.
 */
vec4 Refract(vec2 at, float c0, float cl, float cr, float cu, float cd, float phase, float strength, float sweep, float edge01, float top, float ih, float blend_max)
{
	float field = (2.0 * c0 + cl + cr + cu + cd) / 6.0;
	vec2 grad = vec2(cr - cl, cd - cu) * 0.5;	// Points into the object.

	float k = u_fxCloak[0].z;
	float sp = phase * u_fxCloak[0].w;
	vec2 ripple = vec2(
		sin(at.y * k + sp) * cos(at.x * k * 0.37 - sp * 0.5),
		cos(at.x * k + sp * 0.8) * sin(at.y * k * 0.41 + sp * 0.6));
	vec2 disp = (ripple * u_fxCloak[0].x + grad * u_fxCloak[0].y) * strength * field;
	vec2 s = Grid_Inside(at + Grid_Step(disp), u_fxCopy.zw);
	vec3 base = Scene_At(at);
	vec3 bent = Scene_At(s);
	// A one pixel colour fringe across the edge, as light splits at a lens rim.
	vec2 fr = Grid_Inside(s + grad * 2.0, u_fxCopy.zw);
	vec2 fb = Grid_Inside(s - grad * 2.0, u_fxCopy.zw);
	bent.r = Scene_At(fr).r;
	bent.b = Scene_At(fb).b;

	float edge_mask = clamp(length(grad) * 1.6, 0.0, 1.0);
	float edge_gain = min(min(strength * u_fxCloak[1].y, 1.0) * edge01 * 2.0, 0.95);
	float base_luma = dot(base, vec3(0.299, 0.587, 0.114));
	float snow_k = smoothstep(0.50, 0.82, base_luma);
	if (snow_k > 0.0) {
		float wave_mod = clamp(strength * 14.0, 0.0, 1.0) * snow_k;
		bent *= mix(vec3(1.0, 1.0, 1.0), vec3(0.87, 0.94, 1.0) + vec3(-0.055, -0.025, 0.025) * (ripple.x + ripple.y), wave_mod);
	}
	float pulse = 0.65 + 0.35 * sin(phase * 1.7 + (at.x + at.y) * 0.12);
	float outer_w = 1.0 - 0.70 * c0 * snow_k;
	vec3 glow = vec3(0.55, 0.85, 1.0) * (u_fxCloak[1].x * edge_gain * edge_mask * pulse * outer_w);

	float sweep_e = 0.0;
	vec3 sweep_col = vec3(0.22, 0.88, 1.0);
	if (sweep > 0.005 && sweep < 0.995) {
		float band = top + sweep * ih;
		float d = (at.y - band) / max(u_fxCloak[2].x, 1.0);
		sweep_e = max(1.0 - abs(d), 0.0);
		sweep_e = sweep_e * sweep_e * (3.0 - 2.0 * sweep_e) * field;
		sweep_col = mix(vec3(0.22, 0.88, 1.0), vec3(0.6, 0.3, 0.96), clamp(0.5 + d * 0.5, 0.0, 1.0));
		glow += sweep_col * (u_fxCloak[2].y * sweep_e);
	}

	float blend = clamp(strength * u_fxCloak[1].z, 0.0, blend_max) * field;
	blend = max(blend, sweep_e * 0.6);
	vec3 outc = mix(base, bent, blend);
	// Dual-polarity Fresnel interference rim: darken inner edge slightly before adding outer cyan specular highlight.
	float inner_rim = edge_gain * edge_mask * mix(0.45, 1.0, c0);
	vec3 rim_absorb = mix(vec3(0.22, 0.22, 0.22), vec3(0.38, 0.25, 0.14), snow_k);
	outc *= max(vec3(1.0, 1.0, 1.0) - rim_absorb * inner_rim, vec3(0.0, 0.0, 0.0));
	if (sweep_e > 0.0 && snow_k > 0.0) {
		outc = mix(outc, sweep_col * 0.82, sweep_e * 0.42 * snow_k);
	}
	outc += glow;
	return vec4(min(outc, vec3(1.0, 1.0, 1.0)), 1.0);
}
#endif

#ifdef FX_MUTANT_FIELD
void main()
{
	vec2 at = v_texcoord0 - 0.5;
	vec2 g = (at + u_fxAtmos[6].zw) * vec2(1.0, 2.0);
	float cloud = 0.0;
	float tox_m = 0.0;
	if (u_fxMutant[5].w > 0.0) {
		float tox = Aurora_Noise(Mutant_Turn(g * u_fxMutant[11].z + u_fxMutant[6].xy, 0.951, 0.309));
		tox_m = smoothstep(u_fxMutant[6].z, u_fxMutant[6].z + 0.18, tox);
	}
	float shaft_sq = 0.0;
	float bank_n = 0.0;
	if (u_fxAtmos[2].y > 0.0) {
		vec2 drift = u_fxAtmos[23].xy;
		bank_n = 0.6 * Aurora_Noise((g - drift) / 1400.0)
			+ 0.4 * Aurora_Noise((g - drift * 0.64) / 610.0 + vec2(23.0, 0.0));
	}
	gl_FragColor = vec4(cloud, tox_m, shaft_sq, bank_n);
}
#else
float Table_At(vec2 at)
{
	return floor(texture2DLod(s_fxTable, (at + 0.5) * u_fxTable.xy, 0.0).r * 65535.0 + 0.5);
}

void main()
{
	float kind = v_texcoord1.x;
	vec2 px = Grid_Px(gl_FragCoord.xy) - u_fxView.xy;		// In the world target (view), map pixels.
	if (px.x < 0.0 || px.y < 0.0 || px.x >= u_fxCopy.z || px.y >= u_fxCopy.w) {
		discard;
	}
	vec2 at = px - 0.5;
	if (v_texcoord1.w >= 0.0) {
		float buffer_z = texture2DLod(s_fxDepth, (at + 0.5) * u_fxCopy.xy, 0.0).r;
		if (!((floor(v_texcoord1.w + 0.5) + 0.25) / 65535.0 < buffer_z)) {
			discard;
		}
	}

	if (kind < 0.5) {
		gl_FragColor = vec4(v_color0.rgb, 1.0);
		return;
	}

	if (kind < 1.5) {
		// RadiusTable[ypos][xx] read as the flat array the CPU indexes (a column past 299 runs on
		// into the next rows); SineTable[WaveEC + radius].
		vec2 cell = Grid_Cell(at);		// The wave's table has one entry per map pixel.
		float xx = abs(cell.x + v_texcoord0.x);
		float ypos = abs(cell.y + v_texcoord0.y);
		float fidx = min(ypos * 300.0 + xx, 89999.0);
		float row = floor(fidx / 300.0);
		float radius = Table_At(vec2(fidx - row * 300.0, row));
		float si = min(v_texcoord1.y + radius, 499.0);
		float amp = (si < 300.0) ? Table_At(vec2(si, 300.0)) : Table_At(vec2(si - 300.0, 301.0));
		amp = min(amp, 12.0);
		float count = (amp < 1.5) ? 0.0 : ((amp < 6.5) ? 1.0 : ((amp < 9.5) ? 2.0 : 3.0));
		float code = floor(v_texcoord1.z + 0.5);
		float rstep = floor(code / 3.0) - 1.0;
		float cstep = code - (rstep + 1.0) * 3.0 - 1.0;
		vec2 src = at + count * vec2(cstep, rstep);
		vec3 c = Scene_At(at);
		vec2 src_px = src + 0.5;
		if (src_px.x >= 0.0 && src_px.y >= 0.0 && src_px.x < u_fxCopy.z && src_px.y < u_fxCopy.w) {
			c = Scene_At(src);
		}
		gl_FragColor = vec4(c, 1.0);
		return;
	}

	if (kind > 7.5) {
		// Standing bend (gpupost.h GpuPost_Fx_Scene_Bend_Quad): a piece of an explosion's 3D pressure shell refracts the
		// picture behind it along colour.rg with an N-wave shock profile (compressive push at the leading Mach front,
		// rarefaction pull behind it, modulated by per-vertex lobe weight and turbulent air pockets).
		// texcoord0.y = radial shell 0 (trailing rarefaction) .. 1 (leading Mach front), texcoord1.y = strength (pixels), z = seed.
		float hgt = clamp(v_texcoord0.y, 0.0, 1.0);
		float mag = clamp(length(v_color0.rg), 0.0, 1.5);
		if (mag <= 0.02) {
			discard;
		}
		vec2 dir = v_color0.rg / max(mag, 0.001);
		float lead_push = exp(-pow((hgt - 0.76) / 0.16, 2.0)) * (1.0 - smoothstep(0.90, 1.0, hgt));
		float rare_pull = -0.46 * exp(-pow((hgt - 0.30) / 0.20, 2.0)) * smoothstep(0.0, 0.14, hgt);
		float prof = lead_push + rare_pull;
		float sd = v_texcoord1.z;
		float turb = 0.55 + 0.75 * Aurora_Noise(at * 0.085 + vec2(sd * 37.0, sd * 19.0));
		// A foreshortened front can be narrower than its displacement.
		// Keep the steep side of the push (peak slope about 5.4) from
		// folding the bright interior back across the unlit ground.
		float n = Grid_Density();
		float slope = abs(dot(dir, vec2(dFdx(hgt), dFdy(hgt)))) * n;
		float bend = min(mag * turb * v_texcoord1.y, 0.13 / max(slope, 0.001));
		vec2 move = -dir * (prof * bend * n);
		vec2 src = at + floor(move) / n;
		vec2 f = fract(move);
		// The shared scene sampler is point filtered. Interpolate just
		// this moving front before applying the atmosphere once.
		vec2 uv = (src + 0.5) * u_fxCopy.xy;
		vec2 step_uv = u_fxCopy.xy / n;
		vec3 a = texture2DLod(s_fxScene, uv, 0.0).rgb;
		vec3 b = texture2DLod(s_fxScene, uv + vec2(step_uv.x, 0.0), 0.0).rgb;
		vec3 c = texture2DLod(s_fxScene, uv + vec2(0.0, step_uv.y), 0.0).rgb;
		vec3 d = texture2DLod(s_fxScene, uv + step_uv, 0.0).rgb;
		gl_FragColor = vec4(Atmos(mix(mix(a, b, f.x), mix(c, d, f.x), f.y), at + move / n), 1.0);
		return;
	}

	if (kind > 6.5) {
		// Atmosphere over the whole view, with an ion storm's interference: some bands of rows
		// shift sideways, the colours split and static crackles while a burst lasts.
		float burst = u_fxAtmos[2].z;
		vec2 src = at;
		bool shifted = false;
		if (burst > 0.0) {
			float band = floor(Grid_Cell(at).y / 3.0);
			float r = Atmos_Hash(vec2(band, u_fxAtmos[4].z));
			shifted = r < 0.35;
			float shift = (r < 0.35) ? (Atmos_Hash(vec2(band + 7.0, u_fxAtmos[4].z)) - 0.5) * 2.0 * u_fxAtmos[4].x * burst : 0.0;
			src = Grid_Inside(at + Grid_Step(vec2(shift, 0.0)), u_fxCopy.zw);
		}
		vec3 c = Scene_At(src);
		if (burst > 0.0) {
			float split = floor(u_fxAtmos[4].y * burst + 0.5);
			if (split > 0.0 && shifted) {
				c.r = Scene_At(Grid_Inside(src + vec2(split, 0.0), u_fxCopy.zw)).r;
				c.b = Scene_At(Grid_Inside(src - vec2(split, 0.0), u_fxCopy.zw)).b;
			}
			// Static in proportion to the picture, so it is no bright grain over dark ground.
			float noise = Atmos_Hash(Grid_Cell(at) + vec2(fract(u_fxAtmos[2].w) * 61.0, u_fxAtmos[4].z * 13.0)) - 0.5;
			float level = clamp(0.15 + 2.2 * dot(c, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
			c = clamp(c + vec3(noise, noise, noise) * (u_fxAtmos[3].w * burst * 2.0 * level * Atmos_In_Map(at)), vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0));
		}
		gl_FragColor = vec4(c, 1.0);
		return;
	}

	if (kind > 5.5) {
		// Shock ring (gpupost.h GpuPost_Fx_Scene_Ring, docs/gpu_combat_effects.md section 20): a ring on the
		// ground (2:1) bends the picture behind it, pushed outward ahead of the front and pulled back behind it.
		// texcoord0 = offset in radii, y = strength (pixels), z = ring centre (radii); colour = (band half width in
		// radii, seed, unused, unused). Whole-pixel fetches, clamped to the view; nothing outside the band.
		vec2 q = v_texcoord0;
		float d = length(q);
		float hw = max(v_color0.r, 0.01);
		float side = (d - v_texcoord1.z) / hw;
		if (d >= 1.0 || abs(side) >= 1.0) {
			discard;
		}
		float band = 1.0 - abs(side);
		band = band * band * (3.0 - 2.0 * band);
		float wob = 0.85 + 0.15 * sin(atan2(q.y, q.x) * 9.0 + v_color0.g * 40.0);
		vec2 dir = q / max(d, 0.001) * vec2(1.0, 0.5);
		dir = dir / max(length(dir), 0.001);
		vec2 dsp = dir * (sin(side * 3.14159265) * band * wob * v_texcoord1.y);
		vec2 src = Grid_Inside(at + Grid_Step(dsp), u_fxCopy.zw);
		gl_FragColor = vec4(Scene_At(src), 1.0);
		return;
	}

	if (kind > 4.5) {
		// Heat shimmer (gpupost.h GpuPost_Fx_Scene_Heat, docs/gpu_combat_effects.md): the picture
		// behind a fire, an exhaust or a fresh blast wavers by at most a few pixels, rising.
		// texcoord0 = offset in radii, y = strength (pixels), z = rise speed (radians per second);
		// colour = (clock in seconds, seed, depth among the fliers, 1 when it is a flier's own). Whole-pixel fetches, clamped to the view.
		vec2 q = v_texcoord0;
		float d2 = dot(q, q);
		if (d2 >= 1.0) {
			discard;
		}
		if (v_color0.a > 0.5 && !((floor(v_color0.b + 0.5) + 0.25) / 65535.0 < texture2DLod(s_fxAir, (at + 0.5) * u_fxCopy.xy, 0.0).r)) {
			discard;	// Under the machine it comes out of.
		}
		float fall = (1.0 - d2) * (1.0 - d2);
		float tt = v_color0.r;
		float sd = v_color0.g * 6.283;
		vec2 wob = vec2(
			sin(at.y * 0.55 + tt * v_texcoord1.z + sd) * 0.7 + sin(at.y * 1.31 - tt * v_texcoord1.z * 1.7 + sd * 2.0) * 0.3,
			sin(at.x * 0.47 + tt * v_texcoord1.z * 0.8 + sd * 3.0) * 0.35);
		vec2 dsp = wob * v_texcoord1.y * fall;
		vec2 src = Grid_Inside(at + Grid_Step(dsp), u_fxCopy.zw);
		gl_FragColor = vec4(Scene_At(src), 1.0);
		return;
	}

	if (kind > 3.5) {
		// Stealth on a building: the union of its images is one silhouette.
		float g0 = Group_Cover(at);
		float gw = Group_Cover(at + vec2(-2.0, 0.0));
		float ge = Group_Cover(at + vec2(2.0, 0.0));
		float gu = Group_Cover(at + vec2(0.0, -2.0));
		float gd = Group_Cover(at + vec2(0.0, 2.0));
		if (g0 + gw + ge + gu + gd <= 0.0) {
			discard;
		}
		// A unit drawn in front (lit per object: marked in the world target's alpha) is left as it is.
		vec2 wuv = (at + 0.5) * u_fxCopy.xy;
		if (texture2DLod(s_fxWorld, vec2(wuv.x, mix(wuv.y, 1.0 - wuv.y, u_fxTable.w)), 0.0).a > 0.5) {
			discard;
		}
		gl_FragColor = Refract(at, g0, gw, ge, gu, gd, v_color0.r, v_color0.g, v_color0.b, v_color0.a,
			u_fxGroup[0].x, u_fxGroup[0].y, u_fxCloak[2].w);
		return;
	}

	if (kind > 2.5) {
		// Stealth: the object's own silhouette (from the sprite atlas) bends the picture behind
		// it with a moving ripple, a faint edge highlight and the (de)cloak sweep band.
		float packed = floor(v_texcoord1.y + 0.5);
		float ih = floor(packed / 1024.0);
		float iw = packed - ih * 1024.0;
		float p2 = floor(v_texcoord1.z + 0.5);
		float edge_level = floor(p2 / 4096.0);
		float ay = p2 - edge_level * 4096.0;
		float ax = floor(v_color0.a + 0.5);
		vec4 box = vec4(ax, ay, ax + iw, ay + ih);
		vec2 delta = floor(v_texcoord0 + 0.5);
		vec2 t = at + delta;
		float phase = v_color0.r;
		float strength = v_color0.g;
		float sweep = v_color0.b;

		float c0 = Atlas_Cover(t, box);
		float cl = Atlas_Cover(t + vec2(-2.0, 0.0), box);
		float cr = Atlas_Cover(t + vec2(2.0, 0.0), box);
		float cu = Atlas_Cover(t + vec2(0.0, -2.0), box);
		float cd = Atlas_Cover(t + vec2(0.0, 2.0), box);
		if (c0 + cl + cr + cu + cd <= 0.0) {
			discard;	// Outside the silhouette and its halo: the picture is left as it is.
		}
		gl_FragColor = Refract(at, c0, cl, cr, cu, cd, phase, strength, sweep, edge_level / 15.0, ay - delta.y, ih, u_fxCloak[1].w);
		return;
	}

	// Optical camouflage, in composite pixels as the CPU computes it.
	vec2 p = at + u_fxView.zw;
	vec2 bpos = v_texcoord0;
	vec2 bsize = v_texcoord1.yz;
	float phase = v_color0.r;
	float ds = v_color0.g;
	float ca = v_color0.b;
	float progress = v_color0.a;

	vec2 half_size = max(vec2(1.0, 1.0), bsize * 0.5);
	vec2 centre = bpos + half_size;
	vec2 n = (p + 0.5 - centre) / half_size;
	float rad_sq = dot(n, n);
	if (rad_sq >= 1.0) {
		discard;
	}
	float edge_t = clamp((1.0 - sqrt(rad_sq)) / 0.35, 0.0, 1.0);
	float mask = edge_t * edge_t * (3.0 - 2.0 * edge_t);

	float wave_x = sin(p.y * 0.16 + phase) * cos(p.y * 0.06 - phase * 0.5);
	float wave_y = cos(p.x * 0.16 + phase) * sin(p.x * 0.06 + phase * 0.5);
	float sweep_y = bpos.y + progress * bsize.y;
	bool has_sweep = progress > 0.005 && progress < 0.995;
	float signed_sweep = has_sweep ? ((p.y - sweep_y) / 14.0) : 99.0;
	float abs_sweep = abs(signed_sweep);
	float sweep_energy = (abs_sweep < 1.0) ? (1.0 - abs_sweep) : 0.0;
	sweep_energy = sweep_energy * sweep_energy * (3.0 - 2.0 * sweep_energy);

	// The CPU's snapshot: the unit bounds widened by the largest displacement, inside the view.
	float max_disp = ceil(ds * 14.0) + ceil(ca * 20.0) + 2.0;
	vec2 lo = max(bpos - max_disp, u_fxView.zw);
	vec2 hi = min(bpos + bsize + max_disp, u_fxView.zw + u_fxCopy.zw) - 1.0;
	float grid = Grid_Density();
	float half_px = 0.5 - 0.5 / grid;		// The target pixels of the outermost map pixels.
	lo -= half_px;
	hi += half_px;

	// round() as std::round (half away from zero).
	float dxf = wave_x * ds * 12.0 * mask;
	float dyf = wave_y * ds * 9.0 * mask;
	vec2 d = sign(vec2(dxf, dyf)) * floor(abs(vec2(dxf, dyf)) * grid + 0.5) / grid;
	vec2 s = clamp(p + d, lo, hi);
	vec3 base = Scene_At(at);
	vec3 c = Scene_At(s - u_fxView.zw);

	float chroma = clamp(floor(ca * 18.0 + 0.5), 0.0, 4.0);
	if (chroma > 0.0) {
		float eff = max(1.0, floor(chroma * mask + 0.5));
		float rx = clamp(s.x + eff, lo.x, hi.x);
		float bx = clamp(s.x - eff, lo.x, hi.x);
		c.r = Scene_At(vec2(rx, s.y) - u_fxView.zw).r;
		c.b = Scene_At(vec2(bx, s.y) - u_fxView.zw).b;
	}

	float local_sweep = sweep_energy * mask;
	if (local_sweep > 0.001) {
		float violet_mix = clamp(0.5 + signed_sweep * 0.5, 0.0, 1.0);
		vec3 glow = mix(vec3(55.0, 225.0, 255.0), vec3(155.0, 75.0, 245.0), violet_mix) * local_sweep / 255.0;
		c = min(c + glow, vec3(1.0, 1.0, 1.0));
	}

	float shimmer_pulse = 0.5 + 0.5 * sin(phase * 1.5 + n.x * 3.0 + n.y * 3.0);
	float rim = clamp(rad_sq * 1.15, 0.0, 1.0) * mask * shimmer_pulse * ds * 3.0;
	if (rim > 0.002) {
		c = min(c + vec3(45.0, 135.0, 190.0) * rim / 255.0, vec3(1.0, 1.0, 1.0));
	}

	float blend = clamp((ds * 9.5 + local_sweep * 0.75) * mask, 0.0, 0.88);
	gl_FragColor = vec4(mix(base, c, blend), 1.0);
}
#endif
