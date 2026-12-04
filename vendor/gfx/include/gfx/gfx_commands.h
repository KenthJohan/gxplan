#ifndef GFX_COMMANDS_H
#define GFX_COMMANDS_H

#include "gfx_opcodes.h"
#include "gfx_result.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @file Low-level command record layouts.
 *
 * Commands are authored and pushed from C. The current in-process byte stream
 * is an implementation detail, not a stable binary or wire command format.
 *
 * Data records contain a borrowed pointer and byte size. All other commands
 * have fixed layouts and refer to previously defined stream-local data by ID.
 * Streams are process-local and must not outlive or serialize their payloads.
 *
 * Data IDs are nonzero and unique within the stream; consumers must refer to
 * previously defined IDs. Data records may appear anywhere and may be reused.
 * All consumer fields require an ID, including when the data has zero bytes.
 *
 * Each stream must contain complete frames and passes. Passes are nested in
 * frames, rendering state and draw commands are confined to passes, and
 * resource and window commands may only appear outside passes. Frame end
 * must refer to the same window as frame begin. Streams can contain setup
 * commands and multiple complete frames.
 */

/** Fixed-size reference to caller-owned payload memory. */
typedef struct {
	gfx_cmd_header_t header; ///< Header byte_size is sizeof(cmd_data_t).
	uint32_t         id; ///< Nonzero stream-local identifier.
	uint32_t         size; ///< Exact number of payload bytes.
	const void      *bytes; ///< Borrowed payload; valid and immutable through execution.
} cmd_data_t;

/** Caller-owned scratch entry populated during validation. */
typedef struct {
	const uint8_t *bytes; ///< Borrowed payload bytes.
	uint32_t size; ///< Exact data length.
	bool defined; ///< True when this ID has been defined, including empty data.
} gfx_data_entry_t;

/** Scratch storage indexed by data ID; entry zero is reserved. */
typedef struct {
	gfx_data_entry_t *entries; ///< Caller-owned entries; may be NULL if capacity is zero.
	uint32_t capacity; ///< Number of entries; IDs must be less than capacity.
} gfx_data_table_t;

