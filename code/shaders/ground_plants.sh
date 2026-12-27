/*
 * Low plants strewn over the ground of sheets (groundplants.h, gputerrain.cpp Plants_*), for fs_gputerrain.sc with TERRAIN_SHEETS. The lower part
 * of s_sheetNoise holds for each half cell the list of the plants whose pictures touch it, back to front: four entries of 16 bits in two texels,
 * 0 for none. An entry is the place of the plant's root from the half cell's corner in eighths of a cell (five bits each, 12 added) and its
 * picture. A picture is body over shadow, premultiplied, its root always at the same place in it; what glows of it lies below all of them.
 *   u_plants[0]: the pictures' place in the tile atlas, the size of one (1x pixels); [1]: the root's place in it, how many stand in a row, 1 while
 *     there are any; [2]: how far below its picture what glows of it lies, how much of the wind a top takes, 1 / the height of such a top, by how
 *     much of its size a plant may be smaller than its picture
 */
uniform vec4 u_plants[3];

// Lays the plant of an entry of a half cell's list over `under` (premultiplied). at: the pixel's place in it, in cells; shines grows by what glows of it.
vec4 Plants_One(float entry, vec2 block, vec2 at, vec2 wind, vec4 under, inout float shines)
{
	float picture = floor(entry * (1.0 / 1024.0)) - 1.0;
	vec2 root = vec2(mod(entry, 32.0), mod(floor(entry * (1.0 / 32.0)), 32.0)) - 12.0;
	vec2 d = at - root * 0.125;
	float size = 1.0 - u_plants[2].w * fract(dot(block * 4.0 + root, vec2(0.7548777, 0.5698403)));
	// Every other root lies on half a pixel, where a picture at 1x would blur.
	vec2 p = vec2((d.x - d.y) * 24.0, (d.x + d.y) * 12.0 + 0.5 * mod(root.x + root.y, 2.0)) / size + u_plants[1].xy;
	p -= wind * (u_plants[2].y * clamp((u_plants[1].y - p.y) * u_plants[2].z, 0.0, 1.3));
	vec2 rim = vec2(0.3, 0.3);
	if (picture < -0.5 || p.x < rim.x || p.y < rim.y || p.x > u_plants[0].z - rim.x || p.y > u_plants[0].w - rim.y) {
		return under;
	}
	vec2 field = vec2(mod(picture, u_plants[1].z), floor(picture / u_plants[1].z)) * u_plants[0].zw + p;
	vec4 c = Sheet_Tile_Texel(u_plants[0].xy, field);
	// Of so small a plant half the glow is enough: with all of it single pixels stand out white at night.
	shines = max(shines * (1.0 - c.a), 0.5 * Sheet_Tile_Texel(u_plants[0].xy, field + vec2(0.0, u_plants[2].x)).r);
	return c + under * (1.0 - c.a);
}

// The tile's own picture `under` with the low plants at the map place q (cells) over it.
vec4 Plants_Over(vec4 under, vec2 q, vec2 wind, inout float shines)
{
	vec2 block = clamp(floor(q * 2.0), vec2(0.0, 0.0), u_field.xx * 2.0 - 1.0);
	vec2 at = q - block * 0.5;
	vec2 uv = vec2(block.x * 2.0 + 0.5, block.y + u_field.x + 0.5) * u_field.y * vec2(0.25, 1.0 / 3.0);
	vec4 two = floor(texture2DLod(s_sheetNoise, uv, 0.0) * 255.0 + 0.5);
	if (two.r + two.g < 0.5) {
		return under;
	}
	under = Plants_One(two.r + two.g * 256.0, block, at, wind, under, shines);
	if (two.b + two.a > 0.5) {
		under = Plants_One(two.b + two.a * 256.0, block, at, wind, under, shines);
		two = floor(texture2DLod(s_sheetNoise, uv + vec2(u_field.y * 0.25, 0.0), 0.0) * 255.0 + 0.5);
		if (two.r + two.g > 0.5) {
			under = Plants_One(two.r + two.g * 256.0, block, at, wind, under, shines);
			if (two.b + two.a > 0.5) {
				under = Plants_One(two.b + two.a * 256.0, block, at, wind, under, shines);
			}
		}
	}
	return under;
}
