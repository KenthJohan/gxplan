#ifndef GFX_STREAM_H
#define GFX_STREAM_H

#include "gfx_bytebuf.h"
#include "gfx_commands.h"
#include <stdbool.h>

/** @file Command serialization and stream iteration. */

#ifdef __cplusplus
extern "C" {
#endif

/** Descriptor for one command in a vector append operation. */
typedef struct {
	const void *cmd; ///< Fixed command, including its opcode and flags header.
	uint32_t    cmd_size; ///< Size of fixed command payload.
	const void *extra; ///< Optional variable payload.
	uint32_t    extra_size; ///< Size of variable payload.
} gfx_cmd_record_t;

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

/** Append one framed command record without validating its semantics.
 * @param buffer Caller-owned output buffer.
 * @param cmd Fixed command including the opcode and flags header. The serializer computes byte_size.
 * @param cmd_size Size of the fixed payload.
 * @param extra Optional variable payload.
 * @param extra_size Size of the variable payload.
 * @return GFX_OK on success, or an append error.
 * @note A failed append leaves bytes and offset unchanged. Check every return
 *       value: a valid prefix does not indicate that all commands were appended.
 *       Source storage must not overlap the destination or buffer metadata.
 *       Validate the completed stream before compilation or execution.
 *       Callers must supply the payload length specified by the command:
 *       missing bytes can be indistinguishable from zero padding.
 */
gfx_result_t gfx_cmd_append(gfx_bytebuf_t *buffer, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size);

/** Append a vector of records in order.
 * @param buffer Caller-owned output buffer.
 * @param records Array of record descriptors.
 * @param count Number of descriptors; may be zero with a NULL records array.
 * @return GFX_OK on success, or the first append error.
 * @note Stops at the first error while retaining previously appended records.
 *       The array and descriptors must not overlap appended destinations.
 */
gfx_result_t gfx_cmd_appendv(gfx_bytebuf_t *buffer, const gfx_cmd_record_t *const *records, uint32_t count);

#ifdef __cplusplus
}
#endif

#endif
