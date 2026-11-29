#include "gfx_tier1_internal.h"
#include "gfx_validate_internal.h"

#include <math.h>
#include <string.h>

static gfx_validation_result_t result(gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	return (gfx_validation_result_t){ code, offset, opcode };
}

gfx_result_t gfx_tier1_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size, uint64_t *payload_size)
{
	switch (opcode) {
	case GFX_OP_HL_PASS_BEGIN:
		*fixed_size = sizeof(gfx_hl_pass_begin_t);
		break;
	case GFX_OP_HL_DRAW:
		*fixed_size = sizeof(gfx_hl_draw_t);
		break;
	case GFX_OP_HL_PASS_END:
		*fixed_size = sizeof(gfx_cmd_header_t);
		break;
	default:
		return gfx_command_layout(opcode, cmd, available, fixed_size, payload_size);
	}
	*payload_size = 0;
	return available < *fixed_size ? GFX_ERROR_INVALID_RECORD_SIZE : GFX_OK;
}

gfx_result_t gfx_tier1_transition(uint16_t opcode, uint16_t flags, const void *cmd, gfx_stream_state_t *state, gfx_handle_t *window, gfx_tier1_pass_t *pass)
{
	if (opcode == GFX_OP_LL_DATA)
		return GFX_OK;
	if (opcode >= GFX_OP_TIER1_MIN && opcode <= GFX_OP_TIER1_MAX) {
		if (flags)
			return GFX_ERROR_UNSUPPORTED_VALUE;
		switch (opcode) {
		case GFX_OP_HL_PASS_BEGIN: {
			gfx_hl_pass_begin_t value;
			memcpy(&value, cmd, sizeof(value));
			if (*state != GFX_STREAM_IN_FRAME || *pass != GFX_TIER1_NO_PASS)
				return GFX_ERROR_INVALID_ORDER;
			if (!value.color_target)
				return GFX_ERROR_INVALID_HANDLE;
			for (unsigned i = 0; i < 4; i++)
				if (!isfinite(value.clear_rgba[i]))
					return GFX_ERROR_UNSUPPORTED_VALUE;
			*state = GFX_STREAM_IN_PASS;
			*pass  = GFX_TIER1_HIGH_PASS;
			return GFX_OK;
		}
		case GFX_OP_HL_DRAW: {
			gfx_hl_draw_t value;
			memcpy(&value, cmd, sizeof(value));
			if (*pass != GFX_TIER1_HIGH_PASS)
				return GFX_ERROR_INVALID_ORDER;
			if (!value.pipeline_id || !value.vertex_buffer_id)
				return GFX_ERROR_INVALID_HANDLE;
			if (!value.vertex_count || value.first_vertex > INT32_MAX || value.vertex_count > INT32_MAX)
				return GFX_ERROR_UNSUPPORTED_VALUE;
			return GFX_OK;
		}
		case GFX_OP_HL_PASS_END:
			if (*pass != GFX_TIER1_HIGH_PASS)
				return GFX_ERROR_INVALID_ORDER;
			*state = GFX_STREAM_IN_FRAME;
			*pass  = GFX_TIER1_NO_PASS;
			return GFX_OK;
		default:
			return GFX_ERROR_UNSUPPORTED_OPCODE;
		}
	}
	if (*pass == GFX_TIER1_HIGH_PASS)
		return GFX_ERROR_INVALID_ORDER;
	if (*state != GFX_STREAM_OUTSIDE_FRAME &&
	    ((opcode >= GFX_OP_LL_WINDOW_CREATE && opcode <= GFX_OP_LL_WINDOW_DESTROY) || (opcode >= GFX_OP_LL_BUFFER_CREATE && opcode <= GFX_OP_LL_PIPELINE_DESTROY)))
		return GFX_ERROR_INVALID_ORDER;
	gfx_result_t code = gfx_command_transition(opcode, cmd, state, window);
	if (code != GFX_OK)
		return code;
	if (opcode == GFX_OP_LL_PASS_BEGIN)
		*pass = GFX_TIER1_LOW_PASS;
	else if (opcode == GFX_OP_LL_PASS_END)
		*pass = GFX_TIER1_NO_PASS;
	return GFX_OK;
}

gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size, gfx_data_table_t table)
{
	gfx_cmd_iter_t     iter   = gfx_cmd_iter(input, size);
	gfx_cmd_view_t     cmd;
	gfx_stream_state_t state  = GFX_STREAM_OUTSIDE_FRAME;
	gfx_handle_t       window = GFX_NULL_HANDLE;
	gfx_tier1_pass_t   pass   = GFX_TIER1_NO_PASS;
	if (iter.result.code != GFX_OK)
		return iter.result;
	gfx_result_t reset = gfx_data_table_reset(table);
	if (reset != GFX_OK)
		return result(reset, 0, UINT16_MAX);
	while (gfx_cmd_next(&iter, &cmd)) {
		uint32_t     fixed_size;
		uint64_t     payload_size;
		gfx_result_t code = gfx_tier1_layout(cmd.header.opcode, cmd.bytes, cmd.header.byte_size, &fixed_size, &payload_size);
		if (code != GFX_OK)
			return result(code, cmd.offset, cmd.header.opcode);
		if ((uint64_t)fixed_size + ((payload_size + 3u) & ~(uint64_t)3u) != cmd.header.byte_size)
			return result(GFX_ERROR_INVALID_PAYLOAD_SIZE, cmd.offset, cmd.header.opcode);
		code = gfx_data_record_validate(table, cmd.header.opcode, cmd.bytes);
		if (code != GFX_OK)
			return result(code, cmd.offset, cmd.header.opcode);
		code = gfx_tier1_transition(cmd.header.opcode, cmd.header.flags, cmd.bytes, &state, &window, &pass);
		if (code != GFX_OK)
			return result(code, cmd.offset, cmd.header.opcode);
	}
	if (iter.result.code != GFX_OK)
		return iter.result;
	if (state == GFX_STREAM_IN_PASS)
		return result(GFX_ERROR_INCOMPLETE_PASS, iter.offset, UINT16_MAX);
	if (state == GFX_STREAM_IN_FRAME)
		return result(GFX_ERROR_INCOMPLETE_FRAME, iter.offset, UINT16_MAX);
	return result(GFX_OK, iter.offset, UINT16_MAX);
}
