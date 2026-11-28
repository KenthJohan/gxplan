#ifndef GFX_SDL_GPU_H
#define GFX_SDL_GPU_H

#include "gfx_backend.h"

/* SDL video must be initialized by the caller on the calling thread. */
gfx_backend_t *gfx_sdl_gpu_create(const char **error);

#endif
