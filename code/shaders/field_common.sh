#ifndef FIELD_COMMON_SH
#define FIELD_COMMON_SH

/*
 * The per-cell fields' side (gpufield.h): x = N cells, y = 1 / N, z = N - 0.5 (the last cell's centre), w = 1 / (2 N), for the
 * textures that hold two squares side by side.
 */
uniform vec4 u_field;

#endif
