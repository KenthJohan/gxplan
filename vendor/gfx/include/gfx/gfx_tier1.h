#ifndef GFX_TIER1_H
#define GFX_TIER1_H

#include "gfx_stream.h"

/** @file
 *  Tier 1 high-level command types, validation, and compilation.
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

/** Mapping from one compiled output record to its originating Tier 1 record. */
typedef struct {
	uint32_t output_offset;
	uint32_t input_offset;
	uint16_t input_opcode;
} gfx_source_map_entry_t;

/** Stateful Tier 1 compiler. Registry storage is caller-owned and indexed by handle. */
typedef struct {
	gfx_tier1_pipeline_state_t *pipelines; ///< Committed pipeline registry.
	gfx_tier1_pipeline_state_t *pipeline_staging; ///< Caller-owned transactional registry journal.
	uint32_t pipeline_capacity; ///< Number of registry entries; handle must be less.
	gfx_layout_id_t *data_layout_ids; ///< Caller-owned layout IDs indexed by data ID.
	uint32_t data_layout_capacity; ///< Number of data layout entries.
	gfx_handle_t scratch_buffer_id; ///< Reserved transient vertex buffer.
	uint32_t scratch_capacity; ///< Persistent high-water allocation size.
	gfx_data_entry_t *data_entries; ///< Compiler-owned data table storage.
	uint32_t *pass_offsets; ///< Compiler-owned pass workspace.
	uint32_t pass_capacity; ///< Allocated pass workspace entries.
	uint32_t *draw_offsets; ///< Compiler-owned draw and packed-offset workspace.
	uint32_t draw_capacity; ///< Allocated draw workspace entries.
	gfx_source_map_entry_t *map; ///< Compiler-owned source map storage.
	uint32_t map_count; ///< Number of source-map entries.
	uint32_t map_capacity; ///< Allocated source-map entries.
	gfx_validation_result_t last_result; ///< Diagnostic for the most recent compilation.
	bool initialized; ///< True after successful initialization.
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

/** Initialize compiler state over caller-owned pipeline registry storage.
 * The registry is cleared, handle zero remains unused, and the nonzero scratch
 * buffer handle is reserved for the compiler.
 */
gfx_result_t gfx_tier1_compiler_init(gfx_tier1_compiler_t *compiler, gfx_tier1_pipeline_state_t *pipelines, gfx_tier1_pipeline_state_t *pipeline_staging, uint32_t pipeline_capacity, gfx_layout_id_t *data_layout_ids, uint32_t data_layout_capacity, gfx_handle_t scratch_buffer_id);

/** Reset compiler state and release compiler-owned storage, preserving configuration.
 * The associated backend must have been destroyed before reset.
 */
gfx_result_t gfx_compiler_reset(gfx_tier1_compiler_t *compiler);

/** Destroy compiler state and release compiler-owned metadata. */
gfx_result_t gfx_tier1_compiler_destroy(gfx_tier1_compiler_t *compiler);

/** Map an exact output record offset to the input offset, or UINT32_MAX.
 * The compiler must be initialized and its source map must not be modified.
 */
uint32_t gfx_compiler_map_error_offset(const gfx_tier1_compiler_t *compiler, uint32_t output_offset);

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

/** Compile a Tier 1 stream into an executable Tier 2 stream.
 *
 * Input, output bytes, and their metadata must not overlap. Input must
 * remain unchanged until compilation returns. Output must remain unchanged
 * until execution completes. Transient source data
 * is referenced by generated uploads at compiler-computed scratch-buffer
 * offsets; payload bytes are not copied into the compiled command stream.
 * Borrowed source memory must remain valid and immutable through execution.
 * Generated scratch records map to the earliest input transient draw.
 * The caller must execute each successful output exactly once and successfully
 * before the next compilation. On execution failure or abandonment, destroy
 * the backend and reset the compiler before reuse. External Tier 2 operations
 * must not change compiler-tracked pipeline or scratch-buffer state.
 * A compile attempt invalidates the previous source map once argument and
 * storage checks succeed; early argument or alias errors leave it unchanged.
 * Compiler-owned storage may be retained and reused until reset or destruction.
 * Only the first map_count source-map entries are valid.
 * On failure, output is logically empty except when invalid storage aliases
 * are rejected before modification. Details are available in last_result
 * unless the compiler or its storage aliases an argument.
 */
gfx_result_t gfx_tier1_compile(gfx_tier1_compiler_t *compiler, const gfx_bytebuf_t *in_stream, gfx_bytebuf_t *out_stream);

#ifdef __cplusplus
}
#endif

#endif
