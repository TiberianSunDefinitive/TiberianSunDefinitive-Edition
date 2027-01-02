$input a_position, a_normal, a_texcoord0, a_texcoord1
$output v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "treewind.sh"

// Perspective FPS vertex shader for all GpuMesh 3D models (buildings, vehicles, aircraft,
// infantry, trees, bridges, tunnels, animals). Reuses exact node posing/skinning/wind/cloth
// from vs_gpumesh.sc and maps into unified Z-up world space (East, North, Up) in mesh units.
uniform vec4 u_meshNodes[72];
uniform vec4 u_meshLights[8];
uniform vec4 u_fpsMesh[4];	// [0] EyeWorld.xyz, 0; [1] FogColor.xyz, FogDensity; [2] FogStart, FogEnd, Night, 0; [3] TacPixelX, TacPixelY, 0, 0

float Fps_Plant_Shine(float code, float now)
{
	float kind = floor(code / 16.0) - 1.0;
	if (kind < 0.0) {
		return 1.0;
	}
	if (code > 399.5) {
		return (code < 400.5) ? -1.0 : 1.0;
	}
	float deep = 0.3 + 0.2 * (kind - 4.0 * floor(kind / 4.0));
	float step_of = floor(kind / 4.0);
	float wide = 0.21 + 0.145 * (step_of - 3.0 * floor(step_of / 3.0 + 0.01));
	float off = abs(fract((now - fract(code / 16.0)) * ((kind > 11.5) ? 2.0 : 1.0) + 0.5) - 0.5);
	return 1.0 - deep * (0.5 - 0.5 * cos(3.14159265 * min(off / wide, 1.0)));
}

vec3 Fps_Plant_Mote(vec3 born, vec3 way, vec3 corner, float age)
{
	float size = (age < 1.0) ? smoothstep(0.0, 0.12, age) * (1.0 - smoothstep(0.55, 1.0, age)) : 0.0;
	vec2 path = vec2(1.41421356 * way.x, 0.86602540 * way.z);
	vec2 at = path * age + vec2(-path.y, path.x) / max(length(path), 0.01) * corner.z * 4.0 * age * (1.0 - age) + corner.xy * size;
	return born + vec3(vec2(0.70710678, 0.70710678) * at.x, 1.15470054 * at.y);
}

