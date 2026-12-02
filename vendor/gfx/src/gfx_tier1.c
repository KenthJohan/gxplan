#include "gfx_tier1_internal.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static gfx_result_t array_bytes(uint32_t count, size_t element, size_t *bytes)
{
	if (count && element > SIZE_MAX / count)
		return GFX_ERROR_SIZE_OVERFLOW;
	*bytes = (size_t)count * element;
	return GFX_OK;
}

gfx_result_t gfx_tier1_ranges_disjoint(const void *a, size_t a_size, const void *b, size_t b_size)
{
	if (!a_size || !b_size)
		return GFX_OK;
	if (!a || !b)
		return GFX_ERROR_INVALID_ARGUMENT;
	uintptr_t first = (uintptr_t)a, second = (uintptr_t)b;
	if (a_size > UINTPTR_MAX - first || b_size > UINTPTR_MAX - second)
		return GFX_ERROR_SIZE_OVERFLOW;
	return first < second + b_size && second < first + a_size ? GFX_ERROR_INVALID_ARGUMENT : GFX_OK;
}

gfx_result_t gfx_tier1_workspace_disjoint(gfx_tier1_workspace_t workspace, const void *ptr, size_t size)
{
	size_t passes, draws;
	gfx_result_t code = array_bytes(workspace.pass_capacity, sizeof(*workspace.passes), &passes);
	if (code != GFX_OK)
		return code;
	code = array_bytes(workspace.draw_capacity, sizeof(*workspace.draws), &draws);
	if (code != GFX_OK)
		return code;
	code = gfx_tier1_ranges_disjoint(workspace.passes, passes, ptr, size);
	return code != GFX_OK ? code : gfx_tier1_ranges_disjoint(workspace.draws, draws, ptr, size);
}

gfx_result_t gfx_tier1_workspace_check(gfx_tier1_workspace_t workspace, const void *input, uint32_t size, gfx_data_table_t table)
{
	const size_t alignment = offsetof(struct { char c; uint32_t value; }, value);
	if ((!workspace.passes && workspace.pass_capacity) || (!workspace.draws && workspace.draw_capacity) ||
	    (workspace.pass_capacity && (uintptr_t)workspace.passes % alignment) ||
	    (workspace.draw_capacity && (uintptr_t)workspace.draws % alignment))
		return GFX_ERROR_INVALID_ARGUMENT;
	size_t passes, draws, entries;
	gfx_result_t code = array_bytes(workspace.pass_capacity, sizeof(*workspace.passes), &passes);
	if (code != GFX_OK)
		return code;
	code = array_bytes(workspace.draw_capacity, sizeof(*workspace.draws), &draws);
	if (code != GFX_OK)
		return code;
	code = array_bytes(table.capacity, sizeof(*table.entries), &entries);
	if (code != GFX_OK)
		return code;
	code = gfx_tier1_ranges_disjoint(input, size, table.entries, entries);
	if (code != GFX_OK)
		return code;
	code = gfx_tier1_ranges_disjoint(workspace.passes, passes, workspace.draws, draws);
	if (code != GFX_OK)
		return code;
	code = gfx_tier1_workspace_disjoint(workspace, input, size);
	return code != GFX_OK ? code : gfx_tier1_workspace_disjoint(workspace, table.entries, entries);
}

static gfx_validation_result_t result(gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	return (gfx_validation_result_t){code, offset, opcode};
}

gfx_result_t gfx_tier1_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size, uint64_t *payload_size)
{
	switch (opcode) {
	case GFX_OP_HL_PASS_DEFINE:
		*fixed_size = sizeof(gfx_hl_pass_define_t);
		break;
	case GFX_OP_HL_DRAW_PACKET:
		*fixed_size = sizeof(gfx_hl_draw_packet_t);
		break;
	case GFX_OP_HL_FRAME_SUBMIT_ALL:
		*fixed_size = sizeof(gfx_cmd_header_t);
		break;
	default:
		return gfx_command_layout(opcode, cmd, available, fixed_size, payload_size);
	}
	*payload_size = 0;
	return available < *fixed_size ? GFX_ERROR_INVALID_RECORD_SIZE : GFX_OK;
}

