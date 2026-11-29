// Link stand-ins for the surface code shelldraw.cpp reaches only from the paths that copy to a
// game surface, which the tool never takes.
#include "always.h"

#include "dsurface.h"

int DSurface::RedRight = 0;
int DSurface::RedLeft = 0;
int DSurface::GreenRight = 0;
int DSurface::GreenLeft = 0;
int DSurface::BlueRight = 0;
int DSurface::BlueLeft = 0;
