$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * GPU world view effects drawn through one of the CPU's own 8-bit maps (gpupost.cpp
 * GpuPost_Fx_Map, drawn with vs_worldfx). v_texcoord0 is the map texel under the pixel (atlas
 * pixels), v_texcoord1.x the kind.
 *
 *  0  gain:     the spot light ramp (ovrlight.cpp): dst * (1 + s / 256) where the map byte s is
 *               not zero; drawn with the gain blend (DST_COLOR, ONE).
 *  1  displace: the ion blast shockwave (ionblast.cpp): the map byte is a signed spiral index;
 *               above zero, the pixel is replaced by the scene copy's pixel at the index's
 *               offset (x, 2y, the CPU's doubled row step), if that pixel lies in the view
 *               (Fetch_In_View). Drawn without blending, depth tested like the CPU's draw_z.
 *               v_texcoord1.y is how many target pixels a world pixel has each way.
 * u_fxMap: xy = 1 / map atlas size, zw = 1 / scene copy size (the copy is the view's size).
 */
SAMPLER2D(s_fxMap, 0);
SAMPLER2D(s_fxScene, 1);
uniform vec4 u_fxMap;

void main()
{
	float s = floor(texture2DLod(s_fxMap, (floor(v_texcoord0) + 0.5) * u_fxMap.xy, 0.0).r * 255.0 + 0.5);

	if (v_texcoord1.x < 0.5) {
		if (s < 0.5) {
			discard;
		}
		float gain = s / 256.0;
		gl_FragColor = vec4(gain, gain, gain, 1.0);
		return;
	}

	// Signed byte: 128..255 are negative (the map's -1 fill), 0 is the centre (no move).
	if (s < 0.5 || s > 127.5) {
		discard;
	}

	// Spiral_Index_To_Point (ionblast.cpp): concentric square rings of 8 * layer points.
	float index = s - 1.0;
	float layer = 1.0;
	for (int k = 0; k < 8; k++) {
		if (index >= 8.0 * layer) {
			index -= 8.0 * layer;
			layer += 1.0;
		}
	}
	vec2 offset;
	if (index < 2.0 * layer + 1.0) {
		offset = vec2(layer, index - layer);
	} else if (index < 4.0 * layer + 1.0) {
		offset = vec2(3.0 * layer - index, layer);
	} else if (index < 6.0 * layer + 1.0) {
		offset = vec2(-layer, 5.0 * layer - index);
	} else {
		offset = vec2(index - 7.0 * layer, -layer);
	}
	offset.y *= 2.0;

	vec2 view_size = vec2(1.0, 1.0) / u_fxMap.zw;
	vec2 at = floor(gl_FragCoord.xy) + offset * v_texcoord1.y;
	if (at.x < 0.0 || at.y < 0.0 || at.x >= view_size.x || at.y >= view_size.y) {
		discard;
	}
	gl_FragColor = vec4(texture2DLod(s_fxScene, (at + 0.5) * u_fxMap.zw, 0.0).rgb, 1.0);
}
