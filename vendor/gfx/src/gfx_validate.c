#include "gfx_validate_internal.h"

#include <string.h>

static gfx_validation_result_t validation_result(gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	gfx_validation_result_t result = {code, offset, opcode};
	return result;
}

gfx_result_t gfx_command_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size_out, uint64_t *payload_size_out)
{
	uint32_t fixed_size   = 0;
	uint64_t payload_size = 0;

	switch (opcode) {
	case GFX_OP_LL_NOP:
		fixed_size = sizeof(gfx_cmd_header_t);
		break;
	case GFX_OP_LL_DATA:
		fixed_size = sizeof(cmd_data_t);
		break;
	case GFX_OP_LL_WINDOW_CREATE:
		fixed_size = sizeof(cmd_window_create_t);
		break;
	case GFX_OP_LL_WINDOW_RESIZE:
		fixed_size = sizeof(cmd_window_resize_t);
		break;
	case GFX_OP_LL_WINDOW_DESTROY:
		fixed_size = sizeof(cmd_window_destroy_t);
		break;
	case GFX_OP_LL_FRAME_BEGIN:
	case GFX_OP_LL_FRAME_END:
		fixed_size = sizeof(cmd_frame_t);
		break;
	case GFX_OP_LL_BUFFER_CREATE:
		fixed_size = sizeof(cmd_buffer_create_t);
		break;
	case GFX_OP_LL_BUFFER_UPLOAD:
		fixed_size = sizeof(cmd_buffer_upload_t);
		break;
	case GFX_OP_LL_BUFFER_DESTROY:
		fixed_size = sizeof(cmd_buffer_destroy_t);
		break;
	case GFX_OP_LL_TEXTURE_CREATE:
		fixed_size = sizeof(cmd_texture_create_t);
		break;
	case GFX_OP_LL_TEXTURE_UPLOAD:
		fixed_size = sizeof(cmd_texture_upload_t);
		break;
	case GFX_OP_LL_TEXTURE_DESTROY:
		fixed_size = sizeof(cmd_texture_destroy_t);
		break;
	case GFX_OP_LL_SHADER_CREATE:
		fixed_size = sizeof(cmd_shader_create_t);
		break;
	case GFX_OP_LL_SHADER_DESTROY:
		fixed_size = sizeof(cmd_shader_destroy_t);
		break;
	case GFX_OP_LL_PIPELINE_CREATE:
		fixed_size = sizeof(cmd_pipeline_create_t);
		break;
	case GFX_OP_LL_PIPELINE_DESTROY:
		fixed_size = sizeof(cmd_pipeline_destroy_t);
		break;
	case GFX_OP_LL_PASS_BEGIN:
		fixed_size = sizeof(cmd_pass_begin_t);
		break;
	case GFX_OP_LL_PASS_END:
		fixed_size = sizeof(gfx_cmd_header_t);
		break;
	case GFX_OP_LL_SET_VIEWPORT:
		fixed_size = sizeof(cmd_set_viewport_t);
		break;
	case GFX_OP_LL_SET_SCISSOR:
		fixed_size = sizeof(cmd_set_scissor_t);
		break;
	case GFX_OP_LL_BIND_PIPELINE:
		fixed_size = sizeof(cmd_bind_pipeline_t);
		break;
	case GFX_OP_LL_BIND_VBUFFER:
		fixed_size = sizeof(cmd_bind_vbuffer_t);
		break;
	case GFX_OP_LL_BIND_IBUFFER:
		fixed_size = sizeof(cmd_bind_ibuffer_t);
		break;
	case GFX_OP_LL_BIND_UNIFORM:
		fixed_size = sizeof(cmd_bind_uniform_t);
		break;
	case GFX_OP_LL_BIND_TEXTURE:
		fixed_size = sizeof(cmd_bind_texture_t);
		break;
	case GFX_OP_LL_DRAW:
		fixed_size = sizeof(cmd_draw_t);
		break;
	case GFX_OP_LL_DRAW_INDEXED:
		fixed_size = sizeof(cmd_draw_indexed_t);
		break;
	default:
		if (opcode >= GFX_OP_TIER1_MIN && opcode <= GFX_OP_TIER1_MAX) {
			return GFX_ERROR_UNSUPPORTED_OPCODE;
		}
		return GFX_ERROR_UNKNOWN_OPCODE;
	}
	if (available < fixed_size) {
		return GFX_ERROR_INVALID_RECORD_SIZE;
	}

	switch (opcode) {
	case GFX_OP_LL_DATA: {
		cmd_data_t value;
		memcpy(&value, cmd, sizeof(value));
		payload_size = value.size;
		break;
	}
	default:
		break;
	}

	*fixed_size_out   = fixed_size;
	*payload_size_out = payload_size;
	return GFX_OK;
}

