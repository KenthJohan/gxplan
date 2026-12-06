#include <gfx/gfx_tier1.h>

#include "gfx_tier1_internal.h"
#include <stdlib.h>
#include <string.h>

static gfx_validation_result_t compile_result(gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	return (gfx_validation_result_t){code, offset, opcode};
}

static gfx_result_t emit(gfx_bytebuf_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, uint32_t *map_count, uint32_t input_offset, uint16_t input_opcode, const void *record, uint32_t size)
{
	if (*map_count == map_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	uint32_t     output_offset = output->offset;
	gfx_result_t code          = gfx_bytebuf_append(output, record, size);
	if (code != GFX_OK)
		return code;
	map[*map_count] = (gfx_source_map_entry_t){output_offset, input_offset, input_opcode};
	(*map_count)++;
	return GFX_OK;
}

static gfx_hl_draw_packet_t read_draw(const uint8_t *bytes, uint32_t offset)
{
	gfx_hl_draw_packet_t draw;
	memcpy(&draw, bytes + offset, sizeof(draw));
	return draw;
}

static gfx_validation_result_t compile_submission(
const void *input, uint32_t size, gfx_bytebuf_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, uint32_t *map_count, gfx_data_table_t table, gfx_tier1_workspace_t workspace, uint32_t *packed_offsets, gfx_tier1_compiler_t *compiler)
{
	if (!compiler || !compiler->initialized)
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	gfx_result_t check = gfx_tier1_workspace_check(workspace, input, size, table);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), input, size);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler->pipelines, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines), input, size);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler->pipeline_staging, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipeline_staging), input, size);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler->data_layout_ids, (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_layout_ids), input, size);
	if (check == GFX_OK && output)
		check = gfx_tier1_workspace_disjoint(workspace, output, sizeof(*output));
	if (check == GFX_OK && output)
		check = gfx_tier1_workspace_disjoint(workspace, output->buf, output->capacity);
	if (check == GFX_OK && output)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), output, sizeof(*output));
	if (check == GFX_OK && output)
		check = gfx_ranges_disjoint(compiler->pipelines, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines), output->buf, output->capacity);
	if (check == GFX_OK && output)
		check = gfx_ranges_disjoint(compiler->pipeline_staging, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipeline_staging), output->buf, output->capacity);
	if (check == GFX_OK && output)
		check = gfx_ranges_disjoint(compiler->data_layout_ids, (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_layout_ids), output->buf, output->capacity);
#if SIZE_MAX < UINT64_MAX
	if (check == GFX_OK && (uint64_t)map_capacity * sizeof(*map) > SIZE_MAX)
		check = GFX_ERROR_SIZE_OVERFLOW;
