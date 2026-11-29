#include "gfx_test_data.h"
#include <bake_test.h>
#include <gfx/gfx_tier1.h>

#include <math.h>
#include <string.h>


static void frame(gfx_bytebuf_t *stream)
{
	cmd_frame_t         f    = { .window_id = 1 };
	gfx_hl_pass_begin_t pass = { .color_target = 2, .clear_rgba = { 0.1f, 0.2f, 0.3f, 1 } };
	gfx_hl_draw_t       draw = { .pipeline_id = 3, .vertex_buffer_id = 4, .first_vertex = 5, .vertex_count = 6 };
	gfx_cmd_header_t    end  = { 0 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, (f.header.byte_size = sizeof(f), gfx_bytebuf_append(stream, &f, sizeof(f)))) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(stream, &pass, sizeof(pass)))) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(stream, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, (f.header.byte_size = sizeof(f), gfx_bytebuf_append(stream, &f, sizeof(f)))) == GFX_OK);
}

void GfxTier1_test_lowering(void)
{
	uint8_t                input_bytes[513], output_bytes[513];
	gfx_bytebuf_t     input  = {.buf = input_bytes + 1, .capacity = 512 };
	gfx_bytebuf_t           output = {.buf = output_bytes + 1, .capacity = 512 };
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t  compiled;
	frame(&input);
	test_assert(gfx_tier1_validate(input.buf, input.offset, TEST_DATA_TABLE).code == GFX_OK);
	gfx_validation_result_t result = gfx_tier1_compile(input.buf, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE);
	test_assert(result.code == GFX_OK && result.offset == input.offset);
	test_assert(gfx_validate_stream(compiled.bytes, compiled.size, TEST_DATA_TABLE).code == GFX_OK);
	const uint16_t expected[] = { GFX_OP_LL_FRAME_BEGIN, GFX_OP_LL_PASS_BEGIN, GFX_OP_LL_BIND_PIPELINE, GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_DRAW, GFX_OP_LL_PASS_END,
		GFX_OP_LL_FRAME_END };
	test_assert(compiled.map_count == sizeof(expected) / sizeof(expected[0]));
	for (uint32_t i = 0; i < compiled.map_count; i++) {
		gfx_cmd_header_t header;
		memcpy(&header, compiled.bytes + map[i].output_offset, sizeof(header));
		test_assert(header.opcode == expected[i]);
	}
	test_assert(map[2].input_offset == map[3].input_offset && map[3].input_offset == map[4].input_offset);
	test_assert(map[2].input_opcode == GFX_OP_HL_DRAW && map[4].input_opcode == GFX_OP_HL_DRAW);
	cmd_pass_begin_t    pass;
	cmd_bind_pipeline_t pipeline;
	cmd_bind_vbuffer_t  buffer;
	cmd_draw_t          draw;
	memcpy(&pass, compiled.bytes + map[1].output_offset, sizeof(pass));
	memcpy(&pipeline, compiled.bytes + map[2].output_offset, sizeof(pipeline));
	memcpy(&buffer, compiled.bytes + map[3].output_offset, sizeof(buffer));
	memcpy(&draw, compiled.bytes + map[4].output_offset, sizeof(draw));
	test_assert(pass.color_tex_id == 2 && pass.clear_flags == GFX_CLEAR_COLOR && pass.clear_rgba[2] == 0.3f);
	test_assert(pipeline.pipeline_id == 3 && buffer.buffer_id == 4 && buffer.slot == 0 && buffer.offset_bytes == 0);
	test_assert(draw.first_vertex == 5 && draw.vertex_count == 6);
	test_assert(gfx_validate_stream(input.buf, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_UNSUPPORTED_OPCODE);
}

void GfxTier1_test_mixed_passes(void)
{
	uint8_t                bytes[1024], out[1024];
	gfx_bytebuf_t     input  = {.buf = bytes, .capacity = sizeof(bytes) };
	gfx_bytebuf_t           output = {.buf = out, .capacity = sizeof(out) };
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t  compiled;
	const char             title[] = "abc";
	cmd_window_create_t    window  = { .header = {.opcode = GFX_OP_LL_WINDOW_CREATE, .flags = 7, .byte_size = sizeof(window)}, .window_id = 1, .swapchain_tex_id = 2 };
	union {
		uint64_t align;
		uint8_t bytes[sizeof(window) + 1];
	} source;
	test_assert(test_data_append(&input, title, 3, &window.title_data_id) == GFX_OK);
	uint32_t window_offset = input.offset;
	memcpy(source.bytes + 1, &window, sizeof(window));
	test_assert(gfx_bytebuf_append(&input, source.bytes + 1, sizeof(window)) == GFX_OK);
	test_assert(memcmp(source.bytes + 1, &window, sizeof(window)) == 0);
	gfx_cmd_header_t recorded;
	memcpy(&recorded, bytes + window_offset, sizeof(recorded));
	test_assert(recorded.opcode == GFX_OP_LL_WINDOW_CREATE && recorded.flags == 7 && recorded.byte_size == sizeof(window));
	cmd_frame_t         f    = { .window_id = 1 };
	cmd_pass_begin_t    low  = { .color_tex_id = 2, .clear_flags = GFX_CLEAR_COLOR };
	gfx_hl_pass_begin_t high = { .color_target = 2, .clear_rgba = { 0, 0, 0, 1 } };
	gfx_cmd_header_t    end  = { 0 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, (f.header.byte_size = sizeof(f), gfx_bytebuf_append(&input, &f, sizeof(f)))) == GFX_OK);
	test_assert((low.header.opcode = GFX_OP_LL_PASS_BEGIN, (low.header.byte_size = sizeof(low), gfx_bytebuf_append(&input, &low, sizeof(low)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_NOP, (end.byte_size = sizeof(end), gfx_bytebuf_append(&input, &end, sizeof(end)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&input, &end, sizeof(end)))) == GFX_OK);
	test_assert((high.header.opcode = GFX_OP_HL_PASS_BEGIN, (high.header.byte_size = sizeof(high), gfx_bytebuf_append(&input, &high, sizeof(high)))) == GFX_OK);
	uint32_t in_pass_offset = input.offset;
	uint32_t in_pass_id;
	test_assert(test_data_append(&input, "pass", 4, &in_pass_id) == GFX_OK);
	gfx_hl_draw_t high_draw = {.header = {GFX_OP_HL_DRAW, 0, sizeof(high_draw)}, .pipeline_id = 3, .vertex_buffer_id = 4, .vertex_count = 3};
	test_assert(gfx_bytebuf_append(&input, &high_draw, sizeof(high_draw)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&input, &end, sizeof(end)))) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, (f.header.byte_size = sizeof(f), gfx_bytebuf_append(&input, &f, sizeof(f)))) == GFX_OK);
	frame(&input);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(memcmp(bytes, out, window_offset + sizeof(window)) == 0);
	test_assert(map[0].input_opcode == GFX_OP_LL_DATA && map[0].input_offset == 0);
	test_assert(map[1].input_opcode == GFX_OP_LL_WINDOW_CREATE && map[1].input_offset == window_offset);
	gfx_execution_result_t failure = {.code = GFX_ERROR_BACKEND, .offset = map[0].output_offset, .opcode = GFX_OP_LL_DATA};
	gfx_compiled_execution_result_t mapped = gfx_compiled_map_result(&compiled, failure);
	test_assert(mapped.input_offset == 0 && mapped.input_opcode == GFX_OP_LL_DATA);
	bool found_in_pass = false, found_draw = false;
	for (uint32_t i = 0; i < compiled.map_count; i++) {
		if (map[i].input_offset == in_pass_offset) {
			test_assert(map[i].input_opcode == GFX_OP_LL_DATA);
			test_assert(memcmp(compiled.bytes + map[i].output_offset, bytes + in_pass_offset, sizeof(cmd_data_t) + 4) == 0);
			failure.offset = map[i].output_offset;
			mapped = gfx_compiled_map_result(&compiled, failure);
			test_assert(mapped.input_offset == in_pass_offset && mapped.input_opcode == GFX_OP_LL_DATA);
			found_in_pass = true;
		}
		if (map[i].input_opcode == GFX_OP_HL_DRAW && map[i].input_offset == in_pass_offset + sizeof(cmd_data_t) + 4) {
			gfx_cmd_header_t lowered;
			memcpy(&lowered, compiled.bytes + map[i].output_offset, sizeof(lowered));
			if (lowered.opcode == GFX_OP_LL_DRAW)
				found_draw = true;
		}
	}
	test_assert(in_pass_id != 0 && found_in_pass && found_draw);
	test_assert(gfx_validate_stream(out, compiled.size, TEST_DATA_TABLE).code == GFX_OK);
}