gfx_result_t gfx_data_table_reset(gfx_data_table_t table)
{
	if (!table.entries && table.capacity)
		return GFX_ERROR_INVALID_ARGUMENT;
#if SIZE_MAX < UINT64_MAX
	if ((uint64_t)table.capacity * sizeof(*table.entries) > SIZE_MAX)
		return GFX_ERROR_SIZE_OVERFLOW;
#endif
	if (table.capacity)
		memset(table.entries, 0, (size_t)table.capacity * sizeof(*table.entries));
	return GFX_OK;
}

static gfx_result_t require_data(gfx_data_table_t table, uint32_t id)
{
	if (!id)
		return GFX_ERROR_INVALID_HANDLE;
	if (id >= table.capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	return table.entries[id].defined ? GFX_OK : GFX_ERROR_INVALID_HANDLE;
}

gfx_result_t gfx_data_record_validate(gfx_data_table_t table, uint16_t opcode, const uint8_t *record)
{
	uint32_t id = 0;
	switch (opcode) {
	case GFX_OP_LL_DATA: {
		cmd_data_t value;
		memcpy(&value, record, sizeof(value));
		if (value.header.flags)
			return GFX_ERROR_UNSUPPORTED_VALUE;
		if (!value.id)
			return GFX_ERROR_INVALID_HANDLE;
		if (value.id >= table.capacity)
			return GFX_ERROR_CAPACITY_EXCEEDED;
		if (table.entries[value.id].defined)
			return GFX_ERROR_INVALID_HANDLE;
		table.entries[value.id] = (gfx_data_entry_t){record + sizeof(value), value.size, true};
		return GFX_OK;
	}
	case GFX_OP_LL_WINDOW_CREATE: {
		cmd_window_create_t value;
		memcpy(&value, record, sizeof(value));
		gfx_result_t code = require_data(table, value.title_data_id);
		if (code != GFX_OK)
			return code;
		return table.entries[value.title_data_id].size <= UINT16_MAX ? GFX_OK : GFX_ERROR_INVALID_PAYLOAD_SIZE;
	}
	case GFX_OP_LL_BUFFER_UPLOAD: {
		cmd_buffer_upload_t value;
		memcpy(&value, record, sizeof(value));
		id = value.data_id;
		break;
	}
	case GFX_OP_LL_TEXTURE_UPLOAD: {
		cmd_texture_upload_t value;
		memcpy(&value, record, sizeof(value));
		id = value.data_id;
		break;
	}
	case GFX_OP_LL_SHADER_CREATE: {
		cmd_shader_create_t value;
		memcpy(&value, record, sizeof(value));
		gfx_result_t code = require_data(table, value.code_data_id);
		if (code != GFX_OK)
			return code;
		code = require_data(table, value.entrypoint_data_id);
		if (code != GFX_OK)
			return code;
		return table.entries[value.entrypoint_data_id].size <= UINT16_MAX ? GFX_OK : GFX_ERROR_INVALID_PAYLOAD_SIZE;
	}
	case GFX_OP_LL_PIPELINE_CREATE: {
		cmd_pipeline_create_t value;
		memcpy(&value, record, sizeof(value));
		gfx_result_t code = require_data(table, value.attrs_data_id);
		if (code != GFX_OK)
			return code;
		return table.entries[value.attrs_data_id].size == (uint32_t)value.attr_count * sizeof(gfx_vertex_attr_t) ? GFX_OK : GFX_ERROR_INVALID_PAYLOAD_SIZE;
	}
	case GFX_OP_LL_BIND_UNIFORM: {
		cmd_bind_uniform_t value;
		memcpy(&value, record, sizeof(value));
		gfx_result_t code = require_data(table, value.data_id);
		if (code != GFX_OK)
			return code;
		return table.entries[value.data_id].size <= UINT16_MAX ? GFX_OK : GFX_ERROR_INVALID_PAYLOAD_SIZE;
	}
	default:
		return GFX_OK;
	}
	return require_data(table, id);
}

gfx_result_t gfx_command_transition(uint16_t opcode, const void *cmd, gfx_stream_state_t *state, gfx_handle_t *frame_window)
{
	switch (opcode) {
	case GFX_OP_LL_NOP:
	case GFX_OP_LL_DATA:
		break;
	case GFX_OP_LL_FRAME_BEGIN: {
		cmd_frame_t value;
		if (*state != GFX_STREAM_OUTSIDE_FRAME) {
			return GFX_ERROR_INVALID_ORDER;
		}
		memcpy(&value, cmd, sizeof(value));
		*frame_window = value.window_id;
		*state        = GFX_STREAM_IN_FRAME;
		break;
	}
	case GFX_OP_LL_FRAME_END: {
		cmd_frame_t value;
		if (*state != GFX_STREAM_IN_FRAME) {
			return GFX_ERROR_INVALID_ORDER;
		}
		memcpy(&value, cmd, sizeof(value));
		if (value.window_id != *frame_window) {
			return GFX_ERROR_FRAME_WINDOW_MISMATCH;
		}
		*frame_window = GFX_NULL_HANDLE;
		*state        = GFX_STREAM_OUTSIDE_FRAME;
		break;
	}
	case GFX_OP_LL_PASS_BEGIN:
		if (*state != GFX_STREAM_IN_FRAME) {
			return GFX_ERROR_INVALID_ORDER;
		}
		*state = GFX_STREAM_IN_PASS;
		break;
	case GFX_OP_LL_PASS_END:
		if (*state != GFX_STREAM_IN_PASS) {
			return GFX_ERROR_INVALID_ORDER;
		}
		*state = GFX_STREAM_IN_FRAME;
		break;
	case GFX_OP_LL_SET_VIEWPORT:
	case GFX_OP_LL_SET_SCISSOR:
	case GFX_OP_LL_BIND_PIPELINE:
	case GFX_OP_LL_BIND_VBUFFER:
	case GFX_OP_LL_BIND_IBUFFER:
	case GFX_OP_LL_BIND_UNIFORM:
	case GFX_OP_LL_BIND_TEXTURE:
	case GFX_OP_LL_DRAW:
	case GFX_OP_LL_DRAW_INDEXED:
		if (*state != GFX_STREAM_IN_PASS) {
			return GFX_ERROR_INVALID_ORDER;
		}
		break;
	default:
		if (*state == GFX_STREAM_IN_PASS) {
			return GFX_ERROR_INVALID_ORDER;
		}
		break;
	}
	return GFX_OK;
}

gfx_validation_result_t gfx_validate_stream(const void *cmd_stream, uint32_t stream_bytes, gfx_data_table_t table)
{
	gfx_cmd_iter_t     iter         = gfx_cmd_iter(cmd_stream, stream_bytes);
	gfx_cmd_view_t     cmd;
	gfx_handle_t       frame_window = GFX_NULL_HANDLE;
	gfx_stream_state_t state        = GFX_STREAM_OUTSIDE_FRAME;
	if (iter.result.code != GFX_OK)
		return iter.result;
	gfx_result_t reset = gfx_data_table_reset(table);
	if (reset != GFX_OK)
		return validation_result(reset, 0, UINT16_MAX);

	while (gfx_cmd_next(&iter, &cmd)) {
		uint32_t         fixed_size;
		uint64_t         payload_size;
		gfx_result_t     code;
		code = gfx_command_layout(cmd.header.opcode, cmd.bytes, cmd.header.byte_size, &fixed_size, &payload_size);
		if (code != GFX_OK) {
			return validation_result(code, cmd.offset, cmd.header.opcode);
		}
		if ((uint64_t)fixed_size + ((payload_size + 3u) & ~(uint64_t)3u) != cmd.header.byte_size) {
			return validation_result(GFX_ERROR_INVALID_PAYLOAD_SIZE, cmd.offset, cmd.header.opcode);
		}
		code = gfx_data_record_validate(table, cmd.header.opcode, cmd.bytes);
		if (code != GFX_OK)
			return validation_result(code, cmd.offset, cmd.header.opcode);
		code = gfx_command_transition(cmd.header.opcode, cmd.bytes, &state, &frame_window);
		if (code != GFX_OK) {
			return validation_result(code, cmd.offset, cmd.header.opcode);
		}
	}
	if (iter.result.code != GFX_OK)
		return iter.result;
	if (state == GFX_STREAM_IN_PASS) {
		return validation_result(GFX_ERROR_INCOMPLETE_PASS, iter.offset, UINT16_MAX);
	}
	if (state == GFX_STREAM_IN_FRAME) {
		return validation_result(GFX_ERROR_INCOMPLETE_FRAME, iter.offset, UINT16_MAX);
	}
	return validation_result(GFX_OK, iter.offset, UINT16_MAX);
}
