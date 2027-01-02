$input v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"

// Perspective FPS fragment shader for all GpuMesh 3D models.
// Uses hardware Z-buffer (no gl_FragDepth), real perspective eye vector, and atmospheric fog.
SAMPLER2D(s_meshAlbedo, 0);
SAMPLER2D(s_meshMask,   1);
SAMPLER2D(s_meshDetail, 5);
SAMPLER2D(s_meshNight,  7);

uniform vec4 u_fpsMesh[4];	// [0] EyeWorld.xyz, 0; [1] FogColor.xyz, FogDensity; [2] FogStart, FogEnd, Night, 0; [3] TacPixelX, TacPixelY, 0, 0

void main()
{
	vec2 uv = v_texcoord0;
	vec4 alb = texture2DBias(s_meshAlbedo, uv, u_meshParams[9].w);
	if (u_meshParams[12].z > 0.0 && Plant_Cut(alb.a, v_texcoord3.w, v_texcoord2.xy)) {
		discard;
	}
	if (Mesh_Lod_Dither_Clip(gl_FragCoord.xy, u_meshParams[16].w)) {
		discard;
	}
	if (Mesh_Sunk(v_texcoord1.w)) {
		discard;
	}

	vec4 msk = Mesh_Open(texture2DBias(s_meshMask, uv, u_meshParams[9].w));
	Mesh_Shine(v_texcoord3.w, alb, msk);

	vec3 world_pos = v_texcoord1.xyz;
	vec3 to_eye_w = u_fpsMesh[0].xyz - world_pos;
	float dist = length(to_eye_w);
	vec3 eye_dir_w = (dist > 1.0e-4) ? (to_eye_w / dist) : vec3(0.0, 1.0, 0.0);

	// Inverse +45 deg rotation maps unified (East, North, Up) view vector into mesh axes.
	vec3 to_viewer = normalize(vec3(
		0.70710678 * (eye_dir_w.x - eye_dir_w.y),
		0.70710678 * (eye_dir_w.x + eye_dir_w.y),
		eye_dir_w.z
	));

	vec3 wnorm = normalize(v_normal);
	// Two-sided lighting for thin leaves/wrecks/open meshes.
	float face_sign = (dot(wnorm, to_viewer) < -0.05 && (u_meshParams[12].z > 0.0 || u_meshParams[16].x > 0.0)) ? -1.0 : 1.0;
	wnorm *= face_sign;

	float metal = 0.0;
	float rough = clamp(msk.b, 0.08, 0.95);
	if (u_meshParams[11].x > 0.5) {
		vec4 detail = texture2DBias(s_meshDetail, uv, u_meshParams[9].w);
		metal = detail.b;
	}
	if (u_meshParams[24].x > 0.005) {
		float up_wet = smoothstep(0.35, 0.85, wnorm.z) * mix(0.25, 1.0, smoothstep(0.35, 0.95, msk.a));
		rough = mix(rough, min(rough, 0.22), clamp(u_meshParams[24].x * up_wet * 0.75, 0.0, 1.0));
	}

	float ao = mix(0.58, 1.0, msk.a) * Mesh_Contact_AO(wnorm, v_texcoord1.w);
	vec3 base = Mesh_Paint(alb, msk);

	// Real 3D sun + hemisphere + perspective specular lighting.
	vec3 sun_m = normalize(u_meshParams[3].xyz);
	float ndl = clamp((dot(wnorm, sun_m) + 0.22) / 1.22, 0.0, 1.0);
	float shade = 0.44 + 0.14 * (1.0 + wnorm.z) + 0.78 * ndl;
	vec3 k = Mesh_Contrast(shade);
	if (u_meshParams[23].w > 0.5) {
		float shadow_side = 1.0 - clamp(dot(wnorm, sun_m), 0.0, 1.0);
		vec3 hemi = mix(vec3(1.03, 1.00, 0.96), vec3(0.92, 0.96, 1.06), clamp(wnorm.z * 0.5 + 0.5, 0.0, 1.0));
		k *= mix(vec3(1.0, 1.0, 1.0), hemi, 0.55 * shadow_side);
	}

	vec3 half_v = normalize(sun_m + to_viewer);
	float spec_pow = mix(72.0, 10.0, rough);
	float spec = pow(max(dot(wnorm, half_v), 0.0), spec_pow) * (1.0 - rough) * mix(0.42, 0.85, metal) * u_meshParams[3].w;
	vec3 rim = Mesh_Vehicle_Rim(wnorm, to_viewer, base, rough, metal, 1.0);
	vec3 lit = (base * k + u_meshParams[9].rgb * Mesh_Sheen(base) * spec + rim) * ao * u_meshParams[2].rgb;

	// Emissive lamps and night windows.
	vec3 emis_keep = (u_meshParams[16].x <= 0.0) ? (base * (msk.g * 1.15 * u_meshParams[23].z)) : vec3(0.0, 0.0, 0.0);
	if (u_meshParams[23].x > 0.5 && u_meshParams[23].y > 0.0 && u_meshParams[16].x <= 0.0) {
		vec3 ng = texture2DBias(s_meshNight, uv, u_meshParams[9].w).rgb;
		float nw = smoothstep(0.15, 0.60, max(ng.r, max(ng.g, ng.b))) * u_meshParams[23].y;
		vec3 night_lit = ng * nw;
		lit = max(lit, night_lit);
		emis_keep = max(emis_keep, night_lit);
	}
	lit = max(lit, emis_keep);
	lit = Mesh_Burnt(lit, msk.r, v_texcoord3.xyz);
	if (u_meshParams[16].x <= 0.0) {
		lit = Mesh_Shown(lit, emis_keep, msk.g);
	}
	lit = Mesh_Overlay(lit, v_texcoord2.xy, v_texcoord1.w);

	// Distance fog matching terrain and sky horizon.
	float fog_d = max(dist - u_fpsMesh[2].x, 0.0);
	float fog_f = 1.0 - exp(-fog_d * u_fpsMesh[1].w);
	float far_fade = smoothstep(u_fpsMesh[2].y * 0.78, u_fpsMesh[2].y, dist);
	fog_f = clamp(max(fog_f, far_fade), 0.0, 1.0);
	vec3 color = mix(lit, u_fpsMesh[1].xyz, fog_f);

	gl_FragColor = vec4(clamp(color, vec3(0.0, 0.0, 0.0), vec3(1.0, 1.0, 1.0)), 1.0);
}