void GfxTier1_test_deferred_validation(void)
{
	uint8_t bytes[256];
	gfx_bytebuf_t input = {.buf = bytes, .capacity = sizeof(bytes)};
	cmd_frame_t frame_cmd = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN}, .window_id = 1};
	gfx_hl_pass_begin_t pass = {.header = {.opcode = GFX_OP_HL_PASS_BEGIN}, .color_target = 2};
	gfx_hl_draw_t draw = {.header = {.opcode = GFX_OP_HL_DRAW}, .pipeline_id = 1, .vertex_buffer_id = 2, .vertex_count = 3};
	gfx_cmd_header_t end = {.opcode = GFX_OP_LL_NOP};
	test_assert((draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&input, &draw, sizeof(draw))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ORDER);
	input.offset = 0;
	test_assert((frame_cmd.header.byte_size = sizeof(frame_cmd), gfx_bytebuf_append(&input, &frame_cmd, sizeof(frame_cmd))) == GFX_OK);
	pass.header.flags = 1;
	test_assert((pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_UNSUPPORTED_VALUE);
	input.offset = sizeof(frame_cmd);
	pass.header.flags = 0;
	pass.clear_rgba[0] = NAN;
	test_assert((pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_UNSUPPORTED_VALUE);
	input.offset = sizeof(frame_cmd);
	pass.clear_rgba[0] = 0;
	test_assert((pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass))) == GFX_OK);
	test_assert((end.byte_size = sizeof(end), gfx_bytebuf_append(&input, &end, sizeof(end))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ORDER);
	input.offset = sizeof(frame_cmd);
	pass.color_target = 0;
	test_assert((pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_HANDLE);
	input.offset = sizeof(frame_cmd);
	pass.color_target = 2;
	test_assert((pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass))) == GFX_OK);
	uint32_t draw_offset = input.offset;
	draw.vertex_count = 0;
	test_assert((draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&input, &draw, sizeof(draw))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_UNSUPPORTED_VALUE);
	input.offset = draw_offset;
	draw.vertex_count = 3;
	draw.first_vertex = (uint32_t)INT32_MAX + 1u;
	test_assert((draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&input, &draw, sizeof(draw))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_UNSUPPORTED_VALUE);
	input.offset = sizeof(frame_cmd);
	cmd_buffer_create_t resource = {.header = {.opcode = GFX_OP_LL_BUFFER_CREATE}};
	test_assert((resource.header.byte_size = sizeof(resource), gfx_bytebuf_append(&input, &resource, sizeof(resource))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ORDER);
	input.offset = sizeof(frame_cmd);
	cmd_frame_t other = {.header = {.opcode = GFX_OP_LL_FRAME_END}, .window_id = 2};
	test_assert((other.header.byte_size = sizeof(other), gfx_bytebuf_append(&input, &other, sizeof(other))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_FRAME_WINDOW_MISMATCH);
}

void GfxTier1_test_validation_errors(void)
{
	uint8_t            bytes[512];
	gfx_bytebuf_t input = {.buf = bytes, .capacity = sizeof(bytes) };
	frame(&input);
	uint32_t size = input.offset;
	test_assert(gfx_tier1_validate(NULL, 1, TEST_DATA_TABLE).code == GFX_ERROR_NULL_STREAM);
	test_assert(gfx_tier1_validate(bytes, 7, TEST_DATA_TABLE).code == GFX_ERROR_TRUNCATED_HEADER);
	test_assert(gfx_tier1_validate(bytes, size - 1, TEST_DATA_TABLE).code == GFX_ERROR_TRUNCATED_RECORD);
	gfx_cmd_header_t header;
	memcpy(&header, bytes, sizeof(header));
	header.byte_size = 0;
	memcpy(bytes, &header, sizeof(header));
	test_assert(gfx_tier1_validate(bytes, size, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_RECORD_SIZE);
	input.offset = 0;
	frame(&input);
	memcpy(&header, bytes + sizeof(cmd_frame_t), sizeof(header));
	header.opcode = GFX_OP_TIER1_MAX;
	memcpy(bytes + sizeof(cmd_frame_t), &header, sizeof(header));
	gfx_validation_result_t result = gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_OPCODE && result.offset == sizeof(cmd_frame_t) && result.opcode == GFX_OP_TIER1_MAX);
	input.offset = 0;
	cmd_frame_t         f    = { .window_id = 1 };
	gfx_hl_pass_begin_t pass = { .color_target = 1 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, (f.header.byte_size = sizeof(f), gfx_bytebuf_append(&input, &f, sizeof(f)))) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_INCOMPLETE_FRAME);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass)))) == GFX_OK);
	result = gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_INCOMPLETE_PASS && result.offset == input.offset && result.opcode == UINT16_MAX);
	header = (gfx_cmd_header_t){ GFX_OP_LL_NOP, 0, sizeof(header) };
	memcpy(bytes + input.offset, &header, sizeof(header));
	result = gfx_tier1_validate(bytes, input.offset + sizeof(header), TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.opcode == GFX_OP_LL_NOP);

	gfx_bytebuf_t low = {.buf = bytes, .capacity = sizeof(bytes) };
	cmd_buffer_create_t buffer = { .buffer_id = 1, .size_bytes = 4 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, (f.header.byte_size = sizeof(f), gfx_bytebuf_append(&low, &f, sizeof(f)))) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&low, &buffer, sizeof(buffer)))) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, (f.header.byte_size = sizeof(f), gfx_bytebuf_append(&low, &f, sizeof(f)))) == GFX_OK);
	test_assert(gfx_validate_stream(bytes, low.offset, TEST_DATA_TABLE).code == GFX_OK);
	result = gfx_tier1_validate(bytes, low.offset, TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.offset == sizeof(f) && result.opcode == GFX_OP_LL_BUFFER_CREATE);
}

