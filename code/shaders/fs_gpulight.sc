$input v_texcoord0, v_texcoord1, v_texcoord2, v_texcoord3

#include <bgfx_shader.sh>

// The GPU AlphaBuffer: value / 127 per pixel, cleared to 1.0 (127).
//
// Mode 0, one cell (Draw_Shroud_Or_Fog_Shape then Draw_Fog_Shape, cell.cpp):
//   shroud: every byte but 0xFE replaces the value.
//   fog:    every byte <= 0x7F gives max(0, value + byte - 127) (127 + byte - 127 = byte).
//   Written with blending off. Exact because the shroud and fog footprints of different cells
//   never overlap (Shroud_Tiles_Are_Disjoint in tactical.cpp), so a pixel only ever sees its own
//   cell's two shapes, in the CPU's order.
// Mode 1, one alpha shape (AlphaShapeClass::Draw_All): value = min(255, floor(value * byte / 127)).
//   Blend (ONE, SRC_ALPHA): out = -bias + dst * byte / 127. With bias = (0.5 - 0.5/127) / 127 the
//   consumers' round(L * 127) yields the CPU's floor for one shape over an integer value
//   (needs an R32F target; w is 0 on R16F). The 255 clamp is left to the consumers.
SAMPLER2D(s_lightAtlas, 0);

// x = mode, yz = 1 / atlas size, w = floor bias for alpha shapes.
uniform vec4 u_lightParams;

void main()
{
	vec2 texel = floor(v_texcoord0.xy);

	if (u_lightParams.x > 0.5) {
		float px = floor(texture2DLod(s_lightAtlas, (v_texcoord1.xy + texel + 0.5) * u_lightParams.yz, 0.0).r * 255.0 + 0.5);
		gl_FragColor = vec4(-u_lightParams.w, 0.0, 0.0, px / 127.0);
	} else {
		float value = 127.0;
		float wrote = 0.0;

		vec2 s_texel = texel - v_texcoord1.zw;
		if (s_texel.x >= 0.0 && s_texel.y >= 0.0 && s_texel.x < v_texcoord2.x && s_texel.y < v_texcoord2.y) {
			float spx = floor(texture2DLod(s_lightAtlas, (v_texcoord1.xy + s_texel + 0.5) * u_lightParams.yz, 0.0).r * 255.0 + 0.5);
			if (spx < 253.5 || spx > 254.5) {
				value = spx;
				wrote = 1.0;
			}
		}

		vec2 f_texel = texel - v_texcoord3.xy;
		if (f_texel.x >= 0.0 && f_texel.y >= 0.0 && f_texel.x < v_texcoord3.z && f_texel.y < v_texcoord3.w) {
			float fpx = floor(texture2DLod(s_lightAtlas, (v_texcoord2.zw + f_texel + 0.5) * u_lightParams.yz, 0.0).r * 255.0 + 0.5);
			if (fpx < 127.5) {
				value = max(0.0, value + fpx - 127.0);
				wrote = 1.0;
			}
		}

		if (wrote < 0.5) {
			discard;
		}
		gl_FragColor = vec4(value / 127.0, 0.0, 0.0, 1.0);
	}
}
