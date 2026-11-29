$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

SAMPLER2D(s_haze, 0);
uniform vec4 u_hazeParams0;
uniform vec4 u_hazeParams1;

vec3 toneMapHaze(float i, float j)
{
	float u = (i + 0.5) * u_hazeParams1.x;
	float v = (j + 0.5) * u_hazeParams1.y;
	if (u_hazeParams1.w > 0.5) {
		v = 1.0 - v;
	}
	vec3 g = floor(texture2DLod(s_haze, vec2(u, v), 0.0).rgb + 0.5);
	float tot = g.x + g.y + g.z;
	if (tot <= 0.0) {
		return vec3(0.0, 0.0, 0.0);
	}
	float t_lut = min(tot, 2047.0);
	float lvl = clamp(floor(u_hazeParams1.z * (1.0 - exp(-t_lut / 260.0)) + 0.5), 0.0, 255.0);
	if (lvl <= 0.0) {
		return vec3(0.0, 0.0, 0.0);
	}
	float r = floor((g.x * 51.0 + g.y * 20.0 + g.z * 242.0) / tot);
	float gr = floor((g.x * 217.0 + g.y * 166.0 + g.z * 51.0) / tot);
	float b = floor((g.x * 64.0 + g.y * 255.0 + g.z * 38.0) / tot);
	return floor(vec3(r, gr, b) * lvl / 256.0);
}

void main()
{
	vec2 p = floor(v_texcoord0.xy);
	vec2 rel = p - u_hazeParams0.xy;
	vec2 ij = floor(rel * 0.25);
	vec2 f = rel - ij * 4.0;

	if (ij.x < 0.0 || ij.y < 0.0 || ij.x >= (u_hazeParams0.z - 1.0) || ij.y >= (u_hazeParams0.w - 1.0)) {
		discard;
	}

	vec3 c00 = toneMapHaze(ij.x, ij.y);
	vec3 c10 = toneMapHaze(ij.x + 1.0, ij.y);
	vec3 c01 = toneMapHaze(ij.x, ij.y + 1.0);
	vec3 c11 = toneMapHaze(ij.x + 1.0, ij.y + 1.0);

	vec3 l_col = c00 * (4.0 - f.y) + c01 * f.y;
	vec3 r_col = c10 * (4.0 - f.y) + c11 * f.y;
	vec3 a_col = floor((l_col * (4.0 - f.x) + r_col * f.x) / 16.0);
	if (dot(a_col, vec3(1.0, 1.0, 1.0)) <= 0.0) {
		discard;
	}

	gl_FragColor = vec4(a_col / 255.0, 1.0);
}
