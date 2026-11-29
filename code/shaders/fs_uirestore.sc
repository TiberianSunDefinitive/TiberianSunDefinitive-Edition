$input v_color0, v_texcoord0, v_texcoord1

#include <bgfx_shader.sh>

/*
 * Interface protection on the normal display path (gpupost.cpp GpuPost_Submit_Ui_Restore, drawn
 * with vs_glow; weather_audit.md section 9). The CPU composite holds the interface (health bars,
 * pips, brackets, text, order lines, tracers, ...) baked into the battlefield, and the weather
 * grade, clouds, dust veil and lightning flash are applied to the whole view after the upload.
 * This puts the frame texture's own, ungraded pixel back wherever the interface mask is set, so
 * those pixels come through exactly as the CPU drew them. Elsewhere it draws nothing.
 * v_texcoord0 is the frame (and mask) texture coordinate; both are sampled point.
 */
SAMPLER2D(s_uiFrame, 0);
SAMPLER2D(s_uiMask, 1);

void main()
{
	if (texture2D(s_uiMask, v_texcoord0).r < 0.5) {
		discard;
	}
	gl_FragColor = vec4(texture2D(s_uiFrame, v_texcoord0).rgb, 1.0);
}
