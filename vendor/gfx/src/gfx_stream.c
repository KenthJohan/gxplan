#include <gfx/gfx_stream.h>

#include <string.h>

gfx_result_t gfx_cmd_push(gfx_bytebuf_t *stream, const void *command)
{
	gfx_cmd_header_t header;
	if (!stream || (stream->offset & 3u) || !command)
		return GFX_ERROR_INVALID_ARGUMENT;
	memcpy(&header, command, sizeof(header));
	if (header.byte_size < sizeof(header) || (header.byte_size & 3u))
		return GFX_ERROR_INVALID_COMMAND_SIZE;
	if (header.opcode == GFX_OP_LL_DATA)
		return GFX_ERROR_INVALID_ARGUMENT;
	return gfx_bytebuf_append(stream, command, header.byte_size);
}

gfx_result_t gfx_cmd_push_data(gfx_bytebuf_t *stream, uint32_t id, const void *bytes, uint32_t size)
{
	if (!stream || (stream->offset & 3u) || !id || (!bytes && size))
		return GFX_ERROR_INVALID_ARGUMENT;
	uint32_t padding = (4u - (size & 3u)) & 3u;
	if (size > UINT32_MAX - sizeof(cmd_data_t) - padding)
		return GFX_ERROR_SIZE_OVERFLOW;
	cmd_data_t data = {{GFX_OP_LL_DATA, 0, (uint32_t)sizeof(data) + size + padding}, id, size};
	const uint8_t zero[3] = {0};
	const gfx_bytebuf_span_t spans[] = {{&data, sizeof(data)}, {bytes, size}, {zero, padding}};
	return gfx_bytebuf_appendv(stream, spans, 3);
}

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
