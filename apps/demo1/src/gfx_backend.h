#ifndef GFX_BACKEND_H
#define GFX_BACKEND_H

#include "gfx_commands.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gfx_backend gfx_backend_t;

typedef struct {
	gfx_result_t code;
	uint32_t     offset;
	uint16_t     opcode;
	uint32_t     skipped_frames;
	/* Backend-owned message, valid until the next backend operation. */
	const char *message;
} gfx_execution_result_t;

typedef struct {
	/* Must not change backend state. */
	int (*supports)(gfx_backend_t *backend, uint16_t opcode);
	/* record may be unaligned and is valid only for the duration of this call. */
	gfx_result_t (*execute)(gfx_backend_t *backend, uint16_t opcode,
	const void *record, uint32_t record_size, uint32_t *skipped_frames,
	const char **message);
	void (*destroy)(gfx_backend_t *backend);
	/* Optional flush after all records succeed, including for an empty stream.
	 * On failure, the hook must clean up its own pending work. */
	gfx_result_t (*end_stream)(gfx_backend_t *backend, const char **message);
} gfx_backend_ops_t;

struct gfx_backend {
	const gfx_backend_ops_t *ops;
};

/*
 * Validates the whole stream and checks opcode support before any execution.
 * Runtime failures stop at the failing record; earlier effects are retained.
 * The stream and payload must remain unchanged until this function returns.
 * skipped_frames counts successfully completed frames without a drawable.
 * A failure in end_stream reports offset=size and opcode=UINT16_MAX. A
 * backend must clean up or flush pending work on an execute failure.
 */
gfx_execution_result_t gfx_execute_stream(gfx_backend_t *backend,
const void *stream, uint32_t size);
void                   gfx_backend_destroy(gfx_backend_t *backend);

#ifdef __cplusplus
}
#endif

#endif
