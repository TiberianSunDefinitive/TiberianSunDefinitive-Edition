$input a_position, a_normal, a_texcoord0, a_texcoord1, a_color0
$output v_worldPos, v_normal, v_texcoord0, v_texcoord1, v_color0

#include <bgfx_shader.sh>

// 3D perspective terrain + cliff skirt + water vertex shader.
//   a_position:  world (East, North, Up) in mesh units
//   a_normal:    world unit normal
//   a_texcoord0: xy = cell-local (u, v) in [0, 1] (or wall UV), zw = tile atlas base (ax, ay)
//   a_texcoord1: xy = map cell continuous (cx + u, cy + v), z = mode + 16 * sheet_layer, w = lut_slot
//   a_color0:    rgb = cell light tint * brightness, a = visibility (1 clear, 0.55 fogged, 0.08 shrouded)
void main()
{
	gl_Position = mul(u_viewProj, vec4(a_position, 1.0));
	v_worldPos = a_position;
	v_normal = a_normal;
	v_texcoord0 = a_texcoord0;
	v_texcoord1 = a_texcoord1;
	v_color0 = a_color0;
}
