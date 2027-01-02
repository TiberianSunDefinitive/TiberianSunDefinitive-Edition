$input a_position, a_normal, a_texcoord0, i_data0, i_data1, i_data2, i_data3
$output v_texcoord0, v_normal, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4, v_texcoord5

#include <bgfx_shader.sh>
#include "gpumesh_common.sh"
#include "veins3d.sh"

// Perspective FPS instanced Tiberium crystal & 3D vein vertex shader.
uniform vec4 u_fpsMesh[4];	// [0] EyeWorld.xyz, 0; [1] FogColor.xyz, FogDensity; [2] FogStart, FogEnd, Night, 0; [3] TacPixelX, TacPixelY, 0, 0

float Fps_Tib_Ground(vec4 corner, vec2 at)
{
	vec2 uv = clamp(vec2(0.5, 0.5) + vec2(at.x, -at.y) / 33.94112550, vec2(0.0, 0.0), vec2(1.0, 1.0));
	return mix(mix(corner.x, corner.y, uv.x), mix(corner.w, corner.z, uv.x), uv.y);
}

vec2 Fps_Tib_Turned(vec2 v, float k)
{
	vec2 cs = (k < 0.5) ? vec2(1.0, 0.0) : ((k < 1.5) ? vec2(0.0, 1.0) : ((k < 2.5) ? vec2(-1.0, 0.0) : vec2(0.0, -1.0)));
	return vec2(cs.x * v.x - cs.y * v.y, cs.y * v.x + cs.x * v.y);
}

void main()
{
	float stands = clamp(i_data0.w - a_texcoord0.z + 1.0, 0.0, 1.0);
	float up = a_position.z - (1.0 - stands) * (max(a_texcoord0.w, 0.0) + 0.5);
	vec2 at = Fps_Tib_Turned(a_position.xy, i_data2.x);
	vec3 vein_tint = vec3_splat(1.0);
	vec2 strand = vec2(0.0, 1.0);
	vec3 wnorm = normalize(vec3(Fps_Tib_Turned(a_normal.xy, i_data2.x), a_normal.z));
	bool vein = u_meshParams[14].w > 0.5;
	float own_glow = i_data2.y;
	if (vein) {
		at = a_position.xy;
		wnorm = a_normal;
		up = a_position.z;
		stands = 1.0;
		vec4 look = i_data2;
		own_glow = 2.0 * fract(abs(look.x));
		look.x = sign(look.x) * floor(abs(look.x));
		Vein_Pose(i_data0, i_data1, look, own_glow, a_texcoord0, at, up, wnorm, vein_tint, strand);
	}
	vec3 wpos = vec3(at, Fps_Tib_Ground(i_data1, at) + up);

	float base_h = (-i_data0.z - 1.0) * 1.15470054;
	vec3 world_pos = vec3(
		(i_data0.x + u_fpsMesh[3].x) + 0.70710678 * (wpos.x + wpos.y),
		-(2.0 * (i_data0.y + u_fpsMesh[3].y + 0.86602540 * base_h) + 0.70710678 * (wpos.x - wpos.y)),
		base_h + wpos.z
	);

	gl_Position = mul(u_viewProj, vec4(world_pos, 1.0));
	if (stands <= 0.0) {
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
	}

	vec2 paint = vein ? (floor(a_texcoord0.xy * 256.0) + 0.5) / 256.0 : a_texcoord0.xy;
	v_texcoord0 = vec4(paint, i_data0.z, own_glow);
	v_normal = wnorm;
	v_texcoord1 = vec4(world_pos, wpos.z);
	v_texcoord2 = vec4(wpos, up);
	v_texcoord4 = strand;
	v_texcoord5 = i_data3.xyz;
	v_texcoord3 = vein ? vein_tint : vec3(at.x + 7.0 * i_data2.z, at.y + 3.0 * i_data2.z, up);
}
