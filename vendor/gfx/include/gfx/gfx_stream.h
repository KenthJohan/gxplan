#ifndef GFX_STREAM_H
#define GFX_STREAM_H

#include "gfx_bytebuf.h"
#include "gfx_commands.h"
#include <stdbool.h>

/** @file Command stream iteration. */

#ifdef __cplusplus
extern "C" {
#endif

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
