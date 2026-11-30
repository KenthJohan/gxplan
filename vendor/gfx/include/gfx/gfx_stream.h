#ifndef GFX_STREAM_H
#define GFX_STREAM_H

#include "gfx_bytebuf.h"
#include "gfx_commands.h"
#include <stdbool.h>

/** @file Command stream construction and iteration. */

#ifdef __cplusplus
extern "C" {
#endif

/** Append a fixed-size command using its header's byte_size.
 * The command must point to a complete header followed by at least byte_size
 * accessible bytes in total. The caller must set byte_size to the correct
 * four-byte-aligned command size. It must not be a GFX_OP_LL_DATA record.
 * Opcode-specific validation is separate.
 * The buffer offset must be four-byte aligned. The command and its bytes
 * must not overlap destination storage or buffer metadata.
 * On failure, destination contents and offset remain unchanged.
 */
gfx_result_t gfx_cmd_push(gfx_bytebuf_t *stream, const void *command);

/** Append a data record with zero padding to a four-byte boundary.
 * id must be nonzero; bytes may be NULL only if size is zero. IDs must be
 * unique within the stream. The buffer offset must be four-byte aligned.
 * Source bytes must not overlap destination storage or buffer metadata.
 * On failure, destination contents and offset remain unchanged.
 */
gfx_result_t gfx_cmd_push_data(gfx_bytebuf_t *stream, uint32_t id, const void *bytes, uint32_t size);

/** View of one possibly unaligned serialized command. */
typedef struct {
	gfx_cmd_header_t header; ///< Aligned copy of the header.
	const uint8_t   *bytes; ///< Complete record, including header and padding.
	uint32_t         offset; ///< Record offset in the input.
} gfx_cmd_view_t;

/** Iterator over serialized records. Inspect result after iteration. */
typedef struct {
	const uint8_t          *bytes;
	uint32_t                size;
	uint32_t                offset;
	gfx_validation_result_t result; ///< Framing error or GFX_OK.
} gfx_cmd_iter_t;

/** Initialize an iterator. The input must remain unchanged during iteration. */
gfx_cmd_iter_t gfx_cmd_iter(const void *bytes, uint32_t size);

/** Read the next record. False means end of input or a framing error in result.
 * This checks record framing only, not opcode, payload, or lifecycle validity.
 */
bool gfx_cmd_next(gfx_cmd_iter_t *iter, gfx_cmd_view_t *cmd);

#ifdef __cplusplus
}
#endif

#endif
