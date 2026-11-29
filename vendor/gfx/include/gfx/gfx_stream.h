#ifndef GFX_STREAM_H
#define GFX_STREAM_H

#include "gfx_bytebuf.h"
#include "gfx_commands.h"
#include <stdbool.h>

/** @file Stream recording, record descriptors, and stream execution state. */

#ifdef __cplusplus
extern "C" {
#endif

/** Frame lifecycle state maintained while recording. */
typedef enum {
	GFX_STREAM_OUTSIDE_FRAME = 0, ///< No frame is active.
	GFX_STREAM_IN_FRAME, ///< A frame is active but no pass is active.
	GFX_STREAM_IN_PASS ///< A frame and pass are active.
} gfx_stream_state_t;

/** Mutable recorder state and caller-owned output buffer. */
typedef struct {
	gfx_bytebuf_t      bytes; ///< Serialized command bytes.
	gfx_stream_state_t state; ///< Current frame/pass state.
	gfx_handle_t       frame_window; ///< Window for the active frame.
	gfx_result_t       error; ///< First retained recording error.
} gfx_stream_t;

/** Descriptor for one record in a push-vector operation. */
typedef struct {
	uint16_t    opcode; ///< Record opcode.
	uint16_t    flags; ///< Record flags.
	const void *cmd; ///< Fixed command payload.
	uint32_t    cmd_size; ///< Size of fixed command payload.
	const void *extra; ///< Optional variable payload.
	uint32_t    extra_size; ///< Size of variable payload.
	bool        unsafe; ///< Append without validated layout or ordering.
} gfx_stream_record_t;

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

/** Initialize a stream recorder with caller-owned byte storage.
 * @param stream Stream to reset.
 * @note Assign bytes.buf and bytes.capacity before use. Reset before reuse.
 */
void gfx_stream_reset(gfx_stream_t *stream);

/** Append and validate one command record.
 * @param stream Stream recorder.
 * @param opcode Record opcode.
 * @param flags Record flags.
 * @param cmd Fixed command payload.
 * @param cmd_size Size of the fixed payload.
 * @param extra Optional variable payload.
 * @param extra_size Size of the variable payload.
 * @return GFX_OK on success, or the first retained recording error.
 * @note A failed push changes neither bytes nor stream state.
 */
gfx_result_t gfx_stream_push(gfx_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size);

/** Append one record without opcode, layout, payload, or ordering validation.
 * @param stream Stream recorder.
 * @param opcode Record opcode.
 * @param flags Record flags.
 * @param cmd Fixed command payload.
 * @param cmd_size Size of the fixed payload.
 * @param extra Optional variable payload.
 * @param extra_size Size of the variable payload.
 * @return GFX_OK on success, or a buffer/recording error.
 * @note Source storage must not overlap the destination. Validate before execution.
 */
gfx_result_t gfx_stream_push_unsafe(gfx_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size);

/** Push a vector of records in order using their selected push mode.
 * @param stream Stream recorder.
 * @param records Array of record descriptors.
 * @param count Number of descriptors; may be zero with a NULL records array.
 * @return GFX_OK on success, or the first retained recording error.
 * @note Stops at the first error while retaining previously appended records.
 *       The array and descriptors must not overlap appended destinations.
 */
gfx_result_t gfx_stream_pushv(gfx_stream_t *stream, const gfx_stream_record_t *const *records, uint32_t count);

#ifdef __cplusplus
}
#endif

#endif
