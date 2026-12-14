$input v_texcoord0, v_texcoord1, v_texcoord2

#include <bgfx_shader.sh>

// Grass blade layer (vs_grassblade.sc, gpugrass.h). Layout of u_blade in vs_grassblade.sc.
uniform vec4 u_blade[11];

void main()
{
	vec2 p = v_texcoord0.xy;
	vec2 root = v_texcoord0.zw;
	vec2 tip = v_texcoord1.xy;
	float bend = v_texcoord1.z;

	// One pixel a row from the root up to the tip; the blade curves toward its tip (x goes as s^bend), and a row it crosses
	// steeply is widened so the line has no gaps.
	float s = (p.y - root.y) / tip.y;
	if (s < -0.001 || s > 1.001) {
		discard;
	}
	s = clamp(s, 0.0, 1.0);
	float xb = root.x + tip.x * pow(s, bend);
	float slope = abs(tip.x * bend * pow(max(s, 0.05), bend - 1.0) / tip.y);
	if (abs(p.x - xb) > 0.5 * max(1.0, slope) + 0.001) {
		discard;
	}

	float dry = v_texcoord2.y;
	float flat = v_texcoord2.z;
	float tone = mix(u_blade[8].x, u_blade[8].y, s) * (1.0 + u_blade[8].z * clamp(v_texcoord1.w, -1.0, 1.0));
	vec3 f = vec3(tone, tone, tone) * mix(vec3(1.0, 1.0, 1.0), vec3(1.0 + 0.55 * u_blade[9].y, 1.0 + 0.12 * u_blade[9].y, 1.0 - u_blade[9].y), dry * s);
	// A laid trail: paler and flatter in tone (the blades' undersides), night: less contrast.
	f = mix(f, vec3(1.07, 1.07, 1.02), 0.6 * flat);
	f = mix(f, vec3(1.0, 1.0, 1.0), v_texcoord2.w);
	float a = max(max(f.r, max(f.g, f.b)) - 1.0, 0.0);
	gl_FragColor = vec4(max(f - a, vec3(0.0, 0.0, 0.0)), a);
	gl_FragDepth = (v_texcoord2.x - 0.5) / 65535.0;
}
