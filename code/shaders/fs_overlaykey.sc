$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * GPU world view, CPU overlay layer (gpupost.cpp GpuPost_Submit_Keyed_Frame, drawn with
 * vs_glow). While the view replaces the CPU picture of the tactical view, the CPU composite
 * there holds only the overlay set (text, pips, markers, rubber band, ...) over a key colour.
 * This draws the frame texture over the world target and leaves the key pixels out.
 * v_texcoord0 is the frame texture coordinate, u_overlayKey.rgb the key as the frame texture
 * samples it, u_overlayKey.a the per-channel tolerance (less than half a 6-bit step).
 */
SAMPLER2D(s_overlayFrame, 0);
uniform vec4 u_overlayKey;

void main()
{
	vec3 c = texture2D(s_overlayFrame, v_texcoord0).rgb;
	vec3 d = abs(c - u_overlayKey.rgb);
	if (max(d.x, max(d.y, d.z)) < u_overlayKey.a) {
		discard;
	}
	gl_FragColor = vec4(c, 1.0);
}
