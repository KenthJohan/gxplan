#ifndef GFX_BACKEND_H
#define GFX_BACKEND_H

#include "gfx_commands.h"

/** @file Backend interface and stream execution helpers. */

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque graphics backend handle. */
typedef struct gfx_backend gfx_backend_t;

/** Result of validating or executing a command stream. */
typedef struct {
	gfx_result_t code; ///< Operation or execution status.
	uint32_t     offset; ///< Failing or stopping byte offset.
	uint16_t     opcode; ///< Failing or stopping opcode; UINT16_MAX for stream end.
	uint32_t     skipped_frames; ///< Successfully completed frames without a drawable.
	const char *message; ///< Backend-owned message, valid until the next backend operation.
} gfx_execution_result_t;

/** Backend operation callbacks. */
typedef struct {
	int (*supports)(gfx_backend_t *backend, uint16_t opcode); ///< Check support without changing backend state.
	gfx_result_t (*execute)(gfx_backend_t *backend, uint16_t opcode, const void *record, uint32_t record_size, uint32_t *skipped_frames, const char **message); ///< Execute one possibly unaligned record for the duration of this call.
	void (*destroy)(gfx_backend_t *backend); ///< Destroy backend-owned state.
	gfx_result_t (*end_stream)(gfx_backend_t *backend, const char **message); ///< Optional flush after all records; clean up pending work on failure.
} gfx_backend_ops_t;

/** Graphics backend with an operation table. */
struct gfx_backend {
	const gfx_backend_ops_t *ops; ///< Backend callbacks.
};

/** Validate and execute one complete Tier 2 stream.
 * @param backend Backend receiving the stream.
 * @param stream Stream bytes.
 * @param size Number of bytes in stream.
 * @return Execution status and failure location.
 * @note Validates the whole stream and checks opcode support before execution.
 *       Runtime failures stop at the failing record; earlier effects are retained.
 *       The stream and payload must remain unchanged until this function returns.
 *       An end_stream failure reports offset=size and opcode=UINT16_MAX.
 */
gfx_execution_result_t gfx_execute_stream(gfx_backend_t *backend, const void *stream, uint32_t size);

/** Destroy a graphics backend and its owned resources.
 * @param backend Backend to destroy.
 */
void gfx_backend_destroy(gfx_backend_t *backend);

#ifdef __cplusplus
}
#endif

#endif
