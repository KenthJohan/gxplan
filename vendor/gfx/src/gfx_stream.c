#include <gfx/gfx_stream.h>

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

gfx_result_t gfx_cmd_append(gfx_bytebuf_t *buffer, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size)
{
	if (!buffer || !cmd || cmd_size < sizeof(gfx_cmd_header_t) || (cmd_size & 3u) ||
	    (!extra && extra_size) || (buffer->offset & 3u))
		return GFX_ERROR_INVALID_ARGUMENT;

	uint64_t padded_extra = ((uint64_t)extra_size + 3u) & ~(uint64_t)3u;
	uint64_t total_size = (uint64_t)cmd_size + padded_extra;
	if (total_size > UINT32_MAX)
		return GFX_ERROR_SIZE_OVERFLOW;

	gfx_cmd_header_t header;
	memcpy(&header, cmd, sizeof(header));
	header.byte_size = (uint32_t)total_size;
	const uint8_t padding[3] = {0};
	const gfx_bytebuf_span_t spans[] = {
		{&header, sizeof(header)},
		{(const uint8_t *)cmd + sizeof(header), cmd_size - sizeof(header)},
		{extra, extra_size},
		{padding, (uint32_t)(padded_extra - extra_size)}
	};
	return gfx_bytebuf_appendv(buffer, spans, sizeof(spans) / sizeof(spans[0]));
}

gfx_result_t gfx_cmd_appendv(gfx_bytebuf_t *buffer, const gfx_cmd_record_t *const *records, uint32_t count)
{
	if (!buffer || (!records && count))
		return GFX_ERROR_INVALID_ARGUMENT;
	gfx_result_t validation = gfx_bytebuf_appendv(buffer, NULL, 0);
	if (validation != GFX_OK)
		return validation;
	for (uint32_t i = 0; i < count; i++) {
		const gfx_cmd_record_t *record = records[i];
		if (!record)
			return GFX_ERROR_INVALID_ARGUMENT;
		gfx_result_t result = gfx_cmd_append(buffer, record->cmd, record->cmd_size, record->extra, record->extra_size);
		if (result != GFX_OK)
			return result;
	}
	return GFX_OK;
}
