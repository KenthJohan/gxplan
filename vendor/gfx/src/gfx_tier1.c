#include "gfx_tier1_internal.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static gfx_result_t array_bytes(uint32_t count, size_t element, size_t *bytes)
{
	if (count && element > SIZE_MAX / count)
		return GFX_ERROR_SIZE_OVERFLOW;
	*bytes = (size_t)count * element;
	return GFX_OK;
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
	code = gfx_ranges_disjoint(workspace.passes, passes, ptr, size);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(workspace.draws, draws, ptr, size);
	return code;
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
	code = gfx_ranges_disjoint(input, size, table.entries, entries);
	if (code != GFX_OK)
		return code;
	code = gfx_ranges_disjoint(workspace.passes, passes, workspace.draws, draws);
	if (code != GFX_OK)
		return code;
	code = gfx_tier1_workspace_disjoint(workspace, input, size);
	if (code == GFX_OK)
		code = gfx_tier1_workspace_disjoint(workspace, table.entries, entries);
	return code;
}

gfx_result_t gfx_tier1_compiler_init(gfx_tier1_compiler_t *compiler, gfx_tier1_pipeline_state_t *pipelines, gfx_tier1_pipeline_state_t *pipeline_staging, uint32_t pipeline_capacity, gfx_layout_id_t *data_layout_ids, uint32_t data_layout_capacity, gfx_handle_t scratch_buffer_id)
{
	if (!compiler || !pipelines || !pipeline_staging || pipeline_capacity < 2 ||
	    !data_layout_ids || !data_layout_capacity || !scratch_buffer_id)
		return GFX_ERROR_INVALID_ARGUMENT;
	if (pipeline_capacity > SIZE_MAX / sizeof(*pipelines) ||
	    data_layout_capacity > SIZE_MAX / sizeof(*data_layout_ids))
		return GFX_ERROR_SIZE_OVERFLOW;
	const size_t pipeline_alignment = offsetof(struct { char c; gfx_tier1_pipeline_state_t value; }, value);
	const size_t layout_alignment = offsetof(struct { char c; gfx_layout_id_t value; }, value);
	if ((uintptr_t)pipelines % pipeline_alignment ||
	    (uintptr_t)pipeline_staging % pipeline_alignment ||
	    (uintptr_t)data_layout_ids % layout_alignment)
		return GFX_ERROR_INVALID_ARGUMENT;
	size_t pipeline_bytes = (size_t)pipeline_capacity * sizeof(*pipelines);
	size_t layout_bytes = (size_t)data_layout_capacity * sizeof(*data_layout_ids);
	gfx_result_t check = gfx_ranges_disjoint(compiler, sizeof(*compiler), pipelines, pipeline_bytes);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), pipeline_staging, pipeline_bytes);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), data_layout_ids, layout_bytes);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(pipelines, pipeline_bytes, pipeline_staging, pipeline_bytes);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(pipelines, pipeline_bytes, data_layout_ids, layout_bytes);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(pipeline_staging, pipeline_bytes, data_layout_ids, layout_bytes);
	if (check != GFX_OK)
		return check;
	memset(pipelines, 0, pipeline_bytes);
	memset(pipeline_staging, 0, pipeline_bytes);
	memset(data_layout_ids, 0, layout_bytes);
	*compiler = (gfx_tier1_compiler_t){
		.pipelines = pipelines,
		.pipeline_staging = pipeline_staging,
		.pipeline_capacity = pipeline_capacity,
		.data_layout_ids = data_layout_ids,
		.data_layout_capacity = data_layout_capacity,
		.scratch_buffer_id = scratch_buffer_id,
		.initialized = true
	};
	return GFX_OK;
}

