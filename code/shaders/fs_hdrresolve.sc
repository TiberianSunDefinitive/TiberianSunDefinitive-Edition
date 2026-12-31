$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>
#include "viewgrid.sh"

/*
 * GPU world view simulated HDR resolve (gpulight.cpp, docs/gpu_lighting.md section 10). Drawn
 * with plain RGB writes, no blending, where the FLASH list was blended before, over the flash
 * tiles plus the bloom's reach.
 *
 *   S  the scene as it stood (a copy taken at the start of this view: world, WORLD lights,
 *      grade, weather, haze), 8 bits per channel.
 *   E  the FLASH lights' energy (float target): sum over lights of -ln(1 - a).
 *   B  the bloom: the blurred part of E past u_hrTone.x, from the bloom chain (half size).
 *
 * Shown as D = S + max(b - S, 0) (1 - exp(-E')), E' = E + spill + gain x B, b the backdrop
 * brightness (1 in play). With E' = E (no spill, no bloom) and b = 1 this is exactly the screen
 * blend the FLASH list used, S + (1 - S)(1 - prod(1 - a)): every flash that stays in range looks as
 * before. A pixel with E' = 0 is discarded, so it keeps its colour bit for bit.
 */
SAMPLER2D(s_hrBase, 0);
SAMPLER2D(s_hrEnergy, 1);
SAMPLER2D(s_hrBloom, 2);
uniform vec4 u_hrView;	// xy: the world target's top left in frame pixels, zw: its size.
uniform vec4 u_hrRect;
uniform vec4 u_hrMode;	// x 0 classic screen add, else the overlay model; y light gain; z hot core share (Light blending).
uniform vec4 u_hrTone;// x hot threshold, y spill, z bloom gain (already over the four levels), w brightness.

void main()
{
	vec2 px = Grid_Px(gl_FragCoord.xy) - u_hrView.xy;
	if (px.x < 0.0 || px.y < 0.0 || px.x >= u_hrView.z || px.y >= u_hrView.w) {
		discard;
	}
	vec2 at = px - 0.5;
	vec2 uv = (at + 0.5) / u_hrView.zw;
	vec3 e = max(texture2DLod(s_hrEnergy, uv, 0.0).rgb, vec3(0.0, 0.0, 0.0));
	vec3 bl = max(texture2DLod(s_hrBloom, uv, 0.0).rgb, vec3(0.0, 0.0, 0.0)) * u_hrTone.z;
	vec2 edge = min(at - u_hrRect.xy, u_hrRect.zw - 1.0 - at);
	bl *= smoothstep(0.0, 48.0, min(edge.x, edge.y));
	float hot = max(e.r, max(e.g, e.b));
	vec3 en = e + bl + vec3(1.0, 1.0, 1.0) * (u_hrTone.y * max(hot - u_hrTone.x, 0.0));
	if (max(en.r, max(en.g, en.b)) <= 1.0e-5) {
		discard;
	}
	vec3 s = texture2DLod(s_hrBase, uv, 0.0).rgb;
	if (u_hrMode.x > 0.5) {
		// Overlay and Light map (Light blending): the light is a multiple of the scene colour, so hue and relief stay,
		// with the light tower's dark-ground boost and soft shoulder, and a small additive core where the light is hot.
		// s is already dimmed (s = b * s0 when u_hrTone.w < 0.999); recover s0 so lit0 - s0 approaches 0 continuously as e + bl -> 0.
		vec3 light = vec3(1.0, 1.0, 1.0) - exp(-(e + bl));
		float b = max(u_hrTone.w, 1.0e-3);
		vec3 s0 = (u_hrTone.w < 0.999) ? min(s / b, vec3(1.0, 1.0, 1.0)) : s;
		float lum = max(dot(s0, vec3(0.299, 0.587, 0.114)), 0.05);
		float g = u_hrMode.y * clamp(0.28 / lum, 1.0, 2.8) * smoothstep(0.0, 0.04, length(e + bl));
		vec3 room0 = vec3_splat(1.0) - s0;
		vec3 target = s0 + room0 * (vec3_splat(1.0) - exp(-s0 * g * light / max(room0, vec3_splat(0.001))));
		float hot_cap = 1.0 - 0.65 * smoothstep(0.70, 0.95, lum);
		target = target + (vec3(1.0, 1.0, 1.0) - target) * (light * light * u_hrMode.z * hot_cap);
		vec3 lit0 = max(target, s0);
		gl_FragColor = vec4((u_hrTone.w < 0.999) ? (s + u_hrTone.w * (lit0 - s0)) : lit0, 1.0);
		return;
	}
	vec3 room = max(vec3(u_hrTone.w, u_hrTone.w, u_hrTone.w) - s, vec3(0.0, 0.0, 0.0));
	vec3 d = s + room * (vec3(1.0, 1.0, 1.0) - exp(-en));
	gl_FragColor = vec4(d, 1.0);
}
