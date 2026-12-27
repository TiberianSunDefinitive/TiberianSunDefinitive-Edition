$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "waterdisp_common.sh"

/*
 * What the water is drawn with, once a picture: xy the gradient of the displaced height over the ground (x screen right, y toward
 * the viewer, as water_common.sh Wc_Surface), z the height (ground pixels), w foam. The heights lie between the last two steps
 * (u_wdMix.x), so the waves move evenly at any frame rate.
 */
uniform vec4 u_wdMix;

float Wd_Now(vec4 s)
{
	return mix(s.y, s.x, u_wdMix.x) + mix(s.w, s.z, u_wdMix.x);
}

void main()
{
	vec2 i = floor(v_texcoord0);
	vec2 a = i + 0.5;
	vec4 m = Wd_Mask4(i);
	vec4 res = vec4(0.0, 0.0, 0.0, 0.0);
	if (v_texcoord1.x < 0.5) {
		// A land texel takes its neighbours' mean height and foam, so the filter across the bank line finds no step.
		float self = Wd_Open(m, i, vec2(0.0, 0.0));
		float c = (self > 0.5) ? Wd_Now(Wd_State(a)) : 0.0;
		float sum = 0.0;
		float n = 0.0;
		float gx = 0.0;
		float gy = 0.0;
		for (int y = -1; y <= 1; ++y) {
			for (int x = -1; x <= 1; ++x) {
				if (x != 0 || y != 0) {
					vec2 o = vec2(float(x), float(y));
					float open = Wd_Open(m, i, o);
					float h = (open > 0.5) ? Wd_Now(Wd_State(a + o)) : 0.0;
					float w = (x == 0 || y == 0) ? 0.6666667 : 0.1666667;
					sum += open * h;
					n += open;
					float d = (h - c) * open * self * w;
					gx += d * o.x;
					gy += d * o.y;
				}
			}
		}
		vec2 g = vec2(gx, gy) * (0.5 * 8.0);
		res.xy = vec2(g.x - g.y, g.x + g.y) * (1.0 / 48.0);
		res.z = (self > 0.5) ? c : ((n > 0.5) ? sum / n : 0.0);
		res.w = texture2DLod(s_wdFoam, a * u_wdGrid.x, 0.0).r;
	}
	gl_FragColor = res;
}
