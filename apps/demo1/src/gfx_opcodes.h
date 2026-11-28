#ifndef GFX_OPCODES_H
#define GFX_OPCODES_H

#include "gfx_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Opcode values and record layout are internal to the C command prototype,
 * not a stable binary protocol. */
/* Reserved for Tier 1 high-level commands. */
enum {
	GFX_OP_TIER1_MIN = 0x80,
	GFX_OP_TIER1_MAX = 0xff
};

typedef enum {
	GFX_OP_LL_NOP = 0x00,

	/* Window & Frame Lifecycle */
	GFX_OP_LL_WINDOW_CREATE  = 0x01,
	GFX_OP_LL_WINDOW_RESIZE  = 0x02,
	GFX_OP_LL_WINDOW_DESTROY = 0x03,
	GFX_OP_LL_FRAME_BEGIN    = 0x04,
	GFX_OP_LL_FRAME_END      = 0x05,

	/* Resource Management */
	GFX_OP_LL_BUFFER_CREATE    = 0x10,
	GFX_OP_LL_BUFFER_UPLOAD    = 0x11,
	GFX_OP_LL_BUFFER_DESTROY   = 0x12,
	GFX_OP_LL_TEXTURE_CREATE   = 0x13,
	GFX_OP_LL_TEXTURE_UPLOAD   = 0x14,
	GFX_OP_LL_TEXTURE_DESTROY  = 0x15,
	GFX_OP_LL_SHADER_CREATE    = 0x16,
	GFX_OP_LL_SHADER_DESTROY   = 0x17,
	GFX_OP_LL_PIPELINE_CREATE  = 0x18,
	GFX_OP_LL_PIPELINE_DESTROY = 0x19,

	/* Render Pass & Binding State */
	GFX_OP_LL_PASS_BEGIN    = 0x20,
	GFX_OP_LL_PASS_END      = 0x21,
	GFX_OP_LL_SET_VIEWPORT  = 0x22,
	GFX_OP_LL_SET_SCISSOR   = 0x23,
	GFX_OP_LL_BIND_PIPELINE = 0x24,
	GFX_OP_LL_BIND_VBUFFER  = 0x25,
	GFX_OP_LL_BIND_IBUFFER  = 0x26,
	GFX_OP_LL_BIND_UNIFORM  = 0x27,
	GFX_OP_LL_BIND_TEXTURE  = 0x28,

	/* Draw Execution */
	GFX_OP_LL_DRAW         = 0x30,
	GFX_OP_LL_DRAW_INDEXED = 0x31
} gfx_opcode_t;

typedef struct {
	uint16_t opcode;
	uint16_t flags;
	uint32_t byte_size;
} gfx_cmd_header_t;

typedef struct {
	uint8_t  location;
	uint8_t  format;
	uint16_t offset;
} gfx_vertex_attr_t;

#ifdef __cplusplus
}
#endif

#endif
