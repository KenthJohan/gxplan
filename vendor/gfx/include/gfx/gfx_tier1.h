#ifndef GFX_TIER1_H
#define GFX_TIER1_H

#include "gfx_backend.h"
#include "gfx_stream.h"

/** @file
 *  Tier 1 high-level command types, validation, compilation, and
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

/** Validate a complete Tier 1 stream.
 *
 * @param input Tier 1 stream bytes.
 * @param size Number of bytes in input.
 * @param table Caller-owned, non-overlapping data-ID scratch table.
 * @return Validation status, and for failures the byte offset and opcode.
 */
gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size, gfx_data_table_t table);

/** Compile a validated Tier 1 stream into an executable Tier 2 stream.
 *
 * Input, output bytes, map, and their metadata must not overlap. Input must
 * remain unchanged until compilation returns. Output and map must remain
 * unchanged until execution and error handling complete. Output storage must
 * be non-NULL. Compilation resets output before use. On failure,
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
 * @param table Caller-owned, non-overlapping data-ID scratch table.
 * @return GFX_OK on success, or the first validation or compilation error.
 */
gfx_validation_result_t gfx_tier1_compile(const void *input, uint32_t size, gfx_bytebuf_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, gfx_compiled_stream_t *compiled, gfx_data_table_t table);

/** Validate a compiled descriptor, its stream, source map, and seal.
 *
 * @param compiled Compiled stream descriptor to validate and execute.
 * @param table Caller-owned, non-overlapping data-ID scratch table.
 * @return Validation status and location in the compiled stream.
 */
gfx_validation_result_t gfx_compiled_validate(const gfx_compiled_stream_t *compiled, gfx_data_table_t table);

/** Map an execution result to its Tier 1 source. The descriptor must have
 * passed gfx_compiled_validate and remain unchanged.
 */
gfx_compiled_execution_result_t gfx_compiled_map_result(const gfx_compiled_stream_t *compiled, gfx_execution_result_t execution);

#ifdef __cplusplus
}
#endif

#endif
