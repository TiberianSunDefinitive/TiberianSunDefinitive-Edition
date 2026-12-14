/*
 * Shared by the experimental scalers of the camera zoom (fs_ws_xbr.sc, fs_ws_xbrz.sc,
 * fs_ws_hqx.sc): the uniforms of fs_wscale.sc and its interface rule. Each is drawn by
 * bgfxbackend.cpp Submit_World_Filter in VIEW_ZOOM over the battlefield right after the standard
 * magnification, from the same 1x scene sampled point, so it replaces today's pixel only where it
 * writes.
 *
 * The interface drawn over the world at 1x (health bars, brackets, text, order lines) wrote its
 * coverage into the scene's alpha this present, and the world is alpha 0. A screen pixel whose
 * standard footprint, or the texel the filter centres on, holds interface is discarded, so it keeps
 * the standard pixel drawn before (bit for bit today's); every other tap that lands on the
 * interface takes the centre texel's colour. No interface colour reaches a world pixel.
 *
 * u_wsGeom0  x,y the shown part's top left in scene texels, z,w screen pixels per texel
 * u_wsGeom1  x,y the battlefield's top left in screen pixels, z,w the filter's origin shift in texels
 * u_wsClamp  x,y first and z,w last texel the taps may read (the shown part of the view)
 * u_wsParam  x mode, y 1 at a whole zoom on a whole origin, z unused here, w 1 paints written pixels magenta
 * u_wsSize   x,y scene size in texels
 */
SAMPLER2D(s_tex, 0);
uniform vec4 u_wsGeom0;
uniform vec4 u_wsGeom1;
uniform vec4 u_wsClamp;
uniform vec4 u_wsParam;
uniform vec4 u_wsSize;

vec4 wsFetch(vec2 t)
{
	vec2 c = clamp(t, u_wsClamp.xy, u_wsClamp.zw);
	return texture2DLod(s_tex, (c + 0.5) / u_wsSize.xy, 0.0);
}

float wsUi(vec2 t)
{
	return step(0.5 / 255.0, wsFetch(t).a);
}

// A filter tap: an interface texel gives the centre's colour.
vec3 wsTap(vec2 t, vec3 centre)
{
	vec4 s = wsFetch(t);
	return mix(s.rgb, centre, step(0.5 / 255.0, s.a));
}

vec2 wsZoom()
{
	return max(u_wsGeom0.zw, vec2(1.0, 1.0));
}

// The filter's sampling position of the pixel centred at fc (gl_FragCoord.xy, which only main can read), in
// scene texels (the origin shift included).
vec2 wsPos(vec2 fc)
{
	vec2 pstd = u_wsGeom0.xy + (fc - u_wsGeom1.xy) / wsZoom();
	return pstd + u_wsGeom1.zw;
}

// Above 0 when the pixel's standard footprint or the filter's centre texel holds interface.
float wsCovered(vec2 fc)
{
	vec2 pstd = u_wsGeom0.xy + (fc - u_wsGeom1.xy) / wsZoom();
	bool exact = u_wsParam.y > 0.5;
	vec2 s0 = exact ? floor(pstd) : floor(pstd - 0.5);
	vec2 s1 = exact ? s0 : s0 + 1.0;
	return wsUi(s0) + wsUi(vec2(s1.x, s0.y)) + wsUi(vec2(s0.x, s1.y)) + wsUi(s1) + wsUi(floor(wsPos(fc)));
}

vec4 wsOut(vec3 res)
{
	if (u_wsParam.w > 0.5) {
		res = vec3(1.0, 0.0, 1.0);
	}
	return vec4(res, 1.0);
}
