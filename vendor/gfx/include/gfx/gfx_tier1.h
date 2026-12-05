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
	GFX_OP_HL_PASS_DEFINE = GFX_OP_TIER1_MIN, ///< Define a pass within the submission.
	GFX_OP_HL_DRAW_PACKET,                    ///< Submit a draw to a pass.
	GFX_OP_HL_FRAME_SUBMIT_ALL,               ///< Finalize a Tier 1 frame collection.
	GFX_OP_HL_TYPED_DATA,                     ///< Define stream-local data with a layout identity.
	GFX_OP_HL_TYPED_PIPELINE_CREATE           ///< Create a pipeline with a layout identity.
};

/** Opaque caller-defined vertex-layout identity. Zero opts out of checking. */
typedef uint64_t gfx_layout_id_t;

/** Compiler-side pipeline state; layout identity is never lowered to Tier 2. */
typedef struct {
	bool alive; ///< True when this pipeline handle is active.
	uint16_t vertex_stride; ///< Authoritative stride from pipeline creation.
	gfx_layout_id_t layout_id; ///< Optional caller-defined vertex layout identity.
} gfx_tier1_pipeline_state_t;

/** Stateful Tier 1 compiler. Registry storage is caller-owned and indexed by handle. */
typedef struct {
	gfx_tier1_pipeline_state_t *pipelines; ///< Committed pipeline registry.
	gfx_tier1_pipeline_state_t *pipeline_staging; ///< Caller-owned transactional registry journal.
	uint32_t pipeline_capacity; ///< Number of registry entries; handle must be less.
	gfx_layout_id_t *data_layout_ids; ///< Caller-owned layout IDs indexed by data ID.
	uint32_t data_layout_capacity; ///< Number of data layout entries.
	gfx_handle_t scratch_buffer_id; ///< Session-reserved transient vertex buffer.
	uint32_t scratch_capacity; ///< Persistent high-water allocation size.
	uint64_t session_id; ///< Nonzero identity shared with the managed backend session.
	uint64_t epoch; ///< Nonzero backend/compiler generation.
	uint64_t next_sequence; ///< Sequence assigned to the next successful compilation.
	uint32_t pending_submissions; ///< Compiled streams not yet successfully executed.
	bool initialized; ///< True after successful initialization.
	bool invalid; ///< True after a managed execution failure or cancellation.
} gfx_tier1_compiler_t;

/** Payload for #GFX_OP_HL_TYPED_DATA. It shares LL_DATA's stream-local ID space. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	uint32_t id; ///< Nonzero stream-local identifier.
	uint32_t size; ///< Exact payload length.
	const void *bytes; ///< Borrowed payload; valid and immutable through execution.
	gfx_layout_id_t layout_id; ///< Optional data layout identity.
} gfx_hl_typed_data_t;

/** Payload for #GFX_OP_HL_TYPED_PIPELINE_CREATE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t pipeline_id; ///< Pipeline handle.
	gfx_handle_t vs_id; ///< Vertex shader handle.
	gfx_handle_t fs_id; ///< Fragment shader handle.
	gfx_handle_t target_window_id; ///< Compatible target window.
	uint16_t vertex_stride; ///< Bytes per vertex.
	uint8_t attr_count; ///< Number of vertex attributes.
	uint8_t topology; ///< gfx_topology_t value.
	uint8_t cull_mode; ///< gfx_cull_mode_t value.
	uint8_t depth_test; ///< gfx_depth_mode_t value.
	uint8_t blend_mode; ///< gfx_blend_mode_t value.
	uint8_t _pad; ///< Reserved padding.
	uint32_t attrs_data_id; ///< Vertex attribute data ID.
	uint32_t _pad2; ///< Alignment before the layout identity.
	gfx_layout_id_t layout_id; ///< Optional vertex layout identity.
} gfx_hl_typed_pipeline_create_t;

/** Payload for #GFX_OP_HL_PASS_DEFINE. */
typedef struct {
	gfx_cmd_header_t header;        ///< Common command record header.
	gfx_handle_t     pass_id;       ///< Nonzero identifier unique within the submission.
	gfx_handle_t     window_id;     ///< Nonzero target window handle.
	uint32_t         pass_order;    ///< Order within the window; unique for that window.
	gfx_handle_t     color_target;  ///< Nonzero color target handle to clear and store to.
	float            clear_rgba[4]; ///< RGBA clear components. Every component must be finite.
} gfx_hl_pass_define_t;

/** Payload for #GFX_OP_HL_DRAW_PACKET. */
typedef struct {
	gfx_cmd_header_t header;           ///< Common command record header.
	gfx_handle_t     pass_id;          ///< Nonzero identifier of a defined pass.
	gfx_handle_t     pipeline_id;      ///< Nonzero pipeline handle.
	gfx_handle_t     vertex_buffer_id; ///< Persistent buffer handle, or zero for transient data.
	uint32_t         first_vertex;     ///< First vertex, local to the selected source.
	uint32_t         vertex_count;     ///< Positive number of vertices to draw.
	uint32_t         vertex_data_id;   ///< Previously defined data ID, or zero for a persistent buffer.
	uint32_t         layer;            ///< One of gfx_draw_layer_t; zero preserves submission order.
	float            depth;            ///< Finite caller-defined depth for transparent sorting.
} gfx_hl_draw_packet_t;

