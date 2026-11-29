$input v_color0, v_texcoord0

#include <bgfx_shader.sh>

/*
 * Sharp bilinear present (bgfxbackend.cpp Backend_Submit_Present, ScaleMode=PixelArt at a
 * non-integer output scale) and camera zoom at a fractional factor (Submit_Tactical_Zoom). Each
 * source texel stays flat except for a blend band one output pixel wide at its border. The
 * sampler is bilinear; vs_shroud is the vertex shader.
 *
 * u_sharp        x,y source size in texels, z,w output pixels per source texel (clamped to >= 1)
 * u_sharpClamp   x,y min and z,w max texture coordinate of the taps, at texel centres; z <= x
 *                takes the whole texture (the camera zoom keeps its taps inside the shown view)
 */
SAMPLER2D(s_tex, 0);
uniform vec4 u_sharp;
uniform vec4 u_sharpClamp;

void main()
{
	vec2 size = u_sharp.xy;
	vec2 scale = max(u_sharp.zw, vec2(1.0, 1.0));
	// Measured from texel centres, so base is the border between two texels and f = 0.5 sits on it.
	vec2 pos = v_texcoord0 * size + 0.5;
	vec2 base = floor(pos);
	vec2 f = clamp((pos - base - 0.5) * scale + 0.5, 0.0, 1.0);
	vec2 uv = (base + f - 0.5) / size;
	if (u_sharpClamp.z > u_sharpClamp.x) {
		uv = clamp(uv, u_sharpClamp.xy, u_sharpClamp.zw);
	}
	vec4 c = texture2D(s_tex, uv);
	gl_FragColor = vec4(c.rgb, 1.0);
}
