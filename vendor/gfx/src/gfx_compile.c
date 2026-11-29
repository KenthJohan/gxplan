#include <gfx/gfx_tier1.h>

#include <string.h>

static gfx_validation_result_t compile_result(gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	return (gfx_validation_result_t){code, offset, opcode};
}

static uint64_t hash_value(uint64_t hash, uint64_t value)
{
	for (unsigned i = 0; i < 8; i++) {
		hash ^= value & 0xffu;
		hash *= UINT64_C(1099511628211);
		value >>= 8;
	}
	return hash;
}

static uint64_t compiled_seal(const gfx_compiled_stream_t *compiled)
{
	uint64_t hash = UINT64_C(14695981039346656037);
	hash          = hash_value(hash, compiled->size);
	hash          = hash_value(hash, compiled->map_count);
	hash          = hash_value(hash, compiled->input_size);
	for (uint32_t i = 0; i < compiled->size; i++) {
		hash ^= compiled->bytes[i];
		hash *= UINT64_C(1099511628211);
	}
	for (uint32_t i = 0; i < compiled->map_count; i++) {
		hash = hash_value(hash, compiled->map[i].output_offset);
		hash = hash_value(hash, compiled->map[i].input_offset);
		hash = hash_value(hash, compiled->map[i].input_opcode);
	}
	return hash;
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

gfx_validation_result_t gfx_tier1_compile(
const void *input, uint32_t size, gfx_bytebuf_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, gfx_compiled_stream_t *compiled, gfx_data_table_t table)
{
	if (compiled)
		memset(compiled, 0, sizeof(*compiled));
	if (output)
		output->offset = 0;
	if (!output || !compiled)
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	if (!output->buf || (!map && map_capacity))
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	gfx_validation_result_t validation = gfx_tier1_validate(input, size, table);
	if (validation.code != GFX_OK)
		return validation;

	gfx_cmd_iter_t iter   = gfx_cmd_iter(input, size);
	gfx_cmd_view_t cmd;
	uint32_t       count  = 0;
	while (gfx_cmd_next(&iter, &cmd)) {
		gfx_cmd_header_t header = cmd.header;
		uint32_t offset = cmd.offset;
		const uint8_t *record = cmd.bytes;
		gfx_result_t   code;
		switch (header.opcode) {
		case GFX_OP_HL_PASS_BEGIN: {
			gfx_hl_pass_begin_t source;
			memcpy(&source, record, sizeof(source));
			cmd_pass_begin_t pass = {
			.header       = {.opcode = GFX_OP_LL_PASS_BEGIN, .byte_size = sizeof(cmd_pass_begin_t)},
			.color_tex_id = source.color_target,
			.clear_flags  = GFX_CLEAR_COLOR,
			.clear_rgba   = {source.clear_rgba[0], source.clear_rgba[1], source.clear_rgba[2], source.clear_rgba[3]},
			};
			code = emit(output, map, map_capacity, &count, offset, header.opcode, &pass, sizeof(pass));
			break;
		}
		case GFX_OP_HL_DRAW: {
			gfx_hl_draw_t source;
			memcpy(&source, record, sizeof(source));
			cmd_bind_pipeline_t pipeline = {.header = {.opcode = GFX_OP_LL_BIND_PIPELINE, .byte_size = sizeof(cmd_bind_pipeline_t)}, .pipeline_id = source.pipeline_id};
			cmd_bind_vbuffer_t  buffer   = {.header = {.opcode = GFX_OP_LL_BIND_VBUFFER, .byte_size = sizeof(cmd_bind_vbuffer_t)}, .buffer_id = source.vertex_buffer_id};
			cmd_draw_t          draw     = {.header = {.opcode = GFX_OP_LL_DRAW, .byte_size = sizeof(cmd_draw_t)}, .first_vertex = source.first_vertex, .vertex_count = source.vertex_count};
			code                         = emit(output, map, map_capacity, &count, offset, header.opcode, &pipeline, sizeof(pipeline));
			if (code == GFX_OK)
				code = emit(output, map, map_capacity, &count, offset, header.opcode, &buffer, sizeof(buffer));
			if (code == GFX_OK)
				code = emit(output, map, map_capacity, &count, offset, header.opcode, &draw, sizeof(draw));
			break;
		}
		case GFX_OP_HL_PASS_END: {
			gfx_cmd_header_t end = {.opcode = GFX_OP_LL_PASS_END, .byte_size = sizeof(gfx_cmd_header_t)};
			code                 = emit(output, map, map_capacity, &count, offset, header.opcode, &end, sizeof(end));
			break;
		}
		default:
			code = emit(output, map, map_capacity, &count, offset, header.opcode, record, header.byte_size);
			break;
		}
		if (code != GFX_OK) {
			output->offset = 0;
			return compile_result(code, offset, header.opcode);
		}
	}
	validation = gfx_validate_stream(output->buf, output->offset, table);
	if (validation.code != GFX_OK) {
		output->offset = 0;
		return compile_result(validation.code, size, UINT16_MAX);
	}
	*compiled      = (gfx_compiled_stream_t){output->buf, output->offset, map, count, size, 0};
	compiled->seal = compiled_seal(compiled);
	return compile_result(GFX_OK, size, UINT16_MAX);
}

gfx_validation_result_t gfx_compiled_validate(const gfx_compiled_stream_t *compiled, gfx_data_table_t table)
{
	if (!compiled || !compiled->bytes || (!compiled->map && compiled->map_count))
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	gfx_validation_result_t validation = gfx_validate_stream(compiled->bytes, compiled->size, table);
	if (validation.code != GFX_OK)
		return validation;
	gfx_cmd_iter_t iter = gfx_cmd_iter(compiled->bytes, compiled->size);
	gfx_cmd_view_t cmd;
	uint32_t count  = 0;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (count >= compiled->map_count)
			return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
		const gfx_source_map_entry_t *entry = &compiled->map[count];
		if (entry->output_offset != cmd.offset || entry->input_offset >= compiled->input_size || (count && entry->input_offset < compiled->map[count - 1].input_offset))
			return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
		count++;
	}
	if (count != compiled->map_count || compiled->seal != compiled_seal(compiled))
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	return validation;
}

gfx_compiled_execution_result_t gfx_compiled_map_result(const gfx_compiled_stream_t *compiled, gfx_execution_result_t execution)
{
	gfx_compiled_execution_result_t result = {.execution = execution, .input_offset = UINT32_MAX, .input_opcode = UINT16_MAX};
	if (result.execution.code != GFX_OK && result.execution.offset < compiled->size && result.execution.opcode != UINT16_MAX) {
		for (uint32_t i = 0; i < compiled->map_count; i++) {
			if (compiled->map[i].output_offset == result.execution.offset) {
				result.input_offset = compiled->map[i].input_offset;
				result.input_opcode = compiled->map[i].input_opcode;
				break;
			}
		}
	}
	return result;
}
