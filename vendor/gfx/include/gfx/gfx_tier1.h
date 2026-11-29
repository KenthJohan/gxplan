#ifndef GFX_TIER1_H
#define GFX_TIER1_H

#include "gfx_backend.h"
#include "gfx_stream.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
	GFX_OP_HL_PASS_BEGIN = GFX_OP_TIER1_MIN,
	GFX_OP_HL_DRAW,
	GFX_OP_HL_PASS_END
};

typedef struct {
	gfx_cmd_header_t header;
	gfx_handle_t     color_target;
	float            clear_rgba[4];
} gfx_hl_pass_begin_t;

typedef struct {
	gfx_cmd_header_t header;
	gfx_handle_t     pipeline_id;
	gfx_handle_t     vertex_buffer_id;
	uint32_t         first_vertex;
	uint32_t         vertex_count;
} gfx_hl_draw_t;

typedef enum {
	GFX_TIER1_NO_PASS = 0,
	GFX_TIER1_HIGH_PASS,
	GFX_TIER1_LOW_PASS
} gfx_tier1_pass_t;

typedef struct {
	gfx_stream_t     stream;
	gfx_tier1_pass_t pass;
} gfx_tier1_stream_t;

typedef struct {
	uint32_t output_offset;
	uint32_t input_offset;
	uint16_t input_opcode;
} gfx_source_map_entry_t;

/* The output bytes and map are caller-owned and must remain unchanged together.
 * The seal detects accidental mutation; it is not an authentication mechanism. */
typedef struct {
	const uint8_t                *bytes;
	uint32_t                      size;
	const gfx_source_map_entry_t *map;
	uint32_t                      map_count;
	uint32_t                      input_size;
	uint64_t                      seal;
} gfx_compiled_stream_t;

typedef struct {
	gfx_execution_result_t execution;
	/* UINT32_MAX / UINT16_MAX means no originating input record. */
	uint32_t input_offset;
	uint16_t input_opcode;
} gfx_compiled_execution_result_t;

/* Zero-initialize and assign stream.bytes.buf/capacity before use. Source
 * command and payload storage must not overlap the destination or metadata.
 * Each push is atomic and retains the first error. Complete-stream validation
 * is required before compilation. Records are four-byte padded and may be
 * unaligned. High-level flags must be zero; low-level flags pass through. */
void         gfx_tier1_stream_reset(gfx_tier1_stream_t *stream);
gfx_result_t gfx_tier1_stream_push(gfx_tier1_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size);
gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size);

/* Input, output bytes, map, and their metadata must not overlap. Input must
 * remain unchanged until compilation returns. Output and map must remain
 * unchanged until execution and error handling complete. No memory is
 * allocated. A NULL input is valid only when size is zero; a NULL map is
 * valid only when capacity is zero. Compilation resets output before use. On
 * failure any supplied output is logically empty and any supplied compiled
 * descriptor is zeroed. Map backing bytes are unspecified on failure. No
 * backend calls are made. End-of-input errors use input size and UINT16_MAX. */
gfx_validation_result_t gfx_tier1_compile(
    const void *input, uint32_t size, gfx_stream_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, gfx_compiled_stream_t *compiled);

/* Validates the compiled descriptor and map before backend preflight. Existing
 * Tier 2 execution and its runtime failure semantics are unchanged. */
gfx_compiled_execution_result_t gfx_execute_compiled(gfx_backend_t *backend, const gfx_compiled_stream_t *compiled);

#ifdef __cplusplus
}
#endif

#endif
