#ifndef GFX_TEST_DATA_H
#define GFX_TEST_DATA_H

#include <gfx/gfx_stream.h>
#include <string.h>

#define TEST_DATA_TABLE ((gfx_data_table_t){(gfx_data_entry_t[4096]){{0}}, 4096})

/* Allocate IDs from the records already in this stream, including after reset. */
static inline gfx_result_t test_data_append(gfx_bytebuf_t *stream, const void *bytes, uint32_t size, uint32_t *id)
{
	if (!bytes && size)
		return GFX_ERROR_INVALID_ARGUMENT;
	if (size && size > UINTPTR_MAX - (uintptr_t)bytes)
		return GFX_ERROR_SIZE_OVERFLOW;
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream->buf, stream->offset);
	gfx_cmd_view_t view;
	uint32_t next = 1;
	while (gfx_cmd_next(&iter, &view)) {
		if (view.header.opcode == GFX_OP_LL_DATA) {
			cmd_data_t data;
			memcpy(&data, view.bytes, sizeof(data));
			if (data.id == UINT32_MAX)
				return GFX_ERROR_SIZE_OVERFLOW;
			if (data.id >= next)
				next = data.id + 1;
		}
	}
	if (iter.result.code != GFX_OK)
		return iter.result.code;
	gfx_result_t result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = next, .size = size, .bytes = bytes});
	if (result == GFX_OK)
		*id = next;
	return result;
}

static inline gfx_result_t test_data_command_append(
	gfx_bytebuf_t *stream, void *command, uint32_t command_size,
	uint32_t *id, const void *bytes, uint32_t size, uint16_t opcode)
{
	gfx_result_t result = test_data_append(stream, bytes, size, id);
	if (result != GFX_OK)
		return result;
	gfx_cmd_header_t header;
	memcpy(&header, command, sizeof(header));
	header.opcode = opcode;
	header.byte_size = command_size;
	memcpy(command, &header, sizeof(header));
	return gfx_cmd_push(stream, command);
}

#endif
