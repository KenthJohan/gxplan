#ifndef GFX_TIER1_H
#define GFX_TIER1_H

#include "gfx_backend.h"
#include "gfx_stream.h"

/** @file
 *  Tier 1 high-level command types, recording, validation, compilation, and
 *  compiled execution helpers.
 */

#ifdef __cplusplus
extern "C" {
#endif

/** Tier 1 high-level opcode values. */
enum {
	GFX_OP_HL_PASS_BEGIN = GFX_OP_TIER1_MIN, ///< Begins a high-level render pass and clears the selected color target.
	GFX_OP_HL_DRAW,                          ///< Draws a vertex range with a pipeline and vertex buffer.
	GFX_OP_HL_PASS_END                       ///< Ends the current high-level render pass.
};

/** Payload for #GFX_OP_HL_PASS_BEGIN. */
typedef struct {
	gfx_cmd_header_t header;        ///< Common command record header.
	gfx_handle_t     color_target;  ///< Nonzero color target handle to clear and store to.
	float            clear_rgba[4]; ///< RGBA clear components. Every component must be finite.
} gfx_hl_pass_begin_t;

/** Payload for #GFX_OP_HL_DRAW. */
typedef struct {
	gfx_cmd_header_t header;           ///< Common command record header.
	gfx_handle_t     pipeline_id;      ///< Nonzero pipeline handle.
	gfx_handle_t     vertex_buffer_id; ///< Nonzero vertex-buffer handle.
	uint32_t         first_vertex;     ///< Zero-based first vertex.
	uint32_t         vertex_count;     ///< Positive number of vertices to draw.
} gfx_hl_draw_t;

/** Active pass kind used by the Tier 1 recorder. */
typedef enum {
	GFX_TIER1_NO_PASS = 0, ///< No pass is active.
	GFX_TIER1_HIGH_PASS,   ///< A high-level pass is active.
	GFX_TIER1_LOW_PASS     ///< A low-level pass is active.
} gfx_tier1_pass_t;

/** Recorder state for a Tier 1 stream. */
typedef struct {
	gfx_stream_t     stream; ///< Underlying serialized stream buffer and state.
	gfx_tier1_pass_t pass;   ///< State of the currently open pass.
} gfx_tier1_stream_t;

/** Mapping from one compiled output record to its originating Tier 1 record. */
typedef struct {
	uint32_t output_offset; ///< Byte offset of the compiled record in the output stream.
	uint32_t input_offset;  ///< Byte offset of the originating record in the Tier 1 input stream.
	uint16_t input_opcode;  ///< Opcode of the originating Tier 1 record.
} gfx_source_map_entry_t;

/** Caller-owned, immutable view of a compiled Tier 2 stream.
 *
 * The output bytes and map must remain unchanged together. The seal detects
 * accidental mutation; it is not an authentication mechanism.
 */
typedef struct {
	const uint8_t                *bytes;      ///< Compiled Tier 2 stream bytes.
	uint32_t                      size;       ///< Size of #bytes in bytes.
	const gfx_source_map_entry_t *map;        ///< Source map entries corresponding to compiled records.
	uint32_t                      map_count;  ///< Number of entries in #map.
	uint32_t                      input_size; ///< Size of the original Tier 1 input stream in bytes.
	uint64_t                      seal;       ///< Accidental-mutation seal over the stream and source map.
} gfx_compiled_stream_t;

/** Execution result plus the originating Tier 1 record on failure. */
typedef struct {
	gfx_execution_result_t execution;    ///< Underlying Tier 2 execution result.
	uint32_t               input_offset; ///< Originating input offset, or UINT32_MAX when none exists.
	uint16_t               input_opcode; ///< Originating input opcode, or UINT16_MAX when none exists.
} gfx_compiled_execution_result_t;

/** Reset a Tier 1 recorder and its pass state.
 *
 * Initialize the stream by zero-initializing it and assigning
 * stream->stream.bytes.buf and stream->stream.bytes.capacity before use.
 * Reusing a stream after reset discards its previously recorded bytes.
 *
 * @param stream Recorder to reset.
 */
void gfx_tier1_stream_reset(gfx_tier1_stream_t *stream);

/** Append and validate one Tier 1 command record.
 *
 * Source command and payload storage must not overlap the destination or
 * metadata. Each push is atomic and retains the first stream error. Complete
 * stream validation is still required before compilation. Records are
 * four-byte padded and may be unaligned. Window and resource operations are
 * restricted to outside frames. High-level flags must be zero; low-level flags
 * pass through.
 *
 * @param stream Recorder receiving the record.
 * @param opcode Opcode for the record.
 * @param flags Opcode-specific flags; high-level flags must be zero.
 * @param cmd Fixed command payload.
 * @param cmd_size Size of the fixed command payload in bytes.
 * @param extra Optional variable payload; may be NULL when extra_size is zero.
 * @param extra_size Size of the variable payload in bytes.
 * @return GFX_OK on success, or the first retained validation/recording error.
 */
gfx_result_t gfx_tier1_stream_push(gfx_tier1_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size);
/** Validate a complete Tier 1 stream.
 *
 * @param input Tier 1 stream bytes.
 * @param size Number of bytes in input.
 * @return Validation status, and for failures the byte offset and opcode.
 */
gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size);

/** Compile a validated Tier 1 stream into an executable Tier 2 stream.
 *
 * Input, output bytes, map, and their metadata must not overlap. Input must
 * remain unchanged until compilation returns. Output and map must remain
 * unchanged until execution and error handling complete. Memory is valid only
 * when its capacity is zero. Compilation resets output before use. On failure,
 * any supplied output is logically empty and any supplied compiled descriptor
 * is zeroed. Map backing bytes are unspecified on failure. No backend calls
 * are made. End-of-input errors use input size and UINT16_MAX.
 *
 * @param input Tier 1 stream bytes.
 * @param size Number of bytes in input.
 * @param output Destination for the compiled Tier 2 stream.
 * @param map Caller storage for compiled source-map entries.
 * @param map_capacity Number of source-map entries available in map.
 * @param compiled Output descriptor for the compiled stream.
 * @return GFX_OK on success, or the first validation or compilation error.
 */
gfx_validation_result_t gfx_tier1_compile(const void *input, uint32_t size, gfx_stream_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, gfx_compiled_stream_t *compiled);

/** Validate and execute a compiled Tier 1 stream.
 *
 * Validates the compiled descriptor and map before backend preflight. Existing
 * Tier 2 execution and runtime-failure semantics are unchanged. On failure,
 * result.input_offset and result.input_opcode identify the originating Tier 1
 * record when available; otherwise both are set to their UINT limits.
 *
 * @param backend Backend that receives the compiled Tier 2 stream.
 * @param compiled Compiled stream descriptor to validate and execute.
 * @return Tier 2 execution result and optional originating Tier 1 location.
 */
gfx_compiled_execution_result_t gfx_execute_compiled(gfx_backend_t *backend, const gfx_compiled_stream_t *compiled);

#ifdef __cplusplus
}
#endif

#endif
