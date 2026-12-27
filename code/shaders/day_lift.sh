/*
 * The day of a theatre (daylift.h): its own art's colour with more light and contrast. look: the gain, the contrast, the share by which a
 * channel rises above 200 of 255, and the brightness the contrast turns round. Three ones change nothing.
 */
vec3 Day_Lift(vec3 c, vec4 look)
{
	c *= look.x;
	float y = max(dot(c, vec3(0.299, 0.587, 0.114)), 1.0 / 255.0);
	c *= max(look.w + (y - look.w) * look.y, 0.0) / y;
	return c - max(c - vec3(200.0, 200.0, 200.0) / 255.0, vec3(0.0, 0.0, 0.0)) * (1.0 - look.z);
}
