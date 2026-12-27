$input a_position, a_texcoord0, a_texcoord1, a_texcoord2
$output v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4

#include <bgfx_shader.sh>

// Adaptive 4x4 sub-cell virtual terrain mesh vertex shader.
//   a_position:  xy = displaced tactical screen pixel, z = continuous base depth (z-buffer units)
//   a_texcoord0: xy = cell-local (u, v) in [0, 1], zw = flat diamond atlas texel top-left
//   a_texcoord1: xy = colour table slot texel (lut_x, lut_y), z = shade row, w = surface kind
//   a_texcoord2: x  = flags (depth/ramp/owner/lift), y = virtual height (levels), zw = cell (cx, cy)
uniform vec4 u_terrainParams;

void main()
{
	vec2 pos = a_position.xy;
	gl_Position = mul(u_modelViewProj, vec4(pos, 0.0, 1.0));

	vec2 light_uv = pos * u_terrainParams.xy;
	if (u_terrainParams.z > 0.5) {
		light_uv.y = 1.0 - light_uv.y;
	}

	float u = a_texcoord0.x;
	float v = a_texcoord0.y;
	float local_x = 24.0 + (u - v) * 24.0;
	float local_y = (u + v) * 12.0 - 0.5;

	v_texcoord0 = vec4(local_x, local_y, a_texcoord0.z, a_texcoord0.w);
	v_texcoord1 = vec4(light_uv.x, light_uv.y, a_texcoord1.x, a_texcoord1.y);
	float raw_flags = a_texcoord2.x;
	float box_top = floor(raw_flags / 16384.0);
	float clean_flags = raw_flags - box_top * 16384.0;
	v_texcoord2 = vec4(a_position.z, a_texcoord1.z, clean_flags, a_texcoord1.w);
	v_texcoord3 = vec4(a_texcoord2.z + u, a_texcoord2.w + v, a_texcoord2.z, a_texcoord2.w);
	// z <= -2.0 signals the soft terrain mesh path (distinct from -1.0 mountain cells) and carries virtual height; w stays 0.
	// v_texcoord4.y carries 24.0 + box_top for composited ramp ArtBox lookup.
	v_texcoord4 = vec4(48.0, 24.0 + box_top, -(2.0 + max(a_texcoord2.y, 0.0)), 0.0);
}
