$input a_position, i_data0, i_data1, i_data2
$output v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3, v_texcoord4

#include <bgfx_shader.sh>
#include "terrain_code.sh"

// One terrain quad per instance (a Draw_Tile diamond or its extra image), drawn over a unit quad.
//   i_data0: xy = top left in tactical pixels, zw = size in pixels
//   i_data1: xy = atlas texel of the image's top left, zw = colour table texel of the drawer's slot
//   i_data2: x = base depth in z-buffer units, y = shade word and w = cell word (terrain_code.sh: shade row, rock face, mountain,
//            surface kind, light map; the cell, for the per-cell fields, and the picture's motion),
//            z = flags (1 depth tested, 2 extra image)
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
	TerrainCode code = Terrain_Code(i_data2.y, i_data2.w);
	float cx = code.Cell.x;
	float cy = code.Cell.y;

	v_texcoord0 = vec4(local.x, local.y, i_data1.x, i_data1.y);
	v_texcoord1 = vec4(light_uv.x, light_uv.y, i_data1.z, i_data1.w);
	v_texcoord2 = vec4(i_data2.x, code.Shade, i_data2.z, code.Kind);
	// The map position of this point of the diamond, in cells: its top corner is the cell's
	// corner; one cell along X is (+24, +12) pixels, along Y (-24, +12). Linear over the quad, so
	// the interpolated value is exact per pixel.
	float du = (local.x - 24.0) / 24.0;
	float dv = local.y / 12.0;
	// zw: the cell itself, for the cell light field (also on an extra image, whose xy mean nothing).
	v_texcoord3 = vec4(cx + 0.5 * (dv + du), cy + 0.5 * (dv - du), cx, cy);
	// The image's size in pixels, so a pixel's neighbourhood can stay inside its own image in the atlas; z is 1 with TERRAIN_FLAG_ROCK_FACE, -1 with TERRAIN_FLAG_MOUNTAIN, w the picture's motion, 16 times 1 and the places where its light ends more when it has a light map, 4096 more when that holds the light of lamps.
	v_texcoord4 = vec4(i_data0.z, i_data0.w, code.RockFace - code.Mountain, code.Motion + 16.0 * code.Light + 4096.0 * code.Lamps);
}