gfx_result_t gfx_compiler_reset(gfx_tier1_compiler_t *compiler)
{
	if (!compiler || !compiler->initialized)
		return GFX_ERROR_INVALID_ARGUMENT;
	free(compiler->data_entries);
	free(compiler->pass_offsets);
	free(compiler->draw_offsets);
	free(compiler->map);
	compiler->data_entries = NULL;
	compiler->pass_offsets = NULL;
	compiler->pass_capacity = 0;
	compiler->draw_offsets = NULL;
	compiler->draw_capacity = 0;
	compiler->map = NULL;
	compiler->map_count = 0;
	compiler->map_capacity = 0;
	compiler->scratch_capacity = 0;
	compiler->last_result = (gfx_validation_result_t){0};
	memset(compiler->pipelines, 0, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines));
	memset(compiler->pipeline_staging, 0, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipeline_staging));
	memset(compiler->data_layout_ids, 0, (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_layout_ids));
	return GFX_OK;
}

gfx_result_t gfx_tier1_compiler_destroy(gfx_tier1_compiler_t *compiler)
{
	gfx_result_t result = gfx_compiler_reset(compiler);
	if (result != GFX_OK)
		return result;
	memset(compiler, 0, sizeof(*compiler));
	return GFX_OK;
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
	case GFX_OP_HL_TYPED_DATA:
		*fixed_size = sizeof(gfx_hl_typed_data_t);
		break;
	case GFX_OP_HL_TYPED_PIPELINE_CREATE:
		*fixed_size = sizeof(gfx_hl_typed_pipeline_create_t);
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
	       opcode == GFX_OP_HL_TYPED_DATA || opcode == GFX_OP_HL_TYPED_PIPELINE_CREATE ||
	       (opcode >= GFX_OP_LL_WINDOW_CREATE && opcode <= GFX_OP_LL_WINDOW_DESTROY) ||
	       (opcode >= GFX_OP_LL_BUFFER_CREATE && opcode <= GFX_OP_LL_PIPELINE_DESTROY);
}

