$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "waterdisp_common.sh"

/*
 * One fixed step of the displaced water: h' = (h + (h - h before) x keep + (c dt / dx)^2 lap h) x keep, for both layers, over
 * blocks of the field that hold water. Land and what lies past the bounds reflect (a neighbour there counts as level with the
 * texel); a beach slows the waves and takes them in. waterdispmath.h Step is the same on the CPU, for the tests.
 * v_texcoord0: the texel; v_texcoord1.x: 1 where the block's place held other water (it starts level).
 */
// xy the layers' (c dt / dx)^2 in deep water, zw what is kept of the speed a step.
uniform vec4 u_wdWave;
// xy what is kept of the height a step, zw viscosity.
uniform vec4 u_wdKeep;
// x depth of full speed (cells), y share of the speed at the bank, z a beach's width (cells), w its drag.
uniform vec4 u_wdShore;
// x foam kept a step, y and z slope where foam begins and is full, w height limit.
uniform vec4 u_wdFoam;

void main()
{
	vec2 i = floor(v_texcoord0);
	vec2 a = i + 0.5;
	vec4 m = Wd_Mask4(i);
	if (v_texcoord1.x > 0.5 || Wd_Open(m, i, vec2(0.0, 0.0)) < 0.5) {
		gl_FragData[0] = vec4(0.0, 0.0, 0.0, 0.0);
		gl_FragData[1] = vec4(0.0, 0.0, 0.0, 0.0);
	} else {
		vec4 c = Wd_State(a);
		vec4 lap = vec4(0.0, 0.0, 0.0, 0.0);
		vec2 gx = vec2(0.0, 0.0);
		vec2 gy = vec2(0.0, 0.0);
		for (int y = -1; y <= 1; ++y) {
			for (int x = -1; x <= 1; ++x) {
				if (x != 0 || y != 0) {
					vec2 o = vec2(float(x), float(y));
					float w = (x == 0 || y == 0) ? 0.6666667 : 0.1666667;
					// Chosen, not multiplied: a texel outside may never have been written.
					vec4 d = (Wd_Open(m, i, o) > 0.5) ? (Wd_State(a + o) - c) * w : vec4(0.0, 0.0, 0.0, 0.0);
					lap += d;
					gx += d.xz * o.x;
					gy += d.xz * o.y;
				}
			}
		}
		float depth = Wd_Depth(m, i);
		float share = mix(u_wdShore.y, 1.0, smoothstep(0.0, u_wdShore.x, depth));
		float beach = (1.0 - smoothstep(0.0, u_wdShore.z, depth)) * u_wdShore.w;
		vec2 rim2 = min(a - u_wdBounds.xy, u_wdBounds.zw - a);
		beach += (1.0 - smoothstep(0.0, 24.0, min(rim2.x, rim2.y))) * u_wdGrid.w;
		vec2 h = c.xz;
		vec2 v = c.xz - c.yw;
		vec2 lap_h = lap.xz;
		vec2 lap_v = lap.xz - lap.yw;
		vec2 next = (h + v * (u_wdWave.zw - beach) + u_wdKeep.zw * lap_v + u_wdWave.xy * (share * share) * lap_h)
			* (u_wdKeep.xy - 0.25 * beach);
		next = clamp(next, vec2(-u_wdFoam.w, -u_wdFoam.w), vec2(u_wdFoam.w, u_wdFoam.w));
		gl_FragData[0] = vec4(next.x, h.x, next.y, h.y);

		// Foam: made on slopes too steep to hold, left behind on the water, spreading a little as it goes.
		float foam = texture2DLod(s_wdFoam, a * u_wdGrid.x, 0.0).r;
		float round = texture2DLod(s_wdFoam, (a + vec2(1.0, 0.0)) * u_wdGrid.x, 0.0).r * Wd_Open(m, i, vec2(1.0, 0.0))
			+ texture2DLod(s_wdFoam, (a - vec2(1.0, 0.0)) * u_wdGrid.x, 0.0).r * Wd_Open(m, i, vec2(-1.0, 0.0))
			+ texture2DLod(s_wdFoam, (a + vec2(0.0, 1.0)) * u_wdGrid.x, 0.0).r * Wd_Open(m, i, vec2(0.0, 1.0))
			+ texture2DLod(s_wdFoam, (a - vec2(0.0, 1.0)) * u_wdGrid.x, 0.0).r * Wd_Open(m, i, vec2(0.0, -1.0));
		// The kernel above gives half of 2 d height / d texel; 8 texels a cell and 1 / 48 a ground pixel (Ground_Gradient).
		vec2 g = vec2(gx.x + gx.y, gy.x + gy.y) * (0.5 * 8.0);
		float slope = length(vec2(g.x - g.y, g.x + g.y)) * (1.0 / 48.0);
		float made = smoothstep(u_wdFoam.y, u_wdFoam.z, slope) * smoothstep(-1.0, 1.5, h.x + h.y);
		foam = max(mix(foam, round * 0.25, 0.10) * u_wdFoam.x - 0.0021, made);
		gl_FragData[1] = vec4(foam, 0.0, 0.0, 0.0);
	}
}
