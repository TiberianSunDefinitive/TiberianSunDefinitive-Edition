$input a_position, i_data0, i_data1, i_data2
$output v_texcoord0, v_texcoord1, v_texcoord2

#include <bgfx_shader.sh>
#include "water_common.sh"
#include "grass_common.sh"

/*
 * Grass blade layer (gpugrass.h, docs/gpu_ground_shading.md section 16). One instance per grass diamond (the terrain
 * instance it was drawn with: i_data0 top left and size in tactical px, i_data1 atlas texel and colour table slot, i_data2
 * base depth, shade, flags, surface code with the cell); one quad per blade slot (a_position: corner xy, slot z). The vertex
 * shader roots the blade on a pixel of the diamond, decides whether it stands and how it leans, and sizes the quad to it.
 */
SAMPLER2D(s_tileAtlas, 0);
SAMPLER2D(s_paletteLut, 1);
SAMPLER2D(s_tibField, 2);
SAMPLER2D(s_grassField, 3);
/*
 *   [0] view x, view y (absolute px), slots in use, reduce flashes
 *   [1] wind x, wind y (ground, unit), storm 0..1, band phase (radians)
 *   [2] band wave number, gust speed (ground px per frame), gust scale, band warp
 *   [3] clump size, outward lean, own slant, wind push
 *   [4] phase spread, storm push share, light x, light y (ground, toward the light)
 *   [5] height min, height max, lean px, density
 *   [6] 1 / atlas size (xy), 1 / colour table size (zw)
 *   [7] colour row, green lo, blade scatter, clock (game frames)
 *   [8] root tone, tip tone, lit side, night calm
 *   [9] dry share, dry tip, Tiberium wilt, trample
 *   [10] ground field on, trample field on, flutter, flutter speed
 */
uniform vec4 u_blade[11];