/** Payload for GFX_OP_LL_WINDOW_CREATE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     window_id; ///< Window handle.
	gfx_handle_t     swapchain_tex_id; ///< Swapchain color texture handle.
	uint16_t         width; ///< Logical window width.
	uint16_t         height; ///< Logical window height.
	uint8_t          present_mode; ///< gfx_present_mode_t value.
	uint8_t          window_flags; ///< gfx_window_flags_t value.
	uint16_t         _pad;
	uint32_t         title_data_id; ///< UTF-8 title data ID.
} cmd_window_create_t;

/** Payload for GFX_OP_LL_WINDOW_RESIZE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     window_id; ///< Window handle.
	uint16_t         width; ///< New logical width.
	uint16_t         height; ///< New logical height.
} cmd_window_resize_t;

/** Payload for GFX_OP_LL_WINDOW_DESTROY. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     window_id; ///< Window handle.
} cmd_window_destroy_t;

/** Payload for GFX_OP_LL_FRAME_BEGIN or GFX_OP_LL_FRAME_END. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     window_id; ///< Frame window handle.
} cmd_frame_t;

/** Payload for GFX_OP_LL_BUFFER_CREATE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     buffer_id; ///< Buffer handle.
	uint32_t         size_bytes; ///< Buffer size in bytes.
	uint32_t         usage_flags; ///< gfx_buffer_usage_t flags.
} cmd_buffer_create_t;

/** Payload for GFX_OP_LL_BUFFER_UPLOAD. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     buffer_id; ///< Destination buffer handle.
	uint32_t         dst_offset; ///< Destination byte offset.
	uint32_t         data_id; ///< Upload data ID.
	uint32_t         size_bytes; ///< Upload size; zero uses the exact data size, otherwise includes at most three zero padding bytes.
} cmd_buffer_upload_t;

/** Payload for GFX_OP_LL_BUFFER_DESTROY. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     buffer_id; ///< Buffer handle.
} cmd_buffer_destroy_t;

/** Payload for GFX_OP_LL_TEXTURE_CREATE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     tex_id; ///< Texture handle.
	uint16_t         width; ///< Texture width in pixels.
	uint16_t         height; ///< Texture height in pixels.
	uint8_t          format; ///< gfx_texture_format_t value.
	uint8_t          usage_flags; ///< gfx_texture_usage_t flags.
	uint16_t         _pad; ///< Reserved padding.
} cmd_texture_create_t;

/** Payload for GFX_OP_LL_TEXTURE_UPLOAD. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     tex_id; ///< Destination texture handle.
	uint16_t         x; ///< Destination X offset.
	uint16_t         y; ///< Destination Y offset.
	uint16_t         width; ///< Uploaded region width.
	uint16_t         height; ///< Uploaded region height.
	uint32_t         data_id; ///< Upload data ID.
} cmd_texture_upload_t;

/** Payload for GFX_OP_LL_TEXTURE_DESTROY. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     tex_id; ///< Texture handle.
} cmd_texture_destroy_t;

/** Payload for GFX_OP_LL_SHADER_CREATE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     shader_id; ///< Shader handle.
	uint8_t          stage; ///< gfx_shader_stage_t value.
	uint8_t          format; ///< gfx_shader_format_t value.
	uint16_t         _pad;
	uint32_t         code_data_id; ///< Shader bytecode data ID.
	uint32_t         entrypoint_data_id; ///< Entrypoint name data ID.
	uint32_t         sampler_count; ///< Declared sampler resource count.
	uint32_t         storage_texture_count; ///< Declared storage texture count.
	uint32_t         storage_buffer_count; ///< Declared storage buffer count.
	uint32_t         uniform_buffer_count; ///< Declared uniform buffer count.
} cmd_shader_create_t;

/** Payload for GFX_OP_LL_SHADER_DESTROY. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     shader_id; ///< Shader handle.
} cmd_shader_destroy_t;

/** Payload for GFX_OP_LL_PIPELINE_CREATE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     pipeline_id; ///< Pipeline handle.
	gfx_handle_t     vs_id; ///< Vertex shader handle.
	gfx_handle_t     fs_id; ///< Fragment shader handle.
	gfx_handle_t     target_window_id; ///< Window whose color target is compatible.
	uint16_t         vertex_stride; ///< Bytes per vertex.
	uint8_t          attr_count; ///< Number of gfx_vertex_attr_t entries.
	uint8_t          topology; ///< gfx_topology_t value.
	uint8_t          cull_mode; ///< gfx_cull_mode_t value.
	uint8_t          depth_test; ///< gfx_depth_mode_t value.
	uint8_t          blend_mode; ///< gfx_blend_mode_t value.
	uint8_t          _pad; ///< Reserved padding.
	uint32_t         attrs_data_id; ///< Vertex attribute data ID.
} cmd_pipeline_create_t;

/** Payload for GFX_OP_LL_PIPELINE_DESTROY. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     pipeline_id; ///< Pipeline handle.
} cmd_pipeline_destroy_t;

/** Payload for GFX_OP_LL_PASS_BEGIN. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     color_tex_id; ///< Color attachment texture handle.
	gfx_handle_t     depth_tex_id; ///< Depth attachment texture handle.
	uint8_t          clear_flags; ///< gfx_clear_flags_t value.
	uint8_t          _pad[3]; ///< Reserved padding.
	float            clear_rgba[4]; ///< RGBA clear components.
	float            clear_depth; ///< Depth clear component.
} cmd_pass_begin_t;

/** Payload for GFX_OP_LL_SET_VIEWPORT. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	float            x; ///< Viewport left coordinate.
	float            y; ///< Viewport top coordinate.
	float            width; ///< Viewport width.
	float            height; ///< Viewport height.
	float            min_depth; ///< Minimum depth value.
	float            max_depth; ///< Maximum depth value.
} cmd_set_viewport_t;

/** Payload for GFX_OP_LL_SET_SCISSOR. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	int32_t          x; ///< Scissor left coordinate.
	int32_t          y; ///< Scissor top coordinate.
	uint32_t         width; ///< Scissor width.
	uint32_t         height; ///< Scissor height.
} cmd_set_scissor_t;

/** Payload for GFX_OP_LL_BIND_PIPELINE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     pipeline_id; ///< Pipeline handle.
} cmd_bind_pipeline_t;

/** Payload for GFX_OP_LL_BIND_VBUFFER. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	uint32_t         slot; ///< Vertex input slot.
	gfx_handle_t     buffer_id; ///< Vertex buffer handle.
	uint32_t         offset_bytes; ///< Buffer byte offset.
	uint32_t         expected_stride; ///< Required pipeline stride, or zero for no additional constraint.
} cmd_bind_vbuffer_t;

/** Payload for GFX_OP_LL_BIND_IBUFFER. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	gfx_handle_t     buffer_id; ///< Index buffer handle.
	uint32_t         offset_bytes; ///< Buffer byte offset.
	uint8_t          index_type; ///< gfx_index_type_t value.
	uint8_t          _pad[3]; ///< Reserved padding.
} cmd_bind_ibuffer_t;

/** Payload for GFX_OP_LL_BIND_UNIFORM. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	uint8_t          stage; ///< gfx_shader_stage_t value.
	uint8_t          slot; ///< Uniform binding slot.
	uint16_t         _pad;
	uint32_t         data_id; ///< Uniform data ID.
} cmd_bind_uniform_t;

/** Payload for GFX_OP_LL_BIND_TEXTURE. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	uint8_t          slot; ///< Texture binding slot.
	uint8_t          sampler_flags; ///< gfx_sampler_flags_t flags.
	uint16_t         _pad; ///< Reserved padding.
	gfx_handle_t     tex_id; ///< Texture handle.
} cmd_bind_texture_t;

/** Payload for GFX_OP_LL_DRAW. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	uint32_t         vertex_count; ///< Number of vertices to draw.
	uint32_t         first_vertex; ///< First vertex index.
} cmd_draw_t;

/** Payload for GFX_OP_LL_DRAW_INDEXED. */
typedef struct {
	gfx_cmd_header_t header; ///< Common command record header.
	uint32_t         index_count; ///< Number of indices to draw.
	uint32_t         first_index; ///< First index buffer element.
	int32_t          vertex_offset; ///< Signed vertex offset applied during drawing.
} cmd_draw_indexed_t;

/** Validation status and failure location. */
typedef struct {
	gfx_result_t code; ///< Validation status.
	uint32_t     offset; ///< Failure byte offset.
	uint16_t     opcode; ///< Failing opcode, or UINT16_MAX when no complete header is available.
} gfx_validation_result_t;

/** Validate a complete stream without executing it.
 * @param cmd_stream Stream bytes.
 * @param stream_bytes Number of bytes in the stream.
 * @param table Caller-owned scratch table, cleared and populated during validation.
 * @return Validation status and failure location.
 * @note An empty stream is valid. For incomplete frames or passes, offset is
 *       one byte past the stream and opcode is UINT16_MAX. Resource existence
 *       and backend constraints are not checked. Scratch entries refer to the
 *       stream and are invalid after the operation returns. The table must
 *       not overlap the input, output or source map.
 */
gfx_validation_result_t gfx_validate_stream(const void *cmd_stream, uint32_t stream_bytes, gfx_data_table_t table);

#ifdef __cplusplus
}
#endif

#endif