#endif
	if (check == GFX_OK)
		check = gfx_tier1_workspace_disjoint(workspace, map, (size_t)map_capacity * sizeof(*map));
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), map, (size_t)map_capacity * sizeof(*map));
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler->pipelines, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines), map, (size_t)map_capacity * sizeof(*map));
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler->pipeline_staging, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipeline_staging), map, (size_t)map_capacity * sizeof(*map));
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler->data_layout_ids, (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_layout_ids), map, (size_t)map_capacity * sizeof(*map));
	if (check != GFX_OK)
		return compile_result(check, 0, UINT16_MAX);
	if (output && map_count) {
#if SIZE_MAX < UINT64_MAX
		if ((uint64_t)table.capacity * sizeof(*table.entries) > SIZE_MAX)
			return compile_result(GFX_ERROR_SIZE_OVERFLOW, 0, UINT16_MAX);
#endif
		struct region { const void *ptr; size_t size; } regions[] = {
			{input, size}, {table.entries, (size_t)table.capacity * sizeof(*table.entries)},
			{output, sizeof(*output)}, {output->buf, output->capacity},
			{map, (size_t)map_capacity * sizeof(*map)}, {map_count, sizeof(*map_count)}
		};
		for (size_t i = 0; i < sizeof(regions) / sizeof(regions[0]); i++) {
			for (size_t j = i + 1; j < sizeof(regions) / sizeof(regions[0]); j++) {
				check = gfx_ranges_disjoint(regions[i].ptr, regions[i].size, regions[j].ptr, regions[j].size);
				if (check != GFX_OK)
					return compile_result(check, 0, UINT16_MAX);
			}
		}
		if (!output->buf || (!map && map_capacity))
			return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	}
	if (output && map_count) {
		gfx_tier1_storage_range_t borrowed_ranges[] = {
			{output, sizeof(*output)},
			{output->buf, output->capacity},
			{map, (size_t)map_capacity * sizeof(*map)},
			{map_count, sizeof(*map_count)}
		};
		check = gfx_tier1_borrowed_data_check(
			input, size, table, workspace, compiler,
			borrowed_ranges, sizeof(borrowed_ranges) / sizeof(borrowed_ranges[0]));
		if (check != GFX_OK)
			return compile_result(check, 0, UINT16_MAX);
	}
	if (map_count)
		*map_count = 0;
	if (output)
		output->offset = 0;
	if (!output || !map_count)
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	gfx_validation_result_t validation = gfx_tier1_validate(input, size, table, workspace, compiler);
	if (validation.code != GFX_OK)
		return validation;

	gfx_tier1_workspace_size_t required;
	validation = gfx_tier1_workspace_size(input, size, &required);
	if (validation.code != GFX_OK)
		return validation;
	const uint8_t *bytes = input;
	uint64_t packed_size = 0;
	uint32_t transient_origin = UINT32_MAX;
	for (uint32_t i = 0; i < required.draws; i++) {
		gfx_hl_draw_packet_t draw = read_draw(bytes, workspace.draws[i]);
		packed_offsets[i] = 0;
		if (draw.vertex_data_id) {
			if (transient_origin == UINT32_MAX)
				transient_origin = workspace.draws[i];
			uint64_t blob_size = ((uint64_t)table.entries[draw.vertex_data_id].size + 3u) & ~(uint64_t)3u;
			if (blob_size > UINT32_MAX || packed_size > UINT32_MAX - blob_size)
				return compile_result(GFX_ERROR_SIZE_OVERFLOW, workspace.draws[i], GFX_OP_HL_DRAW_PACKET);
			packed_offsets[i] = (uint32_t)packed_size;
			packed_size += blob_size;
		}
	}
	uint32_t next_scratch_capacity = compiler->scratch_capacity;
	if (packed_size > next_scratch_capacity) {
		if (packed_size > UINT32_MAX - 3u)
			return compile_result(GFX_ERROR_SIZE_OVERFLOW, transient_origin, GFX_OP_HL_DRAW_PACKET);
		next_scratch_capacity = (uint32_t)((packed_size + 3u) & ~(uint64_t)3u);
	}
	for (uint32_t i = 1; i < required.passes; i++) {
		uint32_t offset = workspace.passes[i], j = i;
		gfx_hl_pass_define_t value;
		memcpy(&value, bytes + offset, sizeof(value));
		while (j) {
			gfx_hl_pass_define_t previous;
			memcpy(&previous, bytes + workspace.passes[j - 1], sizeof(previous));
			if (previous.window_id < value.window_id ||
			    (previous.window_id == value.window_id && previous.pass_order < value.pass_order))
				break;
			workspace.passes[j] = workspace.passes[j - 1];
			j--;
		}
		workspace.passes[j] = offset;
	}

	gfx_cmd_iter_t iter   = gfx_cmd_iter(input, size);
	gfx_cmd_view_t cmd;
	uint32_t       count  = 0;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_HL_TYPED_DATA) {
			gfx_hl_typed_data_t typed;
			memcpy(&typed, cmd.bytes, sizeof(typed));
			cmd_data_t data = {
				.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(data)},
				.id = typed.id, .size = typed.size, .bytes = typed.bytes
			};
			gfx_result_t code = emit(output, map, map_capacity, &count, cmd.offset, cmd.header.opcode, &data, sizeof(data));
			if (code != GFX_OK) {
				output->offset = 0;
				return compile_result(code, cmd.offset, cmd.header.opcode);
			}
			continue;
		}
		if (cmd.header.opcode == GFX_OP_HL_TYPED_PIPELINE_CREATE) {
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
			gfx_result_t code = emit(output, map, map_capacity, &count, cmd.offset, cmd.header.opcode, &pipeline, sizeof(pipeline));
			if (code != GFX_OK) {
				output->offset = 0;
				return compile_result(code, cmd.offset, cmd.header.opcode);
			}
			continue;
		}
		if (cmd.header.opcode >= GFX_OP_TIER1_MIN)
			continue;
		gfx_result_t code = emit(output, map, map_capacity, &count, cmd.offset, cmd.header.opcode, cmd.bytes, cmd.header.byte_size);
		if (code != GFX_OK) {
			output->offset = 0;
			return compile_result(code, cmd.offset, cmd.header.opcode);
		}
	}
	if (transient_origin != UINT32_MAX) {
		gfx_result_t code = GFX_OK;
		if (compiler->scratch_capacity && next_scratch_capacity > compiler->scratch_capacity) {
			cmd_buffer_destroy_t destroy = {
				.header = {.opcode = GFX_OP_LL_BUFFER_DESTROY, .byte_size = sizeof(destroy)},
				.buffer_id = compiler->scratch_buffer_id
			};
			code = emit(output, map, map_capacity, &count, transient_origin, GFX_OP_HL_DRAW_PACKET, &destroy, sizeof(destroy));
		}
		cmd_buffer_create_t create = {
		.header      = {.opcode = GFX_OP_LL_BUFFER_CREATE, .byte_size = sizeof(create)},
		.buffer_id   = compiler->scratch_buffer_id,
		.size_bytes  = next_scratch_capacity,
		.usage_flags = GFX_BUFFER_VERTEX};
		if (!compiler->scratch_capacity || next_scratch_capacity > compiler->scratch_capacity)
			if (code == GFX_OK)
				code = emit(output, map, map_capacity, &count, transient_origin, GFX_OP_HL_DRAW_PACKET, &create, sizeof(create));
		for (uint32_t i = 0; code == GFX_OK && i < required.draws; i++) {
			gfx_hl_draw_packet_t draw = read_draw(bytes, workspace.draws[i]);
			if (!draw.vertex_data_id)
				continue;
			cmd_buffer_upload_t upload = {
				.header = {.opcode = GFX_OP_LL_BUFFER_UPLOAD, .byte_size = sizeof(upload)},
				.buffer_id = compiler->scratch_buffer_id,
				.dst_offset = packed_offsets[i],
				.data_id = draw.vertex_data_id,
				.size_bytes = (uint32_t)(((uint64_t)table.entries[draw.vertex_data_id].size + 3u) & ~(uint64_t)3u)
			};
			code = emit(output, map, map_capacity, &count, workspace.draws[i], GFX_OP_HL_DRAW_PACKET, &upload, sizeof(upload));
		}
		if (code != GFX_OK) {
			output->offset = 0;
			return compile_result(code, transient_origin, GFX_OP_HL_DRAW_PACKET);
		}
	}
	/* Group each pass stably, then sort only within same-layer runs. */
	for (uint32_t i = 1; i < required.draws; i++) {
		uint32_t             offset = workspace.draws[i], j = i;
		uint32_t             packed = packed_offsets[i];
		gfx_hl_draw_packet_t value = read_draw(bytes, offset);
		while (j && read_draw(bytes, workspace.draws[j - 1]).pass_id > value.pass_id) {
			workspace.draws[j] = workspace.draws[j - 1];
			packed_offsets[j] = packed_offsets[j - 1];
			j--;
		}
		workspace.draws[j] = offset;
		packed_offsets[j] = packed;
	}
	for (uint32_t start = 0; start < required.draws;) {
		gfx_hl_draw_packet_t first = read_draw(bytes, workspace.draws[start]);
		uint32_t             end   = start + 1;
		while (end < required.draws) {
			gfx_hl_draw_packet_t next = read_draw(bytes, workspace.draws[end]);
			if (next.pass_id != first.pass_id || next.layer != first.layer)
				break;
			end++;
		}
		if (first.layer != GFX_DRAW_ORDERED) {
			for (uint32_t i = start + 1; i < end; i++) {
				uint32_t             offset = workspace.draws[i], j = i;
				uint32_t             packed = packed_offsets[i];
				gfx_hl_draw_packet_t value = read_draw(bytes, offset);
				while (j > start) {
					gfx_hl_draw_packet_t prev   = read_draw(bytes, workspace.draws[j - 1]);
					bool                 before = first.layer == GFX_DRAW_OPAQUE ? value.pipeline_id < prev.pipeline_id : value.depth > prev.depth;
					if (!before)
						break;
					workspace.draws[j] = workspace.draws[j - 1];
					packed_offsets[j] = packed_offsets[j - 1];
					j--;
				}
				workspace.draws[j] = offset;
				packed_offsets[j] = packed;
			}
		}
		start = end;
	}
	for (uint32_t i = 0; i < required.passes;) {
		gfx_hl_pass_define_t first;
		memcpy(&first, bytes + workspace.passes[i], sizeof(first));
		uint32_t last = i + 1, origin = workspace.passes[i];
		while (last < required.passes) {
			gfx_hl_pass_define_t next;
			memcpy(&next, bytes + workspace.passes[last], sizeof(next));
			if (next.window_id != first.window_id)
				break;
			if (workspace.passes[last] < origin)
				origin = workspace.passes[last];
			last++;
		}
		cmd_frame_t frame = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN, .byte_size = sizeof(frame)}, .window_id = first.window_id};
		gfx_result_t code = emit(output, map, map_capacity, &count, origin, GFX_OP_HL_PASS_DEFINE, &frame, sizeof(frame));
		if (code != GFX_OK) {
			output->offset = 0;
			return compile_result(code, origin, GFX_OP_HL_PASS_DEFINE);
		}
		for (; i < last; i++) {
			uint32_t pass_offset = workspace.passes[i];
			gfx_hl_pass_define_t source;
			memcpy(&source, bytes + pass_offset, sizeof(source));
			cmd_pass_begin_t pass = {
				.header = {.opcode = GFX_OP_LL_PASS_BEGIN, .byte_size = sizeof(pass)},
				.color_tex_id = source.color_target, .clear_flags = GFX_CLEAR_COLOR,
				.clear_rgba = {source.clear_rgba[0], source.clear_rgba[1], source.clear_rgba[2], source.clear_rgba[3]}
			};
			code = emit(output, map, map_capacity, &count, pass_offset, GFX_OP_HL_PASS_DEFINE, &pass, sizeof(pass));
			if (code != GFX_OK) {
				output->offset = 0;
				return compile_result(code, pass_offset, GFX_OP_HL_PASS_DEFINE);
			}
			gfx_handle_t bound_pipeline = 0, bound_buffer = 0;
			uint32_t bound_offset = 0, bound_stride = 0;
			for (uint32_t j = 0; j < required.draws; j++) {
				uint32_t draw_offset = workspace.draws[j];
				gfx_hl_draw_packet_t packet;
				memcpy(&packet, bytes + draw_offset, sizeof(packet));
				if (packet.pass_id != source.pass_id)
					continue;
				cmd_bind_pipeline_t pipeline = {.header = {.opcode = GFX_OP_LL_BIND_PIPELINE, .byte_size = sizeof(pipeline)}, .pipeline_id = packet.pipeline_id};
				cmd_bind_vbuffer_t buffer = {
					.header = {.opcode = GFX_OP_LL_BIND_VBUFFER, .byte_size = sizeof(buffer)},
					.buffer_id = packet.vertex_data_id ? compiler->scratch_buffer_id : packet.vertex_buffer_id,
					.offset_bytes = packet.vertex_data_id ? packed_offsets[j] : 0,
					.expected_stride = 0
				};
				cmd_draw_t draw = {.header = {.opcode = GFX_OP_LL_DRAW, .byte_size = sizeof(draw)}, .first_vertex = packet.first_vertex, .vertex_count = packet.vertex_count};
				code = GFX_OK;
				if (bound_pipeline != pipeline.pipeline_id) {
					code = emit(output, map, map_capacity, &count, draw_offset, GFX_OP_HL_DRAW_PACKET, &pipeline, sizeof(pipeline));
					bound_pipeline = pipeline.pipeline_id;
				}
				if (code == GFX_OK && (bound_buffer != buffer.buffer_id || bound_offset != buffer.offset_bytes || bound_stride != buffer.expected_stride)) {
					code = emit(output, map, map_capacity, &count, draw_offset, GFX_OP_HL_DRAW_PACKET, &buffer, sizeof(buffer));
					bound_buffer = buffer.buffer_id;
					bound_offset = buffer.offset_bytes;
					bound_stride = buffer.expected_stride;
				}
				if (code == GFX_OK)
					code = emit(output, map, map_capacity, &count, draw_offset, GFX_OP_HL_DRAW_PACKET, &draw, sizeof(draw));
				if (code != GFX_OK) {
					output->offset = 0;
					return compile_result(code, draw_offset, GFX_OP_HL_DRAW_PACKET);
				}
			}
			gfx_cmd_header_t end = {.opcode = GFX_OP_LL_PASS_END, .byte_size = sizeof(end)};
			code = emit(output, map, map_capacity, &count, pass_offset, GFX_OP_HL_PASS_DEFINE, &end, sizeof(end));
			if (code != GFX_OK) {
				output->offset = 0;
				return compile_result(code, pass_offset, GFX_OP_HL_PASS_DEFINE);
			}
		}
		frame.header.opcode = GFX_OP_LL_FRAME_END;
		code = emit(output, map, map_capacity, &count, origin, GFX_OP_HL_PASS_DEFINE, &frame, sizeof(frame));
		if (code != GFX_OK) {
			output->offset = 0;
			return compile_result(code, origin, GFX_OP_HL_PASS_DEFINE);
		}
	}
	validation = gfx_validate_stream(output->buf, output->offset, table);
	if (validation.code != GFX_OK) {
		output->offset = 0;
		return compile_result(validation.code, size, UINT16_MAX);
	}
	*map_count = count;
	memcpy(compiler->pipelines, compiler->pipeline_staging, (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines));
	compiler->scratch_capacity = next_scratch_capacity;
	return compile_result(GFX_OK, size, UINT16_MAX);
}

