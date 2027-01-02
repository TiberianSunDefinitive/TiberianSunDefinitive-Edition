$input v_texcoord0

#include <bgfx_shader.sh>

// Procedural atmospheric sky dome for FPS perspective view.
//   u_fpsSky[0] = Forward.xyz, TanHalfY
//   u_fpsSky[1] = Right.xyz,   TanHalfX
//   u_fpsSky[2] = Up.xyz,      FlipY (1 if originBottomLeft)
//   u_fpsSky[3] = SunDirWorld.xyz, SunPresence (0..1)
//   u_fpsSky[4] = ZenithRgb.xyz,   Night (0..1)
//   u_fpsSky[5] = HorizonRgb.xyz,  IonStorm (0..1)
//   u_fpsSky[6] = SunRgb.xyz,      ClockSec
//   u_fpsSky[7] = GroundHazeRgb.xyz, CloudCover (0..1)
uniform vec4 u_fpsSky[8];

float Sky_Hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float Sky_Noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	float a = Sky_Hash(i);
	float b = Sky_Hash(i + vec2(1.0, 0.0));
	float c = Sky_Hash(i + vec2(0.0, 1.0));
	float d = Sky_Hash(i + vec2(1.0, 1.0));
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float Sky_Fbm(vec2 p)
{
	float v = 0.0;
	float a = 0.5;
	for (int i = 0; i < 4; ++i) {
		v += a * Sky_Noise(p);
		p = p * 2.03 + vec2(17.1, 31.7);
		a *= 0.5;
	}
	return v;
}

void main()
{
	vec2 uv = v_texcoord0;
	if (u_fpsSky[2].w > 0.5) {
		uv.y = 1.0 - uv.y;
	}
	// uv.y = 0 at top of screen (+Up), 1 at bottom (-Up).
	vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
	vec3 dir = normalize(
		u_fpsSky[0].xyz +
		u_fpsSky[1].xyz * (ndc.x * u_fpsSky[1].w) +
		u_fpsSky[2].xyz * (ndc.y * u_fpsSky[0].w)
	);

	vec3 sun_dir = normalize(u_fpsSky[3].xyz);
	float sun_pres = u_fpsSky[3].w;
	vec3 zenith = u_fpsSky[4].xyz;
	float night = u_fpsSky[4].w;
	vec3 horizon = u_fpsSky[5].xyz;
	float storm = u_fpsSky[5].w;
	vec3 sun_col = u_fpsSky[6].xyz;
	float clock_sec = u_fpsSky[6].w;
	vec3 ground_haze = u_fpsSky[7].xyz;
	float cloud_cov = u_fpsSky[7].w;

	// Vertical atmospheric gradient above and below horizon.
	float up = clamp(dir.z, 0.0, 1.0);
	float grad = pow(up, 0.52);
	vec3 sky = mix(horizon, zenith, grad);

	// Warm horizon scattering band and directional Mie sun halo.
	float sun_dot = max(dot(dir, sun_dir), 0.0);
	float horizon_band = exp(-abs(dir.z) * 7.5);
	float mie = pow(sun_dot, 7.0) * (0.28 + 0.35 * horizon_band) * sun_pres;
	float disc = smoothstep(0.9982, 0.9994, sun_dot) * sun_pres;
	sky += sun_col * (mie + disc * 1.85);

	// Subtle procedural cloud deck above the horizon.
	if (dir.z > 0.015) {
		vec2 cloud_uv = dir.xy / (dir.z + 0.14) * 1.35 + vec2(clock_sec * 0.008, clock_sec * 0.004);
		float n = Sky_Fbm(cloud_uv);
		float thresh = mix(0.56, 0.34, clamp(cloud_cov + storm * 0.5, 0.0, 1.0));
		float cloud = smoothstep(thresh, thresh + 0.28, n);
		float fade_hor = smoothstep(0.015, 0.16, dir.z);
		float cloud_lit = 0.65 + 0.35 * pow(sun_dot, 3.0);
		vec3 cloud_col = mix(
			mix(vec3(0.88, 0.91, 0.95), sun_col * 1.05, 0.35) * cloud_lit,
			vec3(0.18, 0.22, 0.30),
			night
		);
		cloud_col = mix(cloud_col, vec3(0.42, 0.54, 0.46), storm * 0.55);
		sky = mix(sky, cloud_col, cloud * fade_hor * mix(0.55, 0.85, storm));
	}

	// Pinpoint sub-cell night stars, strictly suppressed during bright dawn/daylight.
	float star_vis = smoothstep(0.58, 0.88, night) * (1.0 - smoothstep(0.25, 0.65, storm)) * (1.0 - cloud_cov * 0.6);
	if (star_vis > 0.01 && dir.z > 0.08) {
		vec2 sp = dir.xy / (dir.z + 0.35) * 130.0;
		vec2 sc = floor(sp);
		vec2 sf = fract(sp) - 0.5;
		float sr = Sky_Hash(sc);
		vec2 jitter = (vec2(Sky_Hash(sc + vec2(31.7, 11.3)), Sky_Hash(sc + vec2(73.1, 47.9))) - 0.5) * 0.55;
		float d = length(sf - jitter);
		float star = smoothstep(0.990, 0.999, sr) * smoothstep(0.14, 0.02, d) * smoothstep(0.08, 0.30, dir.z);
		sky += vec3(0.84, 0.90, 1.0) * (star * star_vis * 0.95);
	}

	// Below horizon blends smoothly into ground haze so distant map edges vanish cleanly.
	if (dir.z < 0.0) {
		float down = smoothstep(0.0, -0.18, dir.z);
		sky = mix(horizon, ground_haze, down);
	}

	gl_FragColor = vec4(clamp(sky, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), 1.0);
}
