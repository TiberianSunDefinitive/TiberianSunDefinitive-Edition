$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

SAMPLER2D(s_haze, 0);
uniform vec4 u_hazeParams0;	// origin x, y (frame pixels), grid w, h
uniform vec4 u_hazeParams1;	// 1 / texture w, 1 / texture h, peak (0..255), origin bottom left
uniform vec4 u_hazeParams2;	// pixels a sample, the sum under a grown field, grid base x, y (world samples)
uniform vec4 u_hazeParams3;	// breathing phase, breathing depth, whitening at the dense middle, level curve
uniform vec4 u_hazeParams4;	// breathing noise steps a sample across, down

vec3 Haze_Texel(vec2 ij)
{
	vec2 uv = (ij + 0.5) * u_hazeParams1.xy;
	if (u_hazeParams1.w > 0.5) {
		uv.y = 1.0 - uv.y;
	}
	return texture2DLod(s_haze, uv, 0.0).rgb;
}

float Haze_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float Haze_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (3.0 - 2.0 * f);
	float a = Haze_Hash(i);
	float b = Haze_Hash(i + vec2(1.0, 0.0));
	float c = Haze_Hash(i + vec2(0.0, 1.0));
	float d = Haze_Hash(i + vec2(1.0, 1.0));
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// The Tiberium field glow (tibglow.h): the summed bells read as the field's density round the pixel, a level
// that rises with it (brightest over a dense middle), paler toward the middle, breathing slowly out of step across the field.
void main()
{
	vec2 p = floor(v_texcoord0.xy);
	vec2 rel = (p - u_hazeParams0.xy) / u_hazeParams2.x;
	vec2 ij = floor(rel);
	vec2 f = rel - ij;
	if (ij.x < 0.0 || ij.y < 0.0 || ij.x >= (u_hazeParams0.z - 1.0) || ij.y >= (u_hazeParams0.w - 1.0)) {
		discard;
	}
	vec3 g = mix(mix(Haze_Texel(ij), Haze_Texel(ij + vec2(1.0, 0.0)), f.x),
		mix(Haze_Texel(ij + vec2(0.0, 1.0)), Haze_Texel(ij + vec2(1.0, 1.0)), f.x), f.y);
	float tot = g.x + g.y + g.z;
	if (tot <= 0.5) {
		discard;
	}
	float x = tot / u_hazeParams2.y;
	float k = u_hazeParams3.w;
	float lvl = (1.0 - exp(-k * x)) / (1.0 - exp(-k));
	// Species colours: Riparius mint green, Vinifera / Cruentus cyan blue, red.
	vec3 c = (g.x * vec3(0.32, 1.0, 0.52) + g.y * vec3(0.22, 0.66, 1.0) + g.z * vec3(1.0, 0.30, 0.22)) / tot;
	c = mix(c, vec3(1.0, 1.0, 1.0), u_hazeParams3.z * smoothstep(0.45, 1.25, x));
	vec2 w = ij + f + u_hazeParams2.zw;
	float ph = u_hazeParams3.x;
	float n = 0.6 * Haze_Noise(w * u_hazeParams4.xy + vec2(ph, -0.7 * ph))
		+ 0.4 * Haze_Noise(w * u_hazeParams4.xy * 2.3 + vec2(17.3 - 1.3 * ph, 5.1 + 0.9 * ph));
	float breath = 1.0 + u_hazeParams3.y * (2.0 * n - 1.0);
	vec3 a_col = c * (lvl * breath * u_hazeParams1.z / 255.0);
	if (dot(a_col, vec3(1.0, 1.0, 1.0)) <= 0.0) {
		discard;
	}
	gl_FragColor = vec4(min(a_col, vec3(1.0, 1.0, 1.0)), 1.0);
}
