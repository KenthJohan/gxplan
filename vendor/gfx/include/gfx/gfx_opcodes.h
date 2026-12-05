#ifndef GFX_OPCODES_H
#define GFX_OPCODES_H

#include "gfx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @file Low-level opcodes and common command-record headers.
 *
 * Opcode values and record layouts are internal to the C command prototype,
 * not a stable binary protocol.
 */

/** Reserved range for Tier 1 high-level commands. */
enum {
	GFX_OP_TIER1_MIN = 0x80, ///< First Tier 1 opcode.
	GFX_OP_TIER1_MAX = 0xff ///< Last Tier 1 opcode.
};

/** Low-level graphics opcodes. */
typedef enum {
	GFX_OP_LL_NOP = 0x00, ///< No-op record.

	/** @name Window and frame lifecycle */
	GFX_OP_LL_WINDOW_CREATE = 0x01, ///< Create a window and swapchain.
	GFX_OP_LL_WINDOW_RESIZE = 0x02, ///< Resize a window.
	GFX_OP_LL_WINDOW_DESTROY = 0x03, ///< Destroy a window.
	GFX_OP_LL_FRAME_BEGIN = 0x04, ///< Begin a frame.
	GFX_OP_LL_FRAME_END = 0x05, ///< End a frame.

	/** @name Stream data */
	GFX_OP_LL_DATA = 0x06, ///< Define stream-local data for later commands.

	/** @name Resource management */
	GFX_OP_LL_BUFFER_CREATE = 0x10, ///< Create a GPU buffer.
	GFX_OP_LL_BUFFER_UPLOAD = 0x11, ///< Upload bytes to a GPU buffer.
	GFX_OP_LL_BUFFER_DESTROY = 0x12, ///< Destroy a GPU buffer.
	GFX_OP_LL_TEXTURE_CREATE = 0x13, ///< Create a GPU texture.
	GFX_OP_LL_TEXTURE_UPLOAD = 0x14, ///< Upload pixels to a GPU texture.
	GFX_OP_LL_TEXTURE_DESTROY = 0x15, ///< Destroy a GPU texture.
	GFX_OP_LL_SHADER_CREATE = 0x16, ///< Create a shader module.
	GFX_OP_LL_SHADER_DESTROY = 0x17, ///< Destroy a shader module.
	GFX_OP_LL_PIPELINE_CREATE = 0x18, ///< Create a rendering pipeline.
	GFX_OP_LL_PIPELINE_DESTROY = 0x19, ///< Destroy a rendering pipeline.

	/** @name Render pass and binding state */
	GFX_OP_LL_PASS_BEGIN = 0x20, ///< Begin a low-level render pass.
	GFX_OP_LL_PASS_END = 0x21, ///< End a low-level render pass.
	GFX_OP_LL_SET_VIEWPORT = 0x22, ///< Set the viewport rectangle.
	GFX_OP_LL_SET_SCISSOR = 0x23, ///< Set the scissor rectangle.
	GFX_OP_LL_BIND_PIPELINE = 0x24, ///< Bind a pipeline.
	GFX_OP_LL_BIND_VBUFFER = 0x25, ///< Bind a vertex buffer.
	GFX_OP_LL_BIND_IBUFFER = 0x26, ///< Bind an index buffer.
	GFX_OP_LL_BIND_UNIFORM = 0x27, ///< Bind uniform bytes.
	GFX_OP_LL_BIND_TEXTURE = 0x28, ///< Bind a texture sampler.

	/** @name Draw execution */
	GFX_OP_LL_DRAW = 0x30, ///< Draw a vertex range.
	GFX_OP_LL_DRAW_INDEXED = 0x31 ///< Draw an indexed vertex range.
} gfx_opcode_t;

/** Common header at the start of every command record. */
typedef struct {
	uint16_t opcode; ///< Command opcode; zero is GFX_OP_LL_NOP, not an unset value.
	uint16_t flags; ///< Opcode-specific flags.
	uint32_t byte_size; ///< Total record size, including padding.
} gfx_cmd_header_t;

_Static_assert(sizeof(gfx_cmd_header_t) == 8, "header must be 8 bytes");

/** Vertex pipeline attribute layout entry. */
typedef struct {
	uint8_t  location; ///< Shader input location.
	uint8_t  format; ///< gfx_attr_format_t value.
	uint16_t offset; ///< Byte offset in one vertex.
} gfx_vertex_attr_t;

#ifdef __cplusplus
}
#endif

#endif
