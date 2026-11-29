#include "gfx_validate_internal.h"

#include <string.h>

gfx_cmd_iter_t gfx_cmd_iter(const void *bytes, uint32_t size)
{
	gfx_cmd_iter_t iter = {.bytes = bytes, .size = size, .result = {.code = GFX_OK, .opcode = UINT16_MAX}};
	if (!bytes && size)
		iter.result.code = GFX_ERROR_NULL_STREAM;
	return iter;
}

bool gfx_cmd_next(gfx_cmd_iter_t *iter, gfx_cmd_view_t *cmd)
{
	if (iter->result.code != GFX_OK || iter->offset == iter->size)
		return false;
	uint32_t remaining = iter->size - iter->offset;
	iter->result.offset = iter->offset;
	iter->result.opcode = UINT16_MAX;
	if (remaining < sizeof(gfx_cmd_header_t)) {
		iter->result.code = GFX_ERROR_TRUNCATED_HEADER;
		return false;
	}
	memcpy(&cmd->header, iter->bytes + iter->offset, sizeof(cmd->header));
	iter->result.opcode = cmd->header.opcode;
	if (cmd->header.byte_size < sizeof(cmd->header) || (cmd->header.byte_size & 3u)) {
		iter->result.code = GFX_ERROR_INVALID_RECORD_SIZE;
		return false;
	}
	if (cmd->header.byte_size > remaining) {
		iter->result.code = GFX_ERROR_TRUNCATED_RECORD;
		return false;
	}
	cmd->bytes = iter->bytes + iter->offset;
	cmd->offset = iter->offset;
	iter->offset += cmd->header.byte_size;
	iter->result.offset = iter->offset;
	iter->result.opcode = UINT16_MAX;
	return true;
}

void gfx_stream_reset(gfx_stream_t *stream)
{
	stream->bytes.offset = 0;
	stream->state        = GFX_STREAM_OUTSIDE_FRAME;
	stream->frame_window = GFX_NULL_HANDLE;
	stream->error        = GFX_OK;
}

static gfx_result_t gfx_stream_append_record(gfx_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size)
{
	uint64_t         padded_extra;
	uint64_t         total_size;
	gfx_cmd_header_t header;
	gfx_result_t     result;

	if (!stream) {
		return GFX_ERROR_INVALID_ARGUMENT;
	}
	if (stream->error != GFX_OK) {
		return stream->error;
	}
	if (!stream->bytes.buf || !cmd || cmd_size < sizeof(header) || (cmd_size & 3u) || (!extra && extra_size) || stream->bytes.offset > stream->bytes.capacity || (stream->bytes.offset & 3u)) {
		stream->error = GFX_ERROR_INVALID_ARGUMENT;
		return stream->error;
	}

	padded_extra = ((uint64_t)extra_size + 3u) & ~(uint64_t)3u;
	total_size   = (uint64_t)cmd_size + padded_extra;
	if (total_size > UINT32_MAX) {
		stream->error = GFX_ERROR_SIZE_OVERFLOW;
		return stream->error;
	}

	memcpy(&header, cmd, sizeof(header));
	header.opcode    = opcode;
	header.flags     = flags;
	header.byte_size = (uint32_t)total_size;

	const uint8_t            padding[3] = {0};
	const gfx_bytebuf_span_t spans[]    = {{&header, sizeof(header)}, {(const uint8_t *)cmd + sizeof(header), cmd_size - sizeof(header)}, {extra, extra_size}, {padding, (uint32_t)(padded_extra - extra_size)}};
	result                              = gfx_bytebuf_appendv(&stream->bytes, spans, sizeof(spans) / sizeof(spans[0]));
	if (result != GFX_OK) {
		stream->error = result;
	}
	return result;
}

gfx_result_t gfx_stream_push_unsafe(gfx_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size)
{
	return gfx_stream_append_record(stream, opcode, flags, cmd, cmd_size, extra, extra_size);
}

gfx_result_t gfx_stream_push(gfx_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size)
{
	uint64_t           padded_extra;
	uint64_t           total_size;
	uint64_t           expected_payload;
	uint32_t           fixed_size;
	gfx_stream_state_t next_state;
	gfx_handle_t       next_window;
	gfx_result_t       validation;
	gfx_result_t       result;

	if (!stream) {
		return GFX_ERROR_INVALID_ARGUMENT;
	}
	if (stream->error != GFX_OK) {
		return stream->error;
	}
	if (!stream->bytes.buf || !cmd || cmd_size < sizeof(gfx_cmd_header_t) || (cmd_size & 3u) || (!extra && extra_size) || stream->bytes.offset > stream->bytes.capacity || (stream->bytes.offset & 3u) || stream->state < GFX_STREAM_OUTSIDE_FRAME || stream->state > GFX_STREAM_IN_PASS) {
		stream->error = GFX_ERROR_INVALID_ARGUMENT;
		return stream->error;
	}

	padded_extra = ((uint64_t)extra_size + 3u) & ~(uint64_t)3u;
	total_size   = (uint64_t)cmd_size + padded_extra;
	if (total_size > UINT32_MAX) {
		stream->error = GFX_ERROR_SIZE_OVERFLOW;
		return stream->error;
	}

	validation = gfx_command_layout(opcode, cmd, cmd_size, &fixed_size, &expected_payload);
	if (validation == GFX_ERROR_INVALID_RECORD_SIZE) {
		stream->error = GFX_ERROR_INVALID_COMMAND_SIZE;
		return stream->error;
	}
	if (validation != GFX_OK) {
		stream->error = validation;
		return stream->error;
	}
	if (cmd_size != fixed_size) {
		stream->error = GFX_ERROR_INVALID_COMMAND_SIZE;
		return stream->error;
	}
	if (expected_payload != extra_size) {
		stream->error = GFX_ERROR_INVALID_PAYLOAD_SIZE;
		return stream->error;
	}

	next_state  = stream->state;
	next_window = stream->frame_window;
	validation  = gfx_command_transition(opcode, cmd, &next_state, &next_window);
	if (validation != GFX_OK) {
		stream->error = validation;
		return stream->error;
	}
	result = gfx_stream_append_record(stream, opcode, flags, cmd, cmd_size, extra, extra_size);
	if (result != GFX_OK) {
		return result;
	}
	stream->state        = next_state;
	stream->frame_window = next_window;
	return GFX_OK;
}

gfx_result_t gfx_stream_pushv(gfx_stream_t *stream, const gfx_stream_record_t *const *records, uint32_t count)
{
	if (!stream) {
		return GFX_ERROR_INVALID_ARGUMENT;
	}
	if (stream->error != GFX_OK) {
		return stream->error;
	}
	if (!records && count) {
		stream->error = GFX_ERROR_INVALID_ARGUMENT;
		return stream->error;
	}
	for (uint32_t i = 0; i < count; i++) {
		const gfx_stream_record_t *record = records[i];
		if (!record) {
			stream->error = GFX_ERROR_INVALID_ARGUMENT;
			return stream->error;
		}
		gfx_result_t result = record->unsafe
		    ? gfx_stream_push_unsafe(stream, record->opcode, record->flags, record->cmd, record->cmd_size, record->extra, record->extra_size)
		    : gfx_stream_push(stream, record->opcode, record->flags, record->cmd, record->cmd_size, record->extra, record->extra_size);
		if (result != GFX_OK) {
			return result;
		}
	}
	return GFX_OK;
}
