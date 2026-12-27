#ifndef TERRAIN_CODE_SH
#define TERRAIN_CODE_SH

/*
 * What a terrain instance carries in its shade word (i_data2.y) and its cell word (i_data2.w); gpufield.h makes both.
 */
struct TerrainCode
{
	float Shade;		// The shade row, 0 .. 255.
	float RockFace;		// 1 on a flat rocky cliff face,
	float Mountain;		// 1 on a mountain's block.
	float Kind;			// The surface kind, 0 .. 63.
	float Light;		// 0 without a light map, else 1 and the places where its light ends (growthlight.h).
	float Lamps;		// 1 when that light map holds the light of lamps.
	float Motion;		// The picture's motion (motionmap.h), 0 .. 15.
	vec2 Cell;
};

TerrainCode Terrain_Code(float shade_word, float cell_word)
{
	TerrainCode c;
	c.Light = floor(shade_word / 65536.0);
	float left = shade_word - c.Light * 65536.0;
	c.Kind = floor(left / 1024.0);
	left -= c.Kind * 1024.0;
	c.Mountain = floor(left / 512.0);
	left -= c.Mountain * 512.0;
	c.RockFace = floor(left / 256.0);
	c.Shade = left - c.RockFace * 256.0;
	c.Lamps = c.RockFace * c.Mountain;		// Both at once is neither (gpufield.h LAMPS).
	c.RockFace -= c.Lamps;
	c.Mountain -= c.Lamps;
	c.Motion = floor(cell_word / 1048576.0);
	float cell = cell_word - c.Motion * 1048576.0;
	c.Cell.y = floor(cell / 1024.0);
	c.Cell.x = cell - c.Cell.y * 1024.0;
	return c;
}

#endif