gfx_validation_result_t gfx_tier1_workspace_size(const void *input, uint32_t size, gfx_tier1_workspace_size_t *required)
{
	if (!required)
		return result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	*required = (gfx_tier1_workspace_size_t){0};
	gfx_cmd_iter_t iter = gfx_cmd_iter(input, size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_HL_PASS_DEFINE)
			required->passes++;
		else if (cmd.header.opcode == GFX_OP_HL_DRAW_PACKET)
			required->draws++;
	}
	return iter.result;
}

static bool prefix_opcode(uint16_t opcode)
{
	return opcode == GFX_OP_LL_NOP || opcode == GFX_OP_LL_DATA ||
	       (opcode >= GFX_OP_LL_WINDOW_CREATE && opcode <= GFX_OP_LL_WINDOW_DESTROY) ||
	       (opcode >= GFX_OP_LL_BUFFER_CREATE && opcode <= GFX_OP_LL_PIPELINE_DESTROY);
}

gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size, gfx_data_table_t table, gfx_tier1_workspace_t workspace)
{
	gfx_cmd_iter_t iter = gfx_cmd_iter(input, size);
	if (iter.result.code != GFX_OK)
		return iter.result;
	gfx_result_t check = gfx_tier1_workspace_check(workspace, input, size, table);
	if (check != GFX_OK)
		return result(check, 0, UINT16_MAX);
	gfx_result_t reset = gfx_data_table_reset(table);
	if (reset != GFX_OK)
		return result(reset, 0, UINT16_MAX);
	gfx_cmd_view_t cmd;
	uint32_t pass_count = 0, draw_count = 0;
	bool rendering = false, submitted = false, transient = false;
	while (gfx_cmd_next(&iter, &cmd)) {
		uint32_t fixed_size;
		uint64_t payload_size;
		gfx_result_t code = gfx_tier1_layout(cmd.header.opcode, cmd.bytes, cmd.header.byte_size, &fixed_size, &payload_size);
		if (code != GFX_OK)
			return result(code, cmd.offset, cmd.header.opcode);
		if ((uint64_t)fixed_size + ((payload_size + 3u) & ~(uint64_t)3u) != cmd.header.byte_size)
			return result(GFX_ERROR_INVALID_PAYLOAD_SIZE, cmd.offset, cmd.header.opcode);
		if (submitted)
			return result(GFX_ERROR_INVALID_ORDER, cmd.offset, cmd.header.opcode);
		if (cmd.header.opcode >= GFX_OP_TIER1_MIN && cmd.header.opcode <= GFX_OP_TIER1_MAX) {
			if (cmd.header.flags)
				return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
			switch (cmd.header.opcode) {
			case GFX_OP_HL_PASS_DEFINE: {
				gfx_hl_pass_define_t pass;
				memcpy(&pass, cmd.bytes, sizeof(pass));
				if (!pass.pass_id || !pass.window_id || !pass.color_target)
					return result(GFX_ERROR_INVALID_HANDLE, cmd.offset, cmd.header.opcode);
				for (unsigned i = 0; i < 4; i++)
					if (!isfinite(pass.clear_rgba[i]))
						return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
				for (uint32_t i = 0; i < pass_count; i++) {
					gfx_hl_pass_define_t other;
					memcpy(&other, (const uint8_t *)input + workspace.passes[i], sizeof(other));
					if (pass.pass_id == other.pass_id || (pass.window_id == other.window_id && pass.pass_order == other.pass_order))
						return result(GFX_ERROR_INVALID_HANDLE, cmd.offset, cmd.header.opcode);
				}
				if (pass_count == workspace.pass_capacity)
					return result(GFX_ERROR_CAPACITY_EXCEEDED, cmd.offset, cmd.header.opcode);
				workspace.passes[pass_count++] = cmd.offset;
				rendering = true;
				break;
			}
			case GFX_OP_HL_DRAW_PACKET: {
				gfx_hl_draw_packet_t draw;
				memcpy(&draw, cmd.bytes, sizeof(draw));
				if (!draw.pass_id || !draw.pipeline_id || (!!draw.vertex_buffer_id == !!draw.vertex_data_id))
					return result(GFX_ERROR_INVALID_HANDLE, cmd.offset, cmd.header.opcode);
				if (!draw.vertex_count || draw.first_vertex > INT32_MAX || draw.vertex_count > INT32_MAX)
					return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
				if (draw.layer > GFX_DRAW_TRANSPARENT || !isfinite(draw.depth))
					return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
				if (draw.vertex_data_id) {
					transient = true;
					if (draw.vertex_data_id >= table.capacity)
						return result(GFX_ERROR_CAPACITY_EXCEEDED, cmd.offset, cmd.header.opcode);
					if (!table.entries[draw.vertex_data_id].defined)
						return result(GFX_ERROR_INVALID_HANDLE, cmd.offset, cmd.header.opcode);
					if (!draw.vertex_stride || (draw.vertex_stride & 3u) ||
					    ((uint64_t)draw.first_vertex + draw.vertex_count) * draw.vertex_stride > table.entries[draw.vertex_data_id].size)
						return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
				} else if (draw.vertex_stride) {
					return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
				}
				if (draw_count == workspace.draw_capacity)
					return result(GFX_ERROR_CAPACITY_EXCEEDED, cmd.offset, cmd.header.opcode);
				workspace.draws[draw_count++] = cmd.offset;
				rendering = true;
				break;
			}
			case GFX_OP_HL_FRAME_SUBMIT_ALL:
				submitted = true;
				break;
			default:
				return result(GFX_ERROR_UNSUPPORTED_OPCODE, cmd.offset, cmd.header.opcode);
			}
		} else {
			if ((rendering && cmd.header.opcode != GFX_OP_LL_DATA) || !prefix_opcode(cmd.header.opcode))
				return result(GFX_ERROR_INVALID_ORDER, cmd.offset, cmd.header.opcode);
			code = gfx_data_record_validate(table, cmd.header.opcode, cmd.bytes);
			if (code != GFX_OK)
				return result(code, cmd.offset, cmd.header.opcode);
		}
	}
	if (iter.result.code != GFX_OK)
		return iter.result;
	if (!submitted)
		return result(GFX_ERROR_INVALID_ORDER, size, UINT16_MAX);
	if (transient) {
		if (!workspace.scratch_buffer_id || !workspace.scratch_data_id)
			return result(GFX_ERROR_INVALID_HANDLE, size, UINT16_MAX);
		if (workspace.scratch_data_id >= table.capacity)
			return result(GFX_ERROR_CAPACITY_EXCEEDED, size, UINT16_MAX);
		if (table.entries[workspace.scratch_data_id].defined)
			return result(GFX_ERROR_INVALID_HANDLE, size, UINT16_MAX);
		gfx_cmd_iter_t check_iter = gfx_cmd_iter(input, size);
		gfx_cmd_view_t check_cmd;
		while (gfx_cmd_next(&check_iter, &check_cmd)) {
			gfx_handle_t buffer = 0;
			switch (check_cmd.header.opcode) {
			case GFX_OP_LL_BUFFER_CREATE: {
				cmd_buffer_create_t value;
				memcpy(&value, check_cmd.bytes, sizeof(value));
				buffer = value.buffer_id;
				break;
			}
			case GFX_OP_LL_BUFFER_UPLOAD: {
				cmd_buffer_upload_t value;
				memcpy(&value, check_cmd.bytes, sizeof(value));
				buffer = value.buffer_id;
				break;
			}
			case GFX_OP_LL_BUFFER_DESTROY: {
				cmd_buffer_destroy_t value;
				memcpy(&value, check_cmd.bytes, sizeof(value));
				buffer = value.buffer_id;
				break;
			}
			case GFX_OP_HL_DRAW_PACKET: {
				gfx_hl_draw_packet_t value;
				memcpy(&value, check_cmd.bytes, sizeof(value));
				buffer = value.vertex_buffer_id;
				break;
			}
			default:
				break;
			}
			if (buffer == workspace.scratch_buffer_id)
				return result(GFX_ERROR_INVALID_HANDLE, check_cmd.offset, check_cmd.header.opcode);
		}
	}
	for (uint32_t i = 0; i < draw_count; i++) {
		gfx_hl_draw_packet_t draw;
		memcpy(&draw, (const uint8_t *)input + workspace.draws[i], sizeof(draw));
		bool found = false;
		for (uint32_t j = 0; j < pass_count; j++) {
			gfx_hl_pass_define_t pass;
			memcpy(&pass, (const uint8_t *)input + workspace.passes[j], sizeof(pass));
			if (pass.pass_id == draw.pass_id) {
				found = true;
				break;
			}
		}
		if (!found)
			return result(GFX_ERROR_INVALID_HANDLE, workspace.draws[i], GFX_OP_HL_DRAW_PACKET);
	}
	return result(GFX_OK, size, UINT16_MAX);
}
