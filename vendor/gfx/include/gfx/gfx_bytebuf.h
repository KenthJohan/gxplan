#ifndef GFX_BYTEBUF_H
#define GFX_BYTEBUF_H

#include <stdint.h>
#include "gfx_result.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @file Caller-owned byte storage and append helpers. */

/** Caller-owned byte buffer. */
typedef struct {
	uint8_t *buf; ///< Storage for at most capacity bytes.
	uint32_t offset; ///< Number of bytes currently written.
	uint32_t capacity; ///< Size of buf in bytes.
} gfx_bytebuf_t;

/** Source span used by append-vector operations. */
typedef struct {
	const void *data; ///< Span bytes; may be NULL when size is zero.
	uint32_t    size; ///< Number of bytes in data.
} gfx_bytebuf_span_t;

/** Clear the contents logically without changing storage or capacity.
 * The buffer must be non-NULL.
 */
void gfx_bytebuf_reset(gfx_bytebuf_t *buffer);

/** Append bytes to caller-owned storage.
 * @param buffer Destination buffer.
 * @param data Source bytes; may be NULL when size is zero.
 * @param size Number of bytes to append.
 * @return GFX_OK on success, or an append error.
 * @note Source storage must not overlap the destination or buffer metadata.
 *       On failure, contents and offset remain unchanged.
 */
gfx_result_t gfx_bytebuf_append(gfx_bytebuf_t *buffer, const void *data, uint32_t size);

/** Append a vector of source spans.
 * @param buffer Destination buffer.
 * @param spans Array of source spans.
 * @param count Number of spans in the array.
 * @return GFX_OK on success, or an append error.
 * @note Source spans and their array must not overlap the destination or metadata.
 *       On failure, contents and offset remain unchanged.
 */
gfx_result_t gfx_bytebuf_appendv(gfx_bytebuf_t *buffer, const gfx_bytebuf_span_t *spans, uint32_t count);

#ifdef __cplusplus
}
#endif

#endif
