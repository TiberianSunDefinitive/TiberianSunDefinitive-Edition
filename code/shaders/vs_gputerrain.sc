$input a_position, i_data0, i_data1, i_data2
$output v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4

#include <bgfx_shader.sh>

// One terrain quad per instance (a Draw_Tile diamond or its extra image), drawn over a unit quad.
//   i_data0: xy = top left in tactical pixels, zw = size in pixels
//   i_data1: xy = atlas texel of the image's top left, zw = colour table texel of the drawer's slot
//   i_data2: x = base depth in z-buffer units, y = shade row (+ 1024 for flat rocky cliff face), z = flags (1 depth tested, 2 extra image),
//            w = surface code: low 6 bits the kind (0 none, 1 water, 32 wet pavement), above them,
//            for water, the cell (x + 512 y), so the shader can read the per-cell water field.
// xy = 1 / tactical size, z = 1 when the target's origin is bottom left.
uniform vec4 u_terrainParams;

void main()
{
	vec2 local = a_position * i_data0.zw;
	vec2 pos = i_data0.xy + local;
	gl_Position = mul(u_modelViewProj, vec4(pos, 0.0, 1.0));

	vec2 light_uv = pos * u_terrainParams.xy;
	if (u_terrainParams.z > 0.5) {
		light_uv.y = 1.0 - light_uv.y;
	}

	// Decoded here, from the exact per-instance value (not interpolated): the kind and the cell.
	float code = i_data2.w;
	float rest = floor(code / 64.0);
	float kind = code - rest * 64.0;
	float cy = floor(rest / 512.0);
	float cx = rest - cy * 512.0;

	float rock_face = floor(i_data2.y / 1024.0);
	float shade_val = i_data2.y - rock_face * 1024.0;
	v_texcoord0 = vec4(local.x, local.y, i_data1.x, i_data1.y);
	v_texcoord1 = vec4(light_uv.x, light_uv.y, i_data1.z, i_data1.w);
	v_texcoord2 = vec4(i_data2.x, shade_val, i_data2.z, kind);
	// The map position of this point of the diamond, in cells: its top corner is the cell's
	// corner; one cell along X is (+24, +12) pixels, along Y (-24, +12). Linear over the quad, so
	// the interpolated value is exact per pixel.
	float du = (local.x - 24.0) / 24.0;
	float dv = local.y / 12.0;
	// zw: the cell itself, for the cell light field (also on an extra image, whose xy mean nothing).
	v_texcoord3 = vec4(cx + 0.5 * (dv + du), cy + 0.5 * (dv - du), cx, cy);
	// The image's size in pixels, so a pixel's neighbourhood can stay inside its own image in the atlas; z carries TERRAIN_FLAG_ROCK_FACE.
	v_texcoord4 = vec4(i_data0.z, i_data0.w, rock_face, 0.0);
}
