/*
 * The displaced water field (waterdisp.cpp, waterdispmath.h, docs/gpu_water_displacement.md): shared by the passes that step
 * it, push it and turn it into the gradient the water is drawn with. A field texel a (whole numbers, the map's axes, 8 a cell)
 * lies at a modulo the texture's side. Two layers of waves share a texel: x the fast one (blasts, surges), z the slow one
 * (wakes), y and w each one's height a step before. Heights are ground pixels.
 */
// x 1 / side of the field (texels), y 1 / side of the shore mask (texels), z mask range (cells), w drag at the window's rim.
uniform vec4 u_wdGrid;
// The texels that may be read as neighbours: x0, y0, x1, y1 (past the last).
uniform vec4 u_wdBounds;

SAMPLER2D(s_wdState, 0);
SAMPLER2D(s_wdFoam, 1);
SAMPLER2D(s_wdMask, 2);

vec4 Wd_State(vec2 a)
{
	return texture2DLod(s_wdState, a * u_wdGrid.x, 0.0);
}

/*
 * The shore mask has 4 texels a cell, so the texel's eight neighbours lie in four of its texels: low and high column by low and
 * high row. Returned as x low low, y high low, z low high, w high high: water depth in cells, 0 on land.
 */
vec4 Wd_Mask4(vec2 i)
{
	vec2 low = floor((i - 1.0) * 0.5);
	vec4 m;
	m.x = texture2DLod(s_wdMask, (low + vec2(0.5, 0.5)) * u_wdGrid.y, 0.0).r;
	m.y = texture2DLod(s_wdMask, (low + vec2(1.5, 0.5)) * u_wdGrid.y, 0.0).r;
	m.z = texture2DLod(s_wdMask, (low + vec2(0.5, 1.5)) * u_wdGrid.y, 0.0).r;
	m.w = texture2DLod(s_wdMask, (low + vec2(1.5, 1.5)) * u_wdGrid.y, 0.0).r;
	return m * u_wdGrid.z;
}

// 1 where the neighbour at offset o (-1, 0 or 1 each way) of texel i is water inside the bounds.
float Wd_Open(vec4 m, vec2 i, vec2 o)
{
	vec2 odd = i - 2.0 * floor(i * 0.5);
	vec2 high = vec2((o.x > 0.5 || (o.x > -0.5 && odd.x < 0.5)) ? 1.0 : 0.0, (o.y > 0.5 || (o.y > -0.5 && odd.y < 0.5)) ? 1.0 : 0.0);
	float d = mix(mix(m.x, m.y, high.x), mix(m.z, m.w, high.x), high.y);
	vec2 n = i + o;
	float inside = (n.x >= u_wdBounds.x && n.y >= u_wdBounds.y && n.x < u_wdBounds.z && n.y < u_wdBounds.w) ? 1.0 : 0.0;
	return (d > 0.0) ? inside : 0.0;
}

// The water's depth at the texel, read smoothly between the mask's water texels alone, so a cliff's foot is not a beach.
float Wd_Depth(vec4 m, vec2 i)
{
	vec2 odd = i - 2.0 * floor(i * 0.5);
	vec2 f = mix(vec2(0.75, 0.75), vec2(0.25, 0.25), odd);
	vec4 w = vec4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y) * step(vec4(0.0001, 0.0001, 0.0001, 0.0001), m);
	return dot(w, m) / max(w.x + w.y + w.z + w.w, 0.0001);
}
