$input a_position, i_data0, i_data1, i_data2, i_data3
$output v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>

// One light instance over a unit quad.
//   i_data0: xy = top left in tactical pixels, zw = size in pixels
//   i_data1: xy = atlas texel of the first shape, zw = its offset inside the quad
//   i_data2: xy = size of the first shape, zw = atlas texel of the second shape
//   i_data3: xy = offset of the second shape inside the quad, zw = its size
// Cells: first shape = SHROUD.SHP (or FOG.SHP) frame, second = FOG.SHP frame. Alpha shapes: first only.
void main()
{
	vec2 local = a_position * i_data0.zw;
	gl_Position = mul(u_modelViewProj, vec4(i_data0.xy + local, 0.0, 1.0));
	v_texcoord0 = vec4(local.x, local.y, 0.0, 0.0);
	v_texcoord1 = i_data1;
	v_texcoord2 = i_data2;
	v_texcoord3 = i_data3;
}
