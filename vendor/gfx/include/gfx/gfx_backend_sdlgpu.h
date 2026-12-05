#ifndef GFX_BACKEND_SDLGPU_H
#define GFX_BACKEND_SDLGPU_H

#include "gfx_tier1.h"

/** @file SDL GPU backend. */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gfx_backend_sdlgpu gfx_backend_sdlgpu_t;

/** Managed compiler/backend pairing. Use only from one thread unless externally serialized. */
typedef struct {
	gfx_backend_sdlgpu_t *backend; ///< Exclusively owned backend.
	gfx_tier1_compiler_t *compiler; ///< Paired stateful compiler.
	uint64_t next_sequence; ///< Next descriptor accepted by this backend.
	bool active; ///< True while the session is usable.
} gfx_managed_session_t;

/** Maximum SDL GPU handle value capacity. */
#define GFX_BACKEND_SDLGPU_MAX_HANDLES 2048u

/** Create an SDL GPU backend.
 * @param error Receives a backend-owned error message on failure, if non-NULL.
 * @return A backend instance, or NULL on failure.
 * @note SDL video must be initialized by the caller on the calling thread.
 *       Handle zero is reserved; valid handles are 1 through
 *       GFX_BACKEND_SDLGPU_MAX_HANDLES-1.
 */
gfx_backend_sdlgpu_t *gfx_backend_sdlgpu_create(const char **error);

/** Validate and preflight the complete stream before executing any record.
 * Runtime failures retain earlier effects; the input and non-overlapping
 * caller-owned scratch table must remain unchanged until execution returns.
 * Table entries point into the input and must not be used after return.
 * A stream-end flush failure reports size and UINT16_MAX.
 */
gfx_execution_result_t gfx_backend_sdlgpu_execute(gfx_backend_sdlgpu_t *backend, const void *stream, uint32_t size, gfx_data_table_t table);

/** Validate and execute a compiled stream and map failures to Tier 1 input.
 * Borrowed payload memory must remain valid and immutable until this returns.
 */
gfx_compiled_execution_result_t gfx_backend_sdlgpu_execute_compiled(gfx_backend_sdlgpu_t *backend, const gfx_compiled_stream_t *compiled, gfx_data_table_t table);

/** Pair a compiler with an initially empty backend. This establishes exclusive
 * managed ownership; direct Tier 2 execution is rejected until the session closes.
 */
gfx_result_t gfx_backend_sdlgpu_managed_session_init(gfx_managed_session_t *session, gfx_backend_sdlgpu_t *backend, gfx_tier1_compiler_t *compiler);

/** Execute one compiled descriptor in strict FIFO order. Successful execution
 * retires its compiler-owned map; any protocol, preflight, or runtime failure
 * invalidates the session and discards all pending maps.
 */
gfx_compiled_execution_result_t gfx_backend_sdlgpu_managed_execute(gfx_managed_session_t *session, const gfx_compiled_stream_t *compiled, gfx_data_table_t table);

/** Explicitly abandon all pending descriptors, release their maps, and
 * invalidate the session. */
gfx_result_t gfx_backend_sdlgpu_managed_cancel(gfx_managed_session_t *session);

/** Close an idle session and release its persistent scratch buffer. */
gfx_result_t gfx_backend_sdlgpu_managed_session_close(gfx_managed_session_t *session);

/** Destroy the backend and its resources. NULL is accepted. */
void gfx_backend_sdlgpu_destroy(gfx_backend_sdlgpu_t *backend);

#ifdef __cplusplus
}
#endif

#endif