void GfxTier1_test_capacity(void)
{
	uint8_t                bytes[512], out[512];
	gfx_bytebuf_t     input  = {.buf = bytes, .capacity = sizeof(bytes) };
	gfx_bytebuf_t           output = {.buf = out, .capacity = sizeof(out) };
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t  compiled;
	frame(&input);
	gfx_validation_result_t result = gfx_tier1_compile(bytes, input.offset, &output, map, 2, &compiled, TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_CAPACITY_EXCEEDED && result.opcode == GFX_OP_HL_DRAW);
	test_assert(output.offset == 0 && compiled.bytes == NULL && compiled.map_count == 0);
	output.capacity = 16;
	result                = gfx_tier1_compile(bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_CAPACITY_EXCEEDED && output.offset == 0 && compiled.bytes == NULL);
	output.capacity = sizeof(out);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(gfx_tier1_compile(NULL, 0, &output, NULL, 0, &compiled, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(compiled.size == 0 && compiled.map_count == 0);
	test_assert(gfx_tier1_compile(NULL, 1, &output, map, 16, &compiled, TEST_DATA_TABLE).code == GFX_ERROR_NULL_STREAM);
	test_assert(output.offset == 0 && compiled.bytes == NULL);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 16, NULL, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(output.offset == 0);
	test_assert(gfx_tier1_compile(bytes, input.offset, NULL, map, 16, &compiled, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(compiled.bytes == NULL && compiled.map_count == 0);
}

void GfxTier1_test_execution_mapping(void)
{
	uint8_t                bytes[512], out[512];
	gfx_bytebuf_t     input  = {.buf = bytes, .capacity = sizeof(bytes) };
	gfx_bytebuf_t           output = {.buf = out, .capacity = sizeof(out) };
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t  compiled;
	frame(&input);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_OK);
	gfx_execution_result_t execution = {.code = GFX_ERROR_UNSUPPORTED_OPCODE, .offset = map[3].output_offset, .opcode = GFX_OP_LL_BIND_VBUFFER};
	gfx_compiled_execution_result_t result = gfx_compiled_map_result(&compiled, execution);
	test_assert(result.execution.code == GFX_ERROR_UNSUPPORTED_OPCODE);
	test_assert(result.execution.opcode == GFX_OP_LL_BIND_VBUFFER && result.input_opcode == GFX_OP_HL_DRAW && result.input_offset == map[3].input_offset);
	const uint16_t failures[] = { GFX_OP_LL_BIND_PIPELINE, GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_DRAW };
	for (uint32_t i = 0; i < 3; i++) {
		execution = (gfx_execution_result_t){.code = GFX_ERROR_BACKEND, .offset = map[i + 2].output_offset, .opcode = failures[i], .message = "injected"};
		result = gfx_compiled_map_result(&compiled, execution);
		test_assert(result.execution.code == GFX_ERROR_BACKEND && result.input_opcode == GFX_OP_HL_DRAW);
		test_assert(result.execution.opcode == failures[i] && result.execution.offset == map[i + 2].output_offset);
		test_assert(result.input_offset == map[i + 2].input_offset && strcmp(result.execution.message, "injected") == 0);
	}
	execution = (gfx_execution_result_t){.code = GFX_ERROR_BACKEND, .offset = 0, .opcode = GFX_OP_LL_FRAME_BEGIN};
	result = gfx_compiled_map_result(&compiled, execution);
	test_assert(result.execution.code == GFX_ERROR_BACKEND && result.input_opcode == GFX_OP_LL_FRAME_BEGIN && result.input_offset == 0);
	execution = (gfx_execution_result_t){.code = GFX_ERROR_BACKEND, .offset = compiled.size, .opcode = UINT16_MAX};
	result = gfx_compiled_map_result(&compiled, execution);
	test_assert(result.execution.code == GFX_ERROR_BACKEND && result.input_offset == UINT32_MAX && result.input_opcode == UINT16_MAX);
	map[2].input_offset++;
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ARGUMENT);
	map[2].input_offset--;
	out[map[4].output_offset + sizeof(gfx_cmd_header_t)] ^= 1u;
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ARGUMENT);
	out[map[4].output_offset + sizeof(gfx_cmd_header_t)] ^= 1u;
	map[0].output_offset++;
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ARGUMENT);
}