void main()
{
	float slot = a_position.z;
	float code = i_data2.w;
	float rest = floor(code / 64.0);
	float kind = code - rest * 64.0;
	float cy = floor(rest / 512.0);
	float cx = rest - cy * 512.0;

	vec2 h0 = Grass_Hash2(vec2(cx * 1.618 + slot * 7.31, cy * 2.414 + slot * 3.17));
	vec2 h1 = Grass_Hash2(vec2(h0.x * 113.0 + slot, h0.y * 71.0 + cx));
	vec2 h2 = Grass_Hash2(vec2(h1.y * 57.0 + cy, h1.x * 29.0 + slot));

	// The root: a pixel of the diamond, from a place in the cell (map x along +24,+12 px, map y along -24,+12 px).
	vec2 texel = floor(vec2(24.0 + (h0.x - h0.y) * 24.0, (h0.x + h0.y) * 12.0));
	float span = (texel.y < 11.5) ? 2.0 * (texel.y + 1.0) : ((texel.y < 22.5) ? 2.0 * (23.0 - texel.y) : 0.0);
	bool stand = slot < u_blade[0].z && texel.x >= 24.0 - span && texel.x < 24.0 + span;
	vec2 mp = vec2(cx, cy) + h0;

	vec4 at = texture2DLod(s_tileAtlas, (i_data1.xy + texel + 0.5) * u_blade[6].xy, 0.0);
	float pal = floor(at.r * 255.0 + 0.5);
	float zbyte = floor(at.g * 255.0 + 0.5);
	stand = stand && pal > 0.5;
	if (kind > 6.5 && kind < 7.5) {
		// A grass / clear blend tile: only on its green pixels.
		vec3 c = texture2DLod(s_paletteLut, (floor(i_data1.zw + 0.5) + vec2(pal, u_blade[7].x) + 0.5) * u_blade[6].zw, 0.0).rgb;
		float gd = (c.g - max(c.r, c.b)) / max(dot(c, vec3(0.299, 0.587, 0.114)), 0.05);
		stand = stand && gd > u_blade[7].y;
	}

	// How much grass the place has (the ground field fades it toward cells that are not grass), whether blades may stand
	// there at all (overlays, smudges, structures, terrain objects), and how flat a trail has laid them.
	vec4 gfield = vec4(0.0, 1.0, 1.0, 0.0);
	if (u_blade[10].x > 0.5) {
		gfield = texture2DLod(s_tibField, vec2(clamp(mp.x, 0.5, 511.5) * (1.0 / 1024.0), mp.y * (1.0 / 512.0)), 0.0);
	}
	vec2 tf = texture2DLod(s_grassField, mp * (2.0 / 1024.0), 0.0).rg;
	float share = smoothstep(0.5, 1.0, gfield.b) * smoothstep(0.5, 1.0, tf.r);
	stand = stand && h1.x < share * u_blade[5].w;
	float flat = tf.g * u_blade[9].w;

	// The clump and the wind at the root, as the terrain's grass shading reads them.
	vec2 g = (i_data0.xy + texel + u_blade[0].xy) * vec2(1.0, 2.0);
	vec4 cl = Grass_Clump(g, u_blade[3].x);
	vec2 wind = u_blade[1].xy;
	float storm = u_blade[1].z;
	float sph = dot(g, wind) * u_blade[2].x - u_blade[1].w + (Wc_Noise(g * 0.004 + vec2(4.1, 9.2)) - 0.5) * 2.0 * u_blade[2].w;
	float sgn = Wc_Noise((g - wind * (u_blade[7].w * u_blade[2].y)) * u_blade[2].z);
	float senv = mix(mix(0.35, 1.0, smoothstep(0.25, 0.75, sgn)), 1.0, 0.5 * storm);
	float crv = Grass_Band(sph + (cl.w - 0.5) * u_blade[4].x) * senv;
	float push = u_blade[3].w * (0.45 + 0.55 * crv) * (1.0 + u_blade[4].y * storm);
	vec2 lean = Grass_Lean(cl, wind, push, u_blade[3].y, u_blade[3].z) + (h2 - 0.5) * u_blade[7].z;
	float flutter = u_blade[10].z * smoothstep(0.35, 0.8, sgn + 0.5 * storm) * sin(u_blade[7].w * u_blade[10].w + h1.y * 6.2832);
	lean += wind * flutter;

	float tall = mix(u_blade[5].x, u_blade[5].y, h2.x) * (0.75 + 0.5 * Grass_Hash1(vec2(cl.w * 13.0, 5.0)));
	tall *= mix(1.0, 0.35, flat) * mix(0.6, 1.0, share);
	float lm = length(lean);
	vec2 ldir = (lm > 0.001) ? lean / lm : vec2(1.0, 0.0);
	lm = clamp(lm + 0.8 * flat, 0.0, 0.95);
	// The tip: along the lean on the ground (screen y halved), lower the more the blade bends.
	vec2 tip = vec2(ldir.x, 0.5 * ldir.y) * (lm * tall * u_blade[5].z);
	tip.y -= tall * sqrt(1.0 - 0.75 * lm * lm);
	tip.y = min(tip.y, -1.0);

	vec2 root = i_data0.xy + texel + 0.5;
	vec2 lo = min(vec2(0.0, 0.0), tip) - 1.0;
	vec2 hi = max(vec2(0.0, 0.0), tip) + 1.0;
	vec2 pos = root + mix(lo, hi, a_position.xy);
	if (!stand) {
		pos = vec2(-64.0, -64.0);
	}
	gl_Position = mul(u_modelViewProj, vec4(pos, 0.0, 1.0));

	float lit = dot(ldir * lm, u_blade[4].zw);
	float wilt = u_blade[9].z * smoothstep(0.15, 0.9, gfield.r);
	float dry = Grass_Dry(cl, u_blade[9].x, wilt);
	float use_z = mod(floor(i_data2.z + 0.5), 2.0);
	v_texcoord0 = vec4(pos, root);
	v_texcoord1 = vec4(tip, 1.0 + 0.8 * lm, lit);
	v_texcoord2 = vec4(i_data2.x + use_z * zbyte, dry, flat, u_blade[8].w);
}
