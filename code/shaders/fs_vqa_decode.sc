$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * Colour mode 4 VQA frame reconstruction (gpumovie.cpp, drawn with vs_glow). One fragment is one
 * pixel of the movie frame. s_vqaIndex holds one RG8 texel per block: the codebook entry in 16
 * bits, 0xFFFF for a block the frame leaves as it was, bit 15 set for a masked block.
 * s_vqaCodebook holds the codebook as RGBA8, 512 texels to a row, a block's texels in a row of
 * the block one after the other; alpha 0 is the masked key. Kept blocks and masked key texels are
 * discarded so the persistent target keeps its pixel. u_vqaGeom.xy is the block size in pixels.
 */
SAMPLER2D(s_vqaIndex, 0);
SAMPLER2D(s_vqaCodebook, 1);
uniform vec4 u_vqaGeom;

void main()
{
	vec2 frag = floor(gl_FragCoord.xy);
	vec2 block = floor(frag / u_vqaGeom.xy);
	vec2 inside = frag - block * u_vqaGeom.xy;

	vec4 code = texelFetch(s_vqaIndex, ivec2(int(block.x), int(block.y)), 0);
	float lo = floor(code.x * 255.0 + 0.5);
	float hi = floor(code.y * 255.0 + 0.5);

	if (lo > 254.5 && hi > 254.5) {
		discard;
	}

	float masked = (hi >= 128.0) ? 1.0 : 0.0;
	float entry = (hi - masked * 128.0) * 256.0 + lo;
	float texel = entry * (u_vqaGeom.x * u_vqaGeom.y) + inside.y * u_vqaGeom.x + inside.x;
	float row = floor(texel / 512.0);
	float col = texel - row * 512.0;

	vec4 c = texelFetch(s_vqaCodebook, ivec2(int(col), int(row)), 0);
	if (masked > 0.5 && c.a < 0.5) {
		discard;
	}

	gl_FragColor = vec4(c.rgb, 1.0);
}
