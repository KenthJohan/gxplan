#ifndef GFX_BACKEND_SDLGPU_H
#define GFX_BACKEND_SDLGPU_H

#include "../gfx_backend.h"

/* Handle zero is reserved; valid SDL backend handles are 1..GFX_BACKEND_SDLGPU_MAX_HANDLES-1. */
#define GFX_BACKEND_SDLGPU_MAX_HANDLES 2048u

/* SDL video must be initialized by the caller on the calling thread. */
gfx_backend_t *gfx_backend_sdlgpu_create(const char **error);

#endif
