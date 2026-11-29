$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * GPU world view bloom chain (gpulight.cpp, docs/gpu_lighting.md section 10). One full-target
 * quad per level. The source is sampled bilinear at four diagonal points one source texel from
 * the destination pixel's centre (a 4 x 4 source footprint going down, a tent going up).
 *   u_hbMode.x 0: first level down from the flash energy target, over-range part only:
 *                 max(E - u_hbMode.y, 0) per tap (nothing below the threshold can bloom).
 *              1: down one level.
 *              2: up one level (drawn with an additive blend onto the level below).
 * u_hbSize: xy 1 / source size, zw 1 / destination size.
 */
SAMPLER2D(s_hbSrc, 0);
uniform vec4 u_hbMode;
uniform vec4 u_hbSize;

vec3 Tap(vec2 uv, float bright)
{
	vec3 c = texture2DLod(s_hbSrc, uv, 0.0).rgb;
	return mix(c, max(c - vec3(u_hbMode.y, u_hbMode.y, u_hbMode.y), vec3(0.0, 0.0, 0.0)), bright);
}

void main()
{
	vec2 uv = gl_FragCoord.xy * u_hbSize.zw;
	vec2 o = u_hbSize.xy;
	float bright = 1.0 - step(0.5, u_hbMode.x);
	vec3 c = Tap(uv + vec2(-o.x, -o.y), bright)
		+ Tap(uv + vec2(o.x, -o.y), bright)
		+ Tap(uv + vec2(-o.x, o.y), bright)
		+ Tap(uv + vec2(o.x, o.y), bright);
	gl_FragColor = vec4(c * 0.25, 1.0);
}
