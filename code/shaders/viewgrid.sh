#ifndef VIEWGRID_SH
#define VIEWGRID_SH

/*
 * The scene passes' fragment positions (sceneview.h). Their view matrix takes frame pixels to target pixels: the identity
 * where the scene has one pixel per map pixel, a whole scale N and an offset where it has N x N.
 */

// Target pixels per frame pixel.
float Grid_Density()
{
	return mul(u_view, vec4(1.0, 0.0, 0.0, 0.0)).x;
}

// The frame pixel position of a fragment: k + 0.5 in the middle of frame pixel k, at one pixel per map pixel always that.
vec2 Grid_Px(vec2 frag)
{
	return (frag - mul(u_view, vec4(0.0, 0.0, 0.0, 1.0)).xy) / Grid_Density();
}

// The whole frame pixel a position counted from pixel centres lies in.
vec2 Grid_Cell(vec2 p)
{
	return floor(p + 0.5);
}

// The centre of the target pixel nearest to a position counted from pixel centres. floor(p + 0.5) at one pixel per map pixel.
vec2 Grid_Snap(vec2 p, float n)
{
	return (floor((p + 0.5) * n) + 0.5) / n - 0.5;
}

// The target pixel of a position counted from pixel centres, whole: for grain and dither one target pixel fine.
vec2 Grid_Index(vec2 p)
{
	return floor((p + 0.5) * Grid_Density());
}

// A shift in map pixels as whole target pixels, half away toward +: floor(d + 0.5) at one pixel per map pixel.
vec2 Grid_Step(vec2 d)
{
	float n = Grid_Density();
	return floor(d * n + 0.5) / n;
}

// p kept to the pixel centres of a picture of the given size in map pixels.
vec2 Grid_Inside(vec2 p, vec2 size)
{
	float rim = 0.5 - 0.5 / Grid_Density();
	return clamp(p, vec2(-rim, -rim), size - 1.0 + rim);
}

// How much steeper a line's edge gets so that it is one target pixel soft; a line thinner than a map pixel keeps its light.
float Grid_Edge(float half_width)
{
	return 1.0 + (Grid_Density() - 1.0) * clamp(half_width * 2.0, 0.0, 1.0);
}

#endif
