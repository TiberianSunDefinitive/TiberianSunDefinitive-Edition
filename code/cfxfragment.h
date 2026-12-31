#ifndef CFXFRAGMENT_H
#define CFXFRAGMENT_H

#include "gpucfx.h"
#include "gpusprite.h"

#include <cmath>


// A chipped plate. Turn the light into its local axes (across, up, towards
// us). A resting piece follows the ground; one in flight sorts at its centre.
inline void Cfx_Fragment(GpuCfxShape s, float cx, float cy, float z, float rx, float ry, float angle, float roll, bool flying)
{
	float const dx = std::cos(angle);
	float const dy = std::sin(angle);
	GpuSunState sun;
	bool const lit = GpuSprite_Get_Sun(sun);
	float const right = lit ? sun.View[0] : -0.55f;
	float const up = lit ? sun.View[1] : 0.76f;
	s.Kind = GPU_CFX_SOIL;
	s.P[0] = dx * right - dy * up;
	s.P[1] = dy * right + dx * up;
	s.P[2] = -1.0f;
	s.P[3] = lit ? sun.View[2] : 0.35f;
	s.P[4] = roll;

	float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	float const ly[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
	float x[4], y[4], depth[4];
	for (int i = 0; i < 4; ++i) {
		x[i] = cx + dx * rx * lx[i] - dy * ry * ly[i];
		y[i] = cy + dy * rx * lx[i] + dx * ry * ly[i];
		depth[i] = flying ? z + y[i] - cy : z;
	}
	GpuCfx_Quad(s, x, y, lx, ly, depth);
}


// Keep the entire drifting fragment within its open cell, even on the
// diagonal. The maximum projected radius of its corners is 2.24 times
// their distance from the centre in the diamond's |x| + 2|y| metric.
inline void Cfx_Floe(float cx, float cy, float z, float age, float spread, float alpha, float seed, float size)
{
	float const angle = 6.2831853f * seed + 0.22f * age;
	float const dx = std::cos(angle);
	float const dy = std::sin(angle);
	float const radius = 2.4f + 1.65f * size;
	float const reach = (3.0f + (16.0f - 2.6f * radius) * spread) / (std::abs(dx) + std::abs(dy));
	float const bob = 0.51f * std::sin(age * 3.1f + angle);
	GpuCfxShape floe;
	floe.List = GPU_CFX_GROUND;
	floe.Blend = GPU_CFX_ALPHA;
	floe.Seed = seed;
	floe.R = 0.74f;
	floe.G = 0.90f;
	floe.B = 0.99f;
	floe.A = alpha * 0.85f;
	Cfx_Fragment(floe, cx + dx * reach, cy + dy * reach * 0.5f - bob, z,
		radius, radius * 0.55f, angle + size * 1.3f, 0.42f + bob * 0.4f, false);
}

#endif
