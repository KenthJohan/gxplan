#ifndef GFX_META_INTERNAL_H
#define GFX_META_INTERNAL_H

#include <gfx/gfx_meta.h>

/* Parse program layout. A struct's program is one block:
 *   STRUCT, KEY * field_count, one body per field.
 * A body is a leaf op, or REPEAT followed by a leaf op or a nested block.
 * KEY.a is the body start relative to the block start, so blocks can be
 * copied into an enclosing struct; only leaf offsets are rebased.
 */
enum {
	GFX_META_POP_STRUCT = 1, ///< a = field count, b = block length in ops.
	GFX_META_POP_KEY, ///< name, a = body start in the block.
	GFX_META_POP_REPEAT, ///< a = count, b = element stride in bytes.
	GFX_META_POP_INT, ///< size, is_signed, off.
	GFX_META_POP_F32, ///< off.
	GFX_META_POP_ENUM, ///< size, off, ref = gfx_meta_enum_t.
	GFX_META_POP_HANDLE, ///< off, ref = namespace.
	GFX_META_POP_DATA ///< off, a = element struct type index + 1, or 0 for bytes.
};

static inline bool gfx_meta_pop_is_leaf(uint8_t kind)
{
	return kind >= GFX_META_POP_INT;
}

#endif
