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
