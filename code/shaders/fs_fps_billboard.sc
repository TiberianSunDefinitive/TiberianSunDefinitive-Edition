$input v_worldPos, v_texcoord0, v_color0

#include <bgfx_shader.sh>

// Procedural world-space combat FX billboards & beams (depth-tested against FPS D32F).
//   v_texcoord0: xy = quad UV in [-1, 1], z = kind (0 glow/muzzle, 1 fireball, 2 smoke, 3 laser beam, 4 object card), w = seed/age
//   u_fpsFx[0] = EyeWorld.xyz, TimeSec
//   u_fpsFx[1] = FogColor.xyz, FogDensity
//   u_fpsFx[2] = FogStart, FogEnd, 0, 0
uniform vec4 u_fpsFx[3];

float Fx_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float Fx_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(
		mix(Fx_Hash(i), Fx_Hash(i + vec2(1.0, 0.0)), u.x),
		mix(Fx_Hash(i + vec2(0.0, 1.0)), Fx_Hash(i + vec2(1.0, 1.0)), u.x),
		u.y
	);
}

void main()
{
	vec2 q = v_texcoord0.xy;
	float kind = floor(v_texcoord0.z + 0.5);
	float seed = v_texcoord0.w;
	float r2 = dot(q, q);
	vec3 col = v_color0.rgb;
	float alpha = v_color0.a;

	if (kind < 0.5) {
		// 0: Soft glowing orb / muzzle flash / projectile tracer.
		if (r2 > 1.0) discard;
		float core = exp(-r2 * 6.5);
		float halo = (1.0 - r2) * (1.0 - r2) * 0.6;
		col = mix(col, vec3(1.0, 0.98, 0.92), core * 0.75);
		alpha *= clamp(core + halo, 0.0, 1.0);
	} else if (kind < 1.5) {
		// 1: Fiery explosion / flame billboard.
		float n = Fx_Noise(q * 3.2 + vec2(seed * 17.3, u_fpsFx[0].w * 2.5));
		float rr = sqrt(r2) - (n - 0.5) * 0.28;
		if (rr > 0.96) discard;
		float core = smoothstep(0.65, 0.05, rr);
		float body = smoothstep(0.96, 0.25, rr);
		col = mix(col * 0.75, vec3(1.0, 0.96, 0.78), core);
		alpha *= body;
	} else if (kind < 2.5) {
		// 2: Soft volumetric smoke puff.
		float n = Fx_Noise(q * 2.4 + vec2(seed * 11.7, -u_fpsFx[0].w * 0.6));
		float rr = sqrt(r2) - (n - 0.5) * 0.30;
		if (rr > 0.95) discard;
		float puff = smoothstep(0.95, 0.18, rr) * (0.7 + 0.3 * n);
		col *= 0.85 + 0.25 * clamp(-q.y * 0.5 + 0.5, 0.0, 1.0);
		alpha *= puff;
	} else if (kind < 3.5) {
		// 3: Energy laser / EMP beam ribbon (q.y across beam in [-1, 1]).
		float across = abs(q.y);
		float core = exp(-across * across * 16.0);
		float glow = exp(-across * across * 3.2) * 0.65;
		col = mix(col, vec3(1.0, 1.0, 1.0), core * 0.75);
		alpha *= clamp(core + glow, 0.0, 1.0);
	} else {
		// 4: Clean rounded card fallback for unmodeled objects.
		if (r2 > 1.0) discard;
		float edge = smoothstep(1.0, 0.72, sqrt(r2));
		alpha *= edge;
	}

	if (alpha < 0.01) {
		discard;
	}

	float dist = length(u_fpsFx[0].xyz - v_worldPos);
	float fog_d = max(dist - u_fpsFx[2].x, 0.0);
	float fog_f = clamp(1.0 - exp(-fog_d * u_fpsFx[1].w), 0.0, 1.0);
	if (kind > 1.5 && kind < 2.5) {
		col = mix(col, u_fpsFx[1].xyz, fog_f);
	} else {
		alpha *= (1.0 - fog_f * 0.75);
	}
	gl_FragColor = vec4(clamp(col, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), alpha);
}
