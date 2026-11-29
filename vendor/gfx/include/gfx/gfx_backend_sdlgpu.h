#ifndef GFX_BACKEND_SDLGPU_H
#define GFX_BACKEND_SDLGPU_H

#include "gfx_backend.h"

/** @file SDL GPU backend creation. */

/** Maximum SDL GPU handle value capacity. */
#define GFX_BACKEND_SDLGPU_MAX_HANDLES 2048u

/** Create an SDL GPU backend.
 * @param error Receives a backend-owned error message on failure, if non-NULL.
 * @return A backend instance, or NULL on failure.
 * @note SDL video must be initialized by the caller on the calling thread.
 *       Handle zero is reserved; valid handles are 1 through
 *       GFX_BACKEND_SDLGPU_MAX_HANDLES-1.
 */
gfx_backend_t *gfx_backend_sdlgpu_create(const char **error);

#endif