gfx_result_t gfx_tier1_compile(gfx_tier1_compiler_t *compiler, const gfx_bytebuf_t *in_stream, gfx_bytebuf_t *out_stream)
{
	if (!compiler || !compiler->initialized || !in_stream || !out_stream)
		return GFX_ERROR_INVALID_ARGUMENT;
	gfx_result_t check = gfx_ranges_disjoint(compiler, sizeof(*compiler), in_stream, sizeof(*in_stream));
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), out_stream, sizeof(*out_stream));
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), in_stream->buf, in_stream->offset);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(compiler, sizeof(*compiler), out_stream->buf, out_stream->capacity);
	if (check != GFX_OK)
		return check;
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(in_stream, sizeof(*in_stream), out_stream, sizeof(*out_stream));
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(in_stream, sizeof(*in_stream), out_stream->buf, out_stream->capacity);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(out_stream, sizeof(*out_stream), in_stream->buf, in_stream->offset);
	if (check == GFX_OK)
		check = gfx_ranges_disjoint(in_stream->buf, in_stream->offset, out_stream->buf, out_stream->capacity);
	if (check != GFX_OK) {
		compiler->last_result = compile_result(check, 0, UINT16_MAX);
		return check;
	}
	size_t pipeline_bytes = (size_t)compiler->pipeline_capacity * sizeof(*compiler->pipelines);
	size_t layout_bytes = (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_layout_ids);
	gfx_tier1_storage_range_t compiler_ranges[] = {
		{compiler->pipelines, pipeline_bytes}, {compiler->pipeline_staging, pipeline_bytes},
		{compiler->data_layout_ids, layout_bytes},
		{compiler->data_entries, compiler->data_entries ? (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_entries) : 0},
		{compiler->pass_offsets, (size_t)compiler->pass_capacity * sizeof(*compiler->pass_offsets)},
		{compiler->draw_offsets, (size_t)compiler->draw_capacity * 2u * sizeof(*compiler->draw_offsets)},
		{compiler->map, (size_t)compiler->map_capacity * sizeof(*compiler->map)}
	};
	gfx_tier1_storage_range_t stream_ranges[] = {
		{in_stream, sizeof(*in_stream)}, {in_stream->buf, in_stream->offset},
		{out_stream, sizeof(*out_stream)}, {out_stream->buf, out_stream->capacity}
	};
	for (size_t i = 0; i < sizeof(compiler_ranges) / sizeof(compiler_ranges[0]); i++) {
		for (size_t j = 0; j < sizeof(stream_ranges) / sizeof(stream_ranges[0]); j++) {
			check = gfx_ranges_disjoint(compiler_ranges[i].ptr, compiler_ranges[i].size,
				stream_ranges[j].ptr, stream_ranges[j].size);
			if (check != GFX_OK)
				return check;
		}
	}
	if (in_stream->offset > in_stream->capacity || (!in_stream->buf && in_stream->offset) || !out_stream->buf) {
		compiler->last_result = compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
		return GFX_ERROR_INVALID_ARGUMENT;
	}
	gfx_tier1_storage_range_t ranges[] = {
		{out_stream, sizeof(*out_stream)}, {out_stream->buf, out_stream->capacity},
		{compiler->data_entries, compiler->data_entries ? (size_t)compiler->data_layout_capacity * sizeof(*compiler->data_entries) : 0},
		{compiler->pass_offsets, (size_t)compiler->pass_capacity * sizeof(*compiler->pass_offsets)},
		{compiler->draw_offsets, (size_t)compiler->draw_capacity * 2u * sizeof(*compiler->draw_offsets)},
		{compiler->map, (size_t)compiler->map_capacity * sizeof(*compiler->map)}
	};
	check = gfx_tier1_borrowed_data_check(in_stream->buf, in_stream->offset,
		(gfx_data_table_t){0}, (gfx_tier1_workspace_t){0}, compiler,
		ranges, sizeof(ranges) / sizeof(ranges[0]));
	if (check != GFX_OK) {
		compiler->last_result = compile_result(check, 0, UINT16_MAX);
		return check;
	}
	compiler->map_count = 0;
	gfx_tier1_workspace_size_t required;
	gfx_validation_result_t result = gfx_tier1_workspace_size(in_stream->buf, in_stream->offset, &required);
	if (result.code != GFX_OK) {
		out_stream->offset = 0;
		compiler->last_result = result;
		return result.code;
	}
	uint64_t max_records = (uint64_t)in_stream->offset / sizeof(gfx_cmd_header_t) +
		(uint64_t)required.draws * 4u + (uint64_t)required.passes * 4u + 2u;
	uint32_t map_capacity = out_stream->capacity / sizeof(gfx_cmd_header_t);
	if (max_records < map_capacity)
		map_capacity = (uint32_t)max_records;
	if ((uint64_t)map_capacity * sizeof(gfx_source_map_entry_t) > SIZE_MAX ||
	    (uint64_t)compiler->data_layout_capacity * sizeof(gfx_data_entry_t) > SIZE_MAX ||
	    (uint64_t)required.passes * sizeof(uint32_t) > SIZE_MAX ||
	    (uint64_t)required.draws * 2u * sizeof(uint32_t) > SIZE_MAX) {
		out_stream->offset = 0;
		compiler->last_result = compile_result(GFX_ERROR_SIZE_OVERFLOW, 0, UINT16_MAX);
		return GFX_ERROR_SIZE_OVERFLOW;
	}
	if (!compiler->data_entries) {
		compiler->data_entries = malloc((size_t)compiler->data_layout_capacity * sizeof(*compiler->data_entries));
		if (!compiler->data_entries)
			goto allocation_failed;
	}
	if (required.passes > compiler->pass_capacity) {
		uint32_t *passes = realloc(compiler->pass_offsets, (size_t)required.passes * sizeof(*passes));
		if (!passes)
			goto allocation_failed;
		compiler->pass_offsets = passes;
		compiler->pass_capacity = required.passes;
	}
	if (required.draws > compiler->draw_capacity) {
		uint32_t *draws = realloc(compiler->draw_offsets, (size_t)required.draws * 2u * sizeof(*draws));
		if (!draws)
			goto allocation_failed;
		compiler->draw_offsets = draws;
		compiler->draw_capacity = required.draws;
	}
	if (map_capacity > compiler->map_capacity) {
		gfx_source_map_entry_t *map = realloc(compiler->map, (size_t)map_capacity * sizeof(*map));
		if (!map)
			goto allocation_failed;
		compiler->map = map;
		compiler->map_capacity = map_capacity;
	}
	uint32_t map_count = 0;
	result = compile_submission(in_stream->buf, in_stream->offset, out_stream, compiler->map, map_capacity,
		&map_count, (gfx_data_table_t){compiler->data_entries, compiler->data_layout_capacity},
		(gfx_tier1_workspace_t){compiler->pass_offsets, required.passes, compiler->draw_offsets, required.draws},
		compiler->draw_offsets ? compiler->draw_offsets + compiler->draw_capacity : NULL, compiler);
	if (result.code == GFX_OK)
		compiler->map_count = map_count;
	compiler->last_result = result;
	return result.code;

allocation_failed:
	out_stream->offset = 0;
	compiler->last_result = compile_result(GFX_ERROR_OUT_OF_MEMORY, 0, UINT16_MAX);
	return GFX_ERROR_OUT_OF_MEMORY;
}

uint32_t gfx_compiler_map_error_offset(const gfx_tier1_compiler_t *compiler, uint32_t output_offset)
{
	for (uint32_t i = 0; i < compiler->map_count; i++)
		if (compiler->map[i].output_offset == output_offset)
			return compiler->map[i].input_offset;
	return UINT32_MAX;
}