/** Reordering is restricted to contiguous same-layer runs in one pass. */
typedef enum {
	GFX_DRAW_ORDERED = 0,     ///< Preserve submission order; also acts as a sorting barrier.
	GFX_DRAW_OPAQUE,          ///< Stable ascending pipeline order.
	GFX_DRAW_TRANSPARENT      ///< Stable descending depth order; larger values are farther.
} gfx_draw_layer_t;

/** #GFX_OP_HL_FRAME_SUBMIT_ALL has only a gfx_cmd_header_t payload. */

/** Caller-owned scratch arrays of input offsets and transient reservations.
 * Array contents are unspecified after validation or compilation. Arrays must
 * not overlap each other, input, the data table, output, source map, or their
 * metadata. Nonempty arrays must be correctly aligned for uint32_t. NULL is
 * allowed for zero capacity.
 *
 * Compiler registry journals and data-layout scratch are held by
 * gfx_tier1_compiler_t and are not part of this offset workspace.
 */
typedef struct {
	uint32_t *passes;         ///< Aligned storage for pass offsets.
	uint32_t pass_capacity;   ///< Number of pass offsets available.
	uint32_t *draws;          ///< Aligned storage for draw offsets.
	uint32_t draw_capacity;   ///< Number of draw offsets available.
} gfx_tier1_workspace_t;

/** Scratch array capacities required by a structurally framed input. */
typedef struct {
	uint32_t passes;
	uint32_t draws;
} gfx_tier1_workspace_size_t;

/** Count high-level records to size workspace; this does not validate their
 * payloads, ordering, or references. The input must remain unchanged.
 */
gfx_validation_result_t gfx_tier1_workspace_size(const void *input, uint32_t size, gfx_tier1_workspace_size_t *required);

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
	uint64_t                      session_id; ///< Managed compiler/backend session identity.
	uint64_t                      epoch;      ///< Managed backend/compiler generation.
	uint64_t                      sequence;   ///< Unique FIFO execution sequence.
} gfx_compiled_stream_t;

/** Initialize compiler state over caller-owned pipeline registry storage.
 * The registry is cleared and handle zero remains unused. A managed session
 * requires a nonzero scratch handle, session identity, and epoch.
 */
gfx_result_t gfx_tier1_compiler_init(gfx_tier1_compiler_t *compiler, gfx_tier1_pipeline_state_t *pipelines, gfx_tier1_pipeline_state_t *pipeline_staging, uint32_t pipeline_capacity, gfx_layout_id_t *data_layout_ids, uint32_t data_layout_capacity, gfx_handle_t scratch_buffer_id, uint64_t session_id, uint64_t epoch);

/** Destroy compiler state. Pending submissions make destruction invalid. */
gfx_result_t gfx_tier1_compiler_destroy(gfx_tier1_compiler_t *compiler);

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
 * Resource and window commands precede render records. Data definitions may
 * be interleaved with rendering declarations and must precede every use.
 * Pass definitions and draw packets may be interleaved or refer forward to a
 * pass. A single submit-all header must terminate the stream. Ordering is
 * stable unless a draw explicitly opts into a sortable layer. Sorting never
 * crosses a layer boundary. The caller is responsible for ensuring that
 * reordering draws in an opted-in run preserves the intended result.
 *
 * @param table Caller-owned, non-overlapping data-ID scratch table.
 * @param workspace Caller-owned, non-overlapping workspace.
 * @return Validation status, and for failures the byte offset and opcode.
 */
gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size, gfx_data_table_t table, gfx_tier1_workspace_t workspace, gfx_tier1_compiler_t *compiler);

/** Compile a validated Tier 1 stream into an executable Tier 2 stream.
 *
 * Input, output bytes, map, and their metadata must not overlap. Input must
 * remain unchanged until compilation returns. Output and map must remain
 * unchanged until execution and error handling complete. Transient source data
 * is referenced by generated uploads at compiler-computed scratch-buffer
 * offsets; payload bytes are not copied into the compiled command stream.
 * Borrowed source memory must remain valid and immutable through execution.
 * Generated scratch records map to the earliest input transient draw.
 * Output storage must
 * be non-NULL. Compilation resets output before use. On failure,
 * any supplied output is logically empty and any supplied compiled descriptor
 * is zeroed, except that invalid workspace or storage ranges can be rejected
 * before modifying output or descriptor storage. Map backing bytes are
 * unspecified on failure. No backend calls are made. End-of-input errors use
 * input size and UINT16_MAX.
 *
 * @param input Tier 1 stream bytes.
 * @param size Number of bytes in input.
 * @param output Destination for the compiled Tier 2 stream.
 * @param map Caller storage for compiled source-map entries.
 * @param map_capacity Number of source-map entries available in map.
 * @param compiled Output descriptor for the compiled stream.
 * @param table Caller-owned, non-overlapping data-ID scratch table.
 * @param workspace Caller-owned, non-overlapping workspace.
 * @return GFX_OK on success, or the first validation or compilation error.
 */
gfx_validation_result_t gfx_tier1_compile(const void *input, uint32_t size, gfx_bytebuf_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, gfx_compiled_stream_t *compiled, gfx_data_table_t table, gfx_tier1_workspace_t workspace, gfx_tier1_compiler_t *compiler);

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
