#include <gfx/gfx_tier1.h>

#include <string.h>

static gfx_validation_result_t compile_result(gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	return (gfx_validation_result_t){ code, offset, opcode };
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

static gfx_result_t emit(gfx_stream_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, uint32_t *map_count, uint32_t input_offset, uint16_t input_opcode,
    uint16_t output_opcode, uint16_t flags, const void *record, uint32_t size)
{
	if (*map_count == map_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	uint32_t     output_offset = output->bytes.offset;
	gfx_result_t code          = gfx_stream_push_unsafe(output, output_opcode, flags, record, size, NULL, 0);
	if (code != GFX_OK)
		return code;
	map[*map_count] = (gfx_source_map_entry_t){ output_offset, input_offset, input_opcode };
	(*map_count)++;
	return GFX_OK;
}

gfx_validation_result_t gfx_tier1_compile(
    const void *input, uint32_t size, gfx_stream_t *output, gfx_source_map_entry_t *map, uint32_t map_capacity, gfx_compiled_stream_t *compiled)
{
	if (compiled)
		memset(compiled, 0, sizeof(*compiled));
	if (output)
		gfx_stream_reset(output);
	if (!output || !compiled)
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	if (!output->bytes.buf || (!map && map_capacity))
		return compile_result(GFX_ERROR_INVALID_ARGUMENT, 0, UINT16_MAX);
	gfx_validation_result_t validation = gfx_tier1_validate(input, size);
	if (validation.code != GFX_OK)
		return validation;

	const uint8_t *bytes  = input;
	uint32_t       offset = 0;
	uint32_t       count  = 0;
	while (offset < size) {
		gfx_cmd_header_t header;
		memcpy(&header, bytes + offset, sizeof(header));
		const uint8_t *record = bytes + offset;
		gfx_result_t   code;
		switch (header.opcode) {
		case GFX_OP_HL_PASS_BEGIN: {
			gfx_hl_pass_begin_t source;
			memcpy(&source, record, sizeof(source));
			cmd_pass_begin_t pass = { .color_tex_id = source.color_target,
				.clear_flags                        = GFX_CLEAR_COLOR,
				.clear_rgba                         = { source.clear_rgba[0], source.clear_rgba[1], source.clear_rgba[2], source.clear_rgba[3] } };
			code                  = emit(output, map, map_capacity, &count, offset, header.opcode, GFX_OP_LL_PASS_BEGIN, 0, &pass, sizeof(pass));
			break;
		}
		case GFX_OP_HL_DRAW: {
			gfx_hl_draw_t source;
			memcpy(&source, record, sizeof(source));
			cmd_bind_pipeline_t pipeline = { .pipeline_id = source.pipeline_id };
			cmd_bind_vbuffer_t  buffer   = { .buffer_id = source.vertex_buffer_id };
			cmd_draw_t          draw     = { .first_vertex = source.first_vertex, .vertex_count = source.vertex_count };
			code                         = emit(output, map, map_capacity, &count, offset, header.opcode, GFX_OP_LL_BIND_PIPELINE, 0, &pipeline, sizeof(pipeline));
			if (code == GFX_OK)
				code = emit(output, map, map_capacity, &count, offset, header.opcode, GFX_OP_LL_BIND_VBUFFER, 0, &buffer, sizeof(buffer));
			if (code == GFX_OK)
				code = emit(output, map, map_capacity, &count, offset, header.opcode, GFX_OP_LL_DRAW, 0, &draw, sizeof(draw));
			break;
		}
		case GFX_OP_HL_PASS_END: {
			gfx_cmd_header_t end = { 0 };
			code                 = emit(output, map, map_capacity, &count, offset, header.opcode, GFX_OP_LL_PASS_END, 0, &end, sizeof(end));
			break;
		}
		default:
			code = emit(output, map, map_capacity, &count, offset, header.opcode, header.opcode, header.flags, record, header.byte_size);
			break;
		}
		if (code != GFX_OK) {
			gfx_stream_reset(output);
			return compile_result(code, offset, header.opcode);
		}
		offset += header.byte_size;
	}
	validation = gfx_validate_stream(output->bytes.buf, output->bytes.offset);
	if (validation.code != GFX_OK) {
		gfx_stream_reset(output);
		return compile_result(validation.code, size, UINT16_MAX);
	}
	*compiled      = (gfx_compiled_stream_t){ output->bytes.buf, output->bytes.offset, map, count, size, 0 };
	compiled->seal = compiled_seal(compiled);
	return compile_result(GFX_OK, size, UINT16_MAX);
}

gfx_compiled_execution_result_t gfx_execute_compiled(gfx_backend_t *backend, const gfx_compiled_stream_t *compiled)
{
	gfx_compiled_execution_result_t result = { .execution = { .code = GFX_ERROR_INVALID_ARGUMENT, .opcode = UINT16_MAX }, .input_offset = UINT32_MAX, .input_opcode = UINT16_MAX };
	if (!compiled || !compiled->bytes || (!compiled->map && compiled->map_count))
		return result;
	gfx_validation_result_t validation = gfx_validate_stream(compiled->bytes, compiled->size);
	if (validation.code != GFX_OK) {
		result.execution.code   = validation.code;
		result.execution.offset = validation.offset;
		result.execution.opcode = validation.opcode;
		return result;
	}
	uint32_t offset = 0;
	uint32_t count  = 0;
	while (offset < compiled->size) {
		if (count >= compiled->map_count)
			return result;
		const gfx_source_map_entry_t *entry = &compiled->map[count];
		if (entry->output_offset != offset || entry->input_offset >= compiled->input_size || (count && entry->input_offset < compiled->map[count - 1].input_offset))
			return result;
		gfx_cmd_header_t header;
		memcpy(&header, compiled->bytes + offset, sizeof(header));
		offset += header.byte_size;
		count++;
	}
	if (count != compiled->map_count || compiled->seal != compiled_seal(compiled))
		return result;
	result.execution = gfx_execute_stream(backend, compiled->bytes, compiled->size);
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