static gfx_result_t pipeline_stage_create(gfx_tier1_compiler_t *compiler, const cmd_pipeline_create_t *pipeline, gfx_layout_id_t layout_id)
{
	if (!pipeline->pipeline_id)
		return GFX_ERROR_INVALID_HANDLE;
	if (pipeline->pipeline_id >= compiler->pipeline_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	if (compiler->pipeline_staging[pipeline->pipeline_id].alive)
		return GFX_ERROR_INVALID_HANDLE;
	if (!pipeline->vertex_stride || (pipeline->vertex_stride & 3u))
		return GFX_ERROR_UNSUPPORTED_VALUE;
	compiler->pipeline_staging[pipeline->pipeline_id] = (gfx_tier1_pipeline_state_t){
		.alive = true, .vertex_stride = pipeline->vertex_stride, .layout_id = layout_id
	};
	return GFX_OK;
}

static gfx_result_t pipeline_stage_destroy(gfx_tier1_compiler_t *compiler, gfx_handle_t pipeline_id)
{
	if (!pipeline_id)
		return GFX_ERROR_INVALID_HANDLE;
	if (pipeline_id >= compiler->pipeline_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	if (!compiler->pipeline_staging[pipeline_id].alive)
		return GFX_ERROR_INVALID_HANDLE;
	compiler->pipeline_staging[pipeline_id] = (gfx_tier1_pipeline_state_t){0};
	return GFX_OK;
}

static gfx_result_t compiler_storage_check(gfx_tier1_compiler_t *compiler, const void *input, uint32_t size, gfx_data_table_t table, gfx_tier1_workspace_t workspace)
{
	if (compiler->pipeline_capacity > SIZE_MAX / sizeof(*compiler->pipelines) ||
	    compiler->data_layout_capacity > SIZE_MAX / sizeof(*compiler->data_layout_ids))
		return GFX_ERROR_SIZE_OVERFLOW;
	size_t pipeline_bytes = (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines);
	size_t layout_bytes = (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_layout_ids);
	size_t table_bytes = (size_t)table.capacity * sizeof(*table.entries);
	gfx_result_t code = gfx_ranges_disjoint(compiler, sizeof(*compiler), compiler->pipelines, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(compiler, sizeof(*compiler), compiler->pipeline_staging, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(compiler, sizeof(*compiler), compiler->data_layout_ids, layout_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(compiler->pipelines, pipeline_bytes, compiler->pipeline_staging, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(compiler->pipelines, pipeline_bytes, compiler->data_layout_ids, layout_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(compiler->pipeline_staging, pipeline_bytes, compiler->data_layout_ids, layout_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(input, size, compiler, sizeof(*compiler));
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(input, size, compiler->pipelines, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(input, size, compiler->pipeline_staging, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(input, size, compiler->data_layout_ids, layout_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(table.entries, table_bytes, compiler, sizeof(*compiler));
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(table.entries, table_bytes, compiler->pipelines, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(table.entries, table_bytes, compiler->pipeline_staging, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_ranges_disjoint(table.entries, table_bytes, compiler->data_layout_ids, layout_bytes);
	if (code == GFX_OK)
		code = gfx_tier1_workspace_disjoint(workspace, compiler, sizeof(*compiler));
	if (code == GFX_OK)
		code = gfx_tier1_workspace_disjoint(workspace, compiler->pipelines, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_tier1_workspace_disjoint(workspace, compiler->pipeline_staging, pipeline_bytes);
	if (code == GFX_OK)
		code = gfx_tier1_workspace_disjoint(workspace, compiler->data_layout_ids, layout_bytes);
	return code;
}

gfx_result_t gfx_tier1_borrowed_data_check(const void *input, uint32_t size, gfx_data_table_t table, gfx_tier1_workspace_t workspace, const gfx_tier1_compiler_t *compiler, const gfx_tier1_storage_range_t *ranges, uint32_t range_count)
{
	if (!input || !size)
		return GFX_OK;
	size_t table_bytes, pipeline_bytes, layout_bytes, pass_bytes, draw_bytes;
	gfx_result_t check = array_bytes(table.capacity, sizeof(*table.entries), &table_bytes);
	if (check == GFX_OK)
		check = array_bytes(compiler->pipeline_capacity, sizeof(*compiler->pipelines), &pipeline_bytes);
	if (check == GFX_OK)
		check = array_bytes(compiler->data_layout_capacity, sizeof(*compiler->data_layout_ids), &layout_bytes);
	if (check == GFX_OK)
		check = array_bytes(workspace.pass_capacity, sizeof(*workspace.passes), &pass_bytes);
	if (check == GFX_OK)
		check = array_bytes(workspace.draw_capacity, sizeof(*workspace.draws), &draw_bytes);
	if (check != GFX_OK)
		return check;

	const uint8_t *bytes = input;
	for (uint32_t offset = 0; size - offset >= sizeof(gfx_cmd_header_t);) {
		gfx_cmd_header_t header;
		memcpy(&header, bytes + offset, sizeof(header));
		if (header.byte_size < sizeof(header) || header.byte_size > size - offset)
			break;
		uint32_t fixed_size;
		uint64_t payload_size;
		if (gfx_tier1_layout(header.opcode, bytes + offset, size - offset, &fixed_size, &payload_size) != GFX_OK ||
		    header.byte_size < fixed_size)
			break;
		const void *data_bytes = NULL;
		uint32_t data_size = 0;
		if (header.opcode == GFX_OP_LL_DATA) {
			cmd_data_t data;
			memcpy(&data, bytes + offset, sizeof(data));
			data_bytes = data.bytes;
			data_size = data.size;
		} else if (header.opcode == GFX_OP_HL_TYPED_DATA) {
			gfx_hl_typed_data_t data;
			memcpy(&data, bytes + offset, sizeof(data));
			data_bytes = data.bytes;
			data_size = data.size;
		}
		if (data_bytes || data_size) {
			if ((check = gfx_ranges_disjoint(data_bytes, data_size, input, size)) != GFX_OK ||
			    (check = gfx_ranges_disjoint(data_bytes, data_size, table.entries, table_bytes)) != GFX_OK ||
			    (check = gfx_ranges_disjoint(data_bytes, data_size, compiler, sizeof(*compiler))) != GFX_OK ||
			    (check = gfx_ranges_disjoint(data_bytes, data_size, compiler->pipelines, pipeline_bytes)) != GFX_OK ||
			    (check = gfx_ranges_disjoint(data_bytes, data_size, compiler->pipeline_staging, pipeline_bytes)) != GFX_OK ||
			    (check = gfx_ranges_disjoint(data_bytes, data_size, compiler->data_layout_ids, layout_bytes)) != GFX_OK ||
			    (check = gfx_ranges_disjoint(data_bytes, data_size, workspace.passes, pass_bytes)) != GFX_OK ||
			    (check = gfx_ranges_disjoint(data_bytes, data_size, workspace.draws, draw_bytes)) != GFX_OK)
				return check;
			for (uint32_t i = 0; i < range_count; i++) {
				check = gfx_ranges_disjoint(data_bytes, data_size, ranges[i].ptr, ranges[i].size);
				if (check != GFX_OK)
					return check;
			}
		}
		offset += header.byte_size;
	}
	return GFX_OK;
}

static gfx_validation_result_t validate_tier2_state(const void *input, uint32_t size, gfx_data_table_t table, gfx_tier1_compiler_t *compiler)
{
	gfx_validation_result_t validation = gfx_validate_stream(input, size, table);
	if (validation.code != GFX_OK)
		return validation;
	memcpy(compiler->pipeline_staging, compiler->pipelines, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines));
	gfx_cmd_iter_t iter = gfx_cmd_iter(input, size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		gfx_result_t code = GFX_OK;
		if (cmd.header.opcode == GFX_OP_LL_PIPELINE_CREATE) {
			cmd_pipeline_create_t pipeline;
			memcpy(&pipeline, cmd.bytes, sizeof(pipeline));
			code = pipeline_stage_create(compiler, &pipeline, 0);
		} else if (cmd.header.opcode == GFX_OP_LL_PIPELINE_DESTROY) {
			cmd_pipeline_destroy_t pipeline;
			memcpy(&pipeline, cmd.bytes, sizeof(pipeline));
			code = pipeline_stage_destroy(compiler, pipeline.pipeline_id);
		}
		gfx_handle_t buffer_id = 0;
		switch (cmd.header.opcode) {
		case GFX_OP_LL_BUFFER_CREATE: {
			cmd_buffer_create_t value;
			memcpy(&value, cmd.bytes, sizeof(value));
			buffer_id = value.buffer_id;
			break;
		}
		case GFX_OP_LL_BUFFER_UPLOAD: {
			cmd_buffer_upload_t value;
			memcpy(&value, cmd.bytes, sizeof(value));
			buffer_id = value.buffer_id;
			break;
		}
		case GFX_OP_LL_BUFFER_DESTROY: {
			cmd_buffer_destroy_t value;
			memcpy(&value, cmd.bytes, sizeof(value));
			buffer_id = value.buffer_id;
			break;
		}
		case GFX_OP_LL_BIND_VBUFFER: {
			cmd_bind_vbuffer_t value;
			memcpy(&value, cmd.bytes, sizeof(value));
			buffer_id = value.buffer_id;
			break;
		}
		default:
			break;
		}
		if (code == GFX_OK && buffer_id == compiler->scratch_buffer_id)
			code = GFX_ERROR_INVALID_HANDLE;
		if (code != GFX_OK)
			return result(code, cmd.offset, cmd.header.opcode);
	}
	return result(GFX_OK, size, UINT16_MAX);
}

gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size, gfx_data_table_t table, gfx_tier1_workspace_t workspace, gfx_tier1_compiler_t *compiler)
{
	if (!compiler || !compiler->initialized ||
	    !compiler->pipeline_staging || !compiler->data_layout_ids ||
	    table.capacity > compiler->data_layout_capacity)
		return result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	gfx_cmd_iter_t iter = gfx_cmd_iter(input, size);
	if (iter.result.code != GFX_OK)
		return iter.result;
	gfx_result_t check = gfx_tier1_workspace_check(workspace, input, size, table);
	if (check != GFX_OK)
		return result(check, 0, UINT16_MAX);
	check = compiler_storage_check(compiler, input, size, table, workspace);
	if (check != GFX_OK)
		return result(check, 0, UINT16_MAX);
	check = gfx_tier1_borrowed_data_check(input, size, table, workspace, compiler, NULL, 0);
	if (check != GFX_OK)
		return result(check, 0, UINT16_MAX);

	gfx_cmd_iter_t scan = gfx_cmd_iter(input, size);
	if (scan.result.code != GFX_OK)
		return scan.result;
	gfx_cmd_view_t scan_cmd;
	bool any_tier1 = false;
	while (gfx_cmd_next(&scan, &scan_cmd))
		any_tier1 |= scan_cmd.header.opcode >= GFX_OP_TIER1_MIN && scan_cmd.header.opcode <= GFX_OP_TIER1_MAX;
	if (!any_tier1)
		return validate_tier2_state(input, size, table, compiler);
	gfx_result_t reset = gfx_data_table_reset(table);
	if (reset != GFX_OK)
		return result(reset, 0, UINT16_MAX);
	memcpy(compiler->pipeline_staging, compiler->pipelines, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines));
	memset(compiler->data_layout_ids, 0, (size_t)table.capacity * sizeof(*compiler->data_layout_ids));
	gfx_cmd_view_t cmd;
	uint32_t pass_count = 0, draw_count = 0;
	bool rendering = false, submitted = false;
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
			case GFX_OP_HL_TYPED_DATA: {
				gfx_hl_typed_data_t typed;
				memcpy(&typed, cmd.bytes, sizeof(typed));
				cmd_data_t data = {
					.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(data)},
					.id = typed.id, .size = typed.size, .bytes = typed.bytes
				};
				code = gfx_data_record_validate(table, GFX_OP_LL_DATA, (const uint8_t *)&data);
				if (code != GFX_OK)
					return result(code, cmd.offset, cmd.header.opcode);
				code = gfx_ranges_disjoint(typed.bytes, typed.size, input, size);
				if (code == GFX_OK)
					code = gfx_ranges_disjoint(typed.bytes, typed.size, table.entries, (size_t)table.capacity * sizeof(*table.entries));
				if (code == GFX_OK)
					code = gfx_tier1_workspace_disjoint(workspace, typed.bytes, typed.size);
				if (code != GFX_OK)
					return result(code, cmd.offset, cmd.header.opcode);
				compiler->data_layout_ids[typed.id] = typed.layout_id;
				break;
			}
			case GFX_OP_HL_TYPED_PIPELINE_CREATE: {
				if (rendering)
					return result(GFX_ERROR_INVALID_ORDER, cmd.offset, cmd.header.opcode);
				gfx_hl_typed_pipeline_create_t typed;
				memcpy(&typed, cmd.bytes, sizeof(typed));
				cmd_pipeline_create_t pipeline = {
					.header = {.opcode = GFX_OP_LL_PIPELINE_CREATE, .byte_size = sizeof(pipeline)},
					.pipeline_id = typed.pipeline_id, .vs_id = typed.vs_id, .fs_id = typed.fs_id,
					.target_window_id = typed.target_window_id, .vertex_stride = typed.vertex_stride,
					.attr_count = typed.attr_count, .topology = typed.topology, .cull_mode = typed.cull_mode,
					.depth_test = typed.depth_test, .blend_mode = typed.blend_mode, ._pad = typed._pad,
					.attrs_data_id = typed.attrs_data_id
				};
				code = gfx_data_record_validate(table, GFX_OP_LL_PIPELINE_CREATE, (const uint8_t *)&pipeline);
				if (code == GFX_OK)
					code = pipeline_stage_create(compiler, &pipeline, typed.layout_id);
				if (code != GFX_OK)
					return result(code, cmd.offset, cmd.header.opcode);
				break;
			}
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
				if (draw.pipeline_id >= compiler->pipeline_capacity)
					return result(GFX_ERROR_CAPACITY_EXCEEDED, cmd.offset, cmd.header.opcode);
				gfx_tier1_pipeline_state_t pipeline = compiler->pipeline_staging[draw.pipeline_id];
				if (!pipeline.alive)
					return result(GFX_ERROR_INVALID_HANDLE, cmd.offset, cmd.header.opcode);
				if (!draw.vertex_count || draw.first_vertex > INT32_MAX || draw.vertex_count > INT32_MAX)
					return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
				if (draw.layer > GFX_DRAW_TRANSPARENT || !isfinite(draw.depth))
					return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
				if (draw.vertex_data_id) {
					if (draw.vertex_data_id >= table.capacity)
						return result(GFX_ERROR_CAPACITY_EXCEEDED, cmd.offset, cmd.header.opcode);
					if (!table.entries[draw.vertex_data_id].defined)
						return result(GFX_ERROR_INVALID_HANDLE, cmd.offset, cmd.header.opcode);
					gfx_layout_id_t data_layout_id = compiler->data_layout_ids[draw.vertex_data_id];
					if (pipeline.layout_id && data_layout_id && pipeline.layout_id != data_layout_id)
						return result(GFX_ERROR_UNSUPPORTED_VALUE, cmd.offset, cmd.header.opcode);
					if (!pipeline.vertex_stride ||
					    ((uint64_t)draw.first_vertex + draw.vertex_count) * pipeline.vertex_stride > table.entries[draw.vertex_data_id].size)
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
			if (cmd.header.opcode == GFX_OP_LL_DATA) {
				cmd_data_t data;
				memcpy(&data, cmd.bytes, sizeof(data));
				code = gfx_ranges_disjoint(data.bytes, data.size, input, size);
				if (code == GFX_OK)
					code = gfx_ranges_disjoint(data.bytes, data.size, table.entries, (size_t)table.capacity * sizeof(*table.entries));
				if (code == GFX_OK)
					code = gfx_tier1_workspace_disjoint(workspace, data.bytes, data.size);
				if (code != GFX_OK)
					return result(code, cmd.offset, cmd.header.opcode);
			} else if (cmd.header.opcode == GFX_OP_LL_PIPELINE_CREATE) {
				cmd_pipeline_create_t pipeline;
				memcpy(&pipeline, cmd.bytes, sizeof(pipeline));
				code = pipeline_stage_create(compiler, &pipeline, 0);
				if (code != GFX_OK)
					return result(code, cmd.offset, cmd.header.opcode);
			} else if (cmd.header.opcode == GFX_OP_LL_PIPELINE_DESTROY) {
				cmd_pipeline_destroy_t pipeline;
				memcpy(&pipeline, cmd.bytes, sizeof(pipeline));
				code = pipeline_stage_destroy(compiler, pipeline.pipeline_id);
				if (code != GFX_OK)
					return result(code, cmd.offset, cmd.header.opcode);
			}
		}
	}
	if (iter.result.code != GFX_OK)
		return iter.result;
	if ((draw_count || pass_count) && !submitted)
		return result(GFX_ERROR_INVALID_ORDER, size, UINT16_MAX);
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
		case GFX_OP_LL_BIND_VBUFFER: {
			cmd_bind_vbuffer_t value;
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
		if (buffer == compiler->scratch_buffer_id)
			return result(GFX_ERROR_INVALID_HANDLE, check_cmd.offset, check_cmd.header.opcode);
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