void main()
{
	vec4 r0;
	vec4 r1;
	vec4 r2;
	vec4 lp = vec4(a_position, 1.0);
	vec3 ln = a_normal;
	float shine = 1.0;
	bool skinned = u_meshParams[12].z < -0.5;
	if (skinned) {
		int b0 = int(a_texcoord0.z + 0.5) * 3;
		float f1 = floor(a_texcoord1.x + 1.0e-5);
		float f2 = floor(a_texcoord1.y + 1.0e-5);
		float f3 = floor(a_texcoord1.z + 1.0e-5);
		int b1 = int(f1) * 3;
		int b2 = int(f2) * 3;
		int b3 = int(f3) * 3;
		float w0 = a_texcoord1.w;
		float w1 = max(a_texcoord1.x - f1, 0.0);
		float w2 = max(a_texcoord1.y - f2, 0.0);
		float w3 = max(a_texcoord1.z - f3, 0.0);
		r0 = u_meshNodes[b0 + 0] * w0 + u_meshNodes[b1 + 0] * w1 + u_meshNodes[b2 + 0] * w2 + u_meshNodes[b3 + 0] * w3;
		r1 = u_meshNodes[b0 + 1] * w0 + u_meshNodes[b1 + 1] * w1 + u_meshNodes[b2 + 1] * w2 + u_meshNodes[b3 + 1] * w3;
		r2 = u_meshNodes[b0 + 2] * w0 + u_meshNodes[b1 + 2] * w1 + u_meshNodes[b2 + 2] * w2 + u_meshNodes[b3 + 2] * w3;
	} else {
		int base = int(a_texcoord0.z + 0.5) * 3;
		r0 = u_meshNodes[base + 0];
		r1 = u_meshNodes[base + 1];
		r2 = u_meshNodes[base + 2];

		if (u_meshParams[23].w > 0.5 && u_meshParams[12].z <= 0.0) {
			float light = floor(a_texcoord1.w) - 1.0;
			if (light > -0.5) {
				float row = floor(light * 0.25);
				vec4 four = u_meshLights[int(row)];
				float at = light - 4.0 * row;
				shine = (at < 0.5) ? four.x : ((at < 1.5) ? four.y : ((at < 2.5) ? four.z : four.w));
			}
		}
		if (u_meshParams[12].z > 0.0) {
			float code = floor(a_texcoord1.w);
			shine = Fps_Plant_Shine(code, u_meshParams[10].w);
			if (code > 400.5) {
				lp.xyz = Fps_Plant_Mote(lp.xyz, a_texcoord1.xyz, a_normal, fract(u_meshParams[10].w - a_texcoord1.w) * 16.0 / (code - 400.0));
				ln = vec3(0.61237244, -0.61237244, 0.5);
			} else {
				lp.xyz += a_texcoord1.xyz * sin(6.2831853 * fract(u_meshParams[10].w + a_texcoord1.w));
			}
			lp.xyz = Tree_Wind(lp.xyz, u_meshParams[12]);
		} else if (u_meshParams[23].w > 0.5) {
			float cloth = u_meshParams[12].x;
			if (abs(abs(cloth) - (a_texcoord0.z + 1.0)) < 0.5) {
				float along = clamp((lp.x - 0.85) / 23.5, 0.0, 1.0);
				if (cloth < 0.0) {
					along = clamp((a_texcoord0.y - 0.503) / 0.494, 0.0, 1.0);
				}
				float angle = u_meshParams[12].y - 7.5 * along + 0.08 * lp.z;
				float wave = sin(angle) + 0.26 * sin(2.0 * angle + 0.8);
				lp.y += (cloth < 0.0 ? 0.65 : 1.45) * along * wave;
				lp.z += 0.24 * along * cos(angle);
			}
		} else {
			float phase = mix(u_meshParams[12].y, u_meshParams[12].x, a_texcoord1.w);
			lp.xyz += a_texcoord1.xyz * phase;
			if (u_meshParams[12].w < -0.5) {
				shine = 1.0 + a_texcoord1.w;
			}
		}
	}

	vec3 wpos = vec3(dot(r0, lp), dot(r1, lp), dot(r2, lp));
	vec3 wnorm_raw = vec3(dot(r0.xyz, ln), dot(r1.xyz, ln), dot(r2.xyz, ln));
	float wn_len = length(wnorm_raw);
	vec3 wnorm = (wn_len > 1.0e-5) ? (wnorm_raw / wn_len) : vec3(0.0, 0.0, 1.0);

	// Unified right-handed Z-up 3D world space (East, North, Up) in mesh units.
	float base_h = u_meshParams[11].w;
	vec3 world_pos = vec3(
		(u_meshParams[0].x + u_fpsMesh[3].x) + 0.70710678 * (wpos.x + wpos.y),
		-(2.0 * (u_meshParams[0].y + u_fpsMesh[3].y + 0.86602540 * base_h) + 0.70710678 * (wpos.x - wpos.y)),
		base_h + wpos.z
	);

	gl_Position = mul(u_viewProj, vec4(world_pos, 1.0));

	v_texcoord0 = a_texcoord0.xy;
	v_normal = wnorm;
	v_texcoord1 = vec4(world_pos, wpos.z);
	v_texcoord2 = vec4(wpos, 0.0);
	v_texcoord3 = vec4(skinned ? a_position : (a_position + vec3(17.3, 9.1, 0.0) * floor(a_texcoord0.z + 0.5)), shine);
}
