#include <bake_test.h>
#include <gfx/gfx_tier1.h>

#include <math.h>
#include <string.h>


static void frame(gfx_tier1_stream_t *stream)
{
	cmd_frame_t         f    = { .window_id = 1 };
	gfx_hl_pass_begin_t pass = { .color_target = 2, .clear_rgba = { 0.1f, 0.2f, 0.3f, 1 } };
	gfx_hl_draw_t       draw = { .pipeline_id = 3, .vertex_buffer_id = 4, .first_vertex = 5, .vertex_count = 6 };
	gfx_cmd_header_t    end  = { 0 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(stream, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(stream, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_PASS_END, gfx_tier1_stream_push(stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, gfx_tier1_stream_push(stream, &f, sizeof(f), NULL, 0)) == GFX_OK);
}

void GfxTier1_test_lowering(void)
{
	uint8_t                input_bytes[513], output_bytes[513];
	gfx_tier1_stream_t     input  = { .stream = { .bytes = { .buf = input_bytes + 1, .capacity = 512 } } };
	gfx_stream_t           output = { .bytes = { .buf = output_bytes + 1, .capacity = 512 } };
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t  compiled;
	frame(&input);
	test_assert(gfx_tier1_validate(input.stream.bytes.buf, input.stream.bytes.offset).code == GFX_OK);
	gfx_validation_result_t result = gfx_tier1_compile(input.stream.bytes.buf, input.stream.bytes.offset, &output, map, 16, &compiled);
	test_assert(result.code == GFX_OK && result.offset == input.stream.bytes.offset);
	test_assert(gfx_validate_stream(compiled.bytes, compiled.size).code == GFX_OK);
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
	test_assert(gfx_validate_stream(input.stream.bytes.buf, input.stream.bytes.offset).code == GFX_ERROR_UNSUPPORTED_OPCODE);
}

void GfxTier1_test_mixed_passes(void)
{
	uint8_t                bytes[1024], out[1024];
	gfx_tier1_stream_t     input  = { .stream = { .bytes = { .buf = bytes, .capacity = sizeof(bytes) } } };
	gfx_stream_t           output = { .bytes = { .buf = out, .capacity = sizeof(out) } };
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t  compiled;
	const char             title[] = "abc";
	cmd_window_create_t    window  = { .header = {.opcode = GFX_OP_LL_WINDOW_CREATE, .flags = 7, .byte_size = 123}, .window_id = 1, .swapchain_tex_id = 2, .title_len = 3 };
	union {
		uint64_t align;
		uint8_t bytes[sizeof(window) + 1];
	} source;
	memcpy(source.bytes + 1, &window, sizeof(window));
	test_assert(gfx_tier1_stream_push(&input, source.bytes + 1, sizeof(window), title, 3) == GFX_OK);
	test_assert(memcmp(source.bytes + 1, &window, sizeof(window)) == 0);
	gfx_cmd_header_t recorded;
	memcpy(&recorded, bytes, sizeof(recorded));
	test_assert(recorded.opcode == GFX_OP_LL_WINDOW_CREATE && recorded.flags == 7 && recorded.byte_size == sizeof(window) + 4);
	cmd_frame_t         f    = { .window_id = 1 };
	cmd_pass_begin_t    low  = { .color_tex_id = 2, .clear_flags = GFX_CLEAR_COLOR };
	gfx_hl_pass_begin_t high = { .color_target = 2, .clear_rgba = { 0, 0, 0, 1 } };
	gfx_cmd_header_t    end  = { 0 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert((low.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_tier1_stream_push(&input, &low, sizeof(low), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_NOP, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((high.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &high, sizeof(high), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_PASS_END, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, gfx_tier1_stream_push(&input, &f, sizeof(f), NULL, 0)) == GFX_OK);
	frame(&input);
	test_assert(gfx_tier1_compile(bytes, input.stream.bytes.offset, &output, map, 32, &compiled).code == GFX_OK);
	test_assert(memcmp(bytes, out, sizeof(window) + 4) == 0);
	test_assert(map[0].input_opcode == GFX_OP_LL_WINDOW_CREATE && map[0].input_offset == 0);
	test_assert(gfx_validate_stream(out, compiled.size).code == GFX_OK);
}

void GfxTier1_test_recording_errors(void)
{
	uint8_t            bytes[512];
	gfx_tier1_stream_t input = { .stream = { .bytes = { .buf = bytes, .capacity = sizeof(bytes) } } };
	gfx_hl_draw_t      draw  = { .pipeline_id = 1, .vertex_buffer_id = 2, .vertex_count = 3 };
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_ERROR_INVALID_ORDER);
	test_assert(input.stream.bytes.offset == 0);
	gfx_tier1_stream_reset(&input);
	cmd_frame_t         frame_cmd = { .window_id = 1 };
	gfx_hl_pass_begin_t pass      = { .color_target = 2 };
	gfx_cmd_header_t    end       = { 0 };
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	uint32_t before = input.stream.bytes.offset;
	test_assert((end.opcode = GFX_OP_LL_NOP, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_ERROR_INVALID_ORDER);
	test_assert(input.stream.bytes.offset == before && input.pass == GFX_TIER1_HIGH_PASS);
	gfx_tier1_stream_reset(&input);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, pass.header.flags = 1, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_ERROR_UNSUPPORTED_VALUE);
	gfx_tier1_stream_reset(&input);
	pass.header.flags = 0;
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	pass.clear_rgba[0] = NAN;
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_ERROR_UNSUPPORTED_VALUE);
	gfx_tier1_stream_reset(&input);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	pass.clear_rgba[0] = 0;
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	draw.vertex_count = 0;
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_ERROR_UNSUPPORTED_VALUE);
	gfx_tier1_stream_reset(&input);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	draw.vertex_count = 3;
	draw.first_vertex = (uint32_t)INT32_MAX + 1u;
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_ERROR_UNSUPPORTED_VALUE);
	gfx_tier1_stream_reset(&input);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	draw.first_vertex = INT32_MAX;
	draw.vertex_count = INT32_MAX;
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	gfx_tier1_stream_reset(&input);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	pass.color_target = 0;
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_ERROR_INVALID_HANDLE);
	gfx_tier1_stream_reset(&input);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	cmd_buffer_create_t buffer = { .buffer_id = 1, .size_bytes = 4 };
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_tier1_stream_push(&input, &buffer, sizeof(buffer), NULL, 0)) == GFX_ERROR_INVALID_ORDER);
	gfx_tier1_stream_reset(&input);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_OK);
	cmd_frame_t other = { .window_id = 2 };
	test_assert((other.header.opcode = GFX_OP_LL_FRAME_END, gfx_tier1_stream_push(&input, &other, sizeof(other), NULL, 0)) == GFX_ERROR_FRAME_WINDOW_MISMATCH);
	gfx_tier1_stream_reset(&input);
	input.stream.bytes.capacity = sizeof(gfx_cmd_header_t);
	test_assert((frame_cmd.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame_cmd, sizeof(frame_cmd), NULL, 0)) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(input.stream.bytes.offset == 0 && input.stream.state == GFX_STREAM_OUTSIDE_FRAME);
	test_assert((end.opcode = GFX_OP_LL_NOP, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_ERROR_CAPACITY_EXCEEDED);
}

void GfxTier1_test_validation_errors(void)
{
	uint8_t            bytes[512];
	gfx_tier1_stream_t input = { .stream = { .bytes = { .buf = bytes, .capacity = sizeof(bytes) } } };
	frame(&input);
	uint32_t size = input.stream.bytes.offset;
	test_assert(gfx_tier1_validate(NULL, 1).code == GFX_ERROR_NULL_STREAM);
	test_assert(gfx_tier1_validate(bytes, 7).code == GFX_ERROR_TRUNCATED_HEADER);
	test_assert(gfx_tier1_validate(bytes, size - 1).code == GFX_ERROR_TRUNCATED_RECORD);
	gfx_cmd_header_t header;
	memcpy(&header, bytes, sizeof(header));
	header.byte_size = 0;
	memcpy(bytes, &header, sizeof(header));
	test_assert(gfx_tier1_validate(bytes, size).code == GFX_ERROR_INVALID_RECORD_SIZE);
	gfx_tier1_stream_reset(&input);
	frame(&input);
	memcpy(&header, bytes + sizeof(cmd_frame_t), sizeof(header));
	header.opcode = GFX_OP_TIER1_MAX;
	memcpy(bytes + sizeof(cmd_frame_t), &header, sizeof(header));
	gfx_validation_result_t result = gfx_tier1_validate(bytes, input.stream.bytes.offset);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_OPCODE && result.offset == sizeof(cmd_frame_t) && result.opcode == GFX_OP_TIER1_MAX);
	gfx_tier1_stream_reset(&input);
	cmd_frame_t         f    = { .window_id = 1 };
	gfx_hl_pass_begin_t pass = { .color_target = 1 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert(gfx_tier1_validate(bytes, input.stream.bytes.offset).code == GFX_ERROR_INCOMPLETE_FRAME);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	result = gfx_tier1_validate(bytes, input.stream.bytes.offset);
	test_assert(result.code == GFX_ERROR_INCOMPLETE_PASS && result.offset == input.stream.bytes.offset && result.opcode == UINT16_MAX);
	header = (gfx_cmd_header_t){ GFX_OP_LL_NOP, 0, sizeof(header) };
	memcpy(bytes + input.stream.bytes.offset, &header, sizeof(header));
	result = gfx_tier1_validate(bytes, input.stream.bytes.offset + sizeof(header));
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.opcode == GFX_OP_LL_NOP);

	gfx_stream_t low = { .bytes = { .buf = bytes, .capacity = sizeof(bytes) } };
	cmd_buffer_create_t buffer = { .buffer_id = 1, .size_bytes = 4 };
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_stream_push(&low, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&low, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, gfx_stream_push(&low, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert(gfx_validate_stream(bytes, low.bytes.offset).code == GFX_OK);
	result = gfx_tier1_validate(bytes, low.bytes.offset);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.offset == sizeof(f) && result.opcode == GFX_OP_LL_BUFFER_CREATE);
}

void GfxTier1_test_capacity(void)
{
	uint8_t                bytes[512], out[512];
	gfx_tier1_stream_t     input  = { .stream = { .bytes = { .buf = bytes, .capacity = sizeof(bytes) } } };
	gfx_stream_t           output = { .bytes = { .buf = out, .capacity = sizeof(out) } };
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t  compiled;
	frame(&input);
	gfx_validation_result_t result = gfx_tier1_compile(bytes, input.stream.bytes.offset, &output, map, 2, &compiled);
	test_assert(result.code == GFX_ERROR_CAPACITY_EXCEEDED && result.opcode == GFX_OP_HL_DRAW);
	test_assert(output.bytes.offset == 0 && compiled.bytes == NULL && compiled.map_count == 0);
	output.bytes.capacity = 16;
	result                = gfx_tier1_compile(bytes, input.stream.bytes.offset, &output, map, 16, &compiled);
	test_assert(result.code == GFX_ERROR_CAPACITY_EXCEEDED && output.bytes.offset == 0 && compiled.bytes == NULL);
	output.bytes.capacity = sizeof(out);
	test_assert(gfx_tier1_compile(bytes, input.stream.bytes.offset, &output, map, 16, &compiled).code == GFX_OK);
	test_assert(gfx_tier1_compile(NULL, 0, &output, NULL, 0, &compiled).code == GFX_OK);
	test_assert(compiled.size == 0 && compiled.map_count == 0);
	test_assert(gfx_tier1_compile(NULL, 1, &output, map, 16, &compiled).code == GFX_ERROR_NULL_STREAM);
	test_assert(output.bytes.offset == 0 && compiled.bytes == NULL);
	test_assert(gfx_tier1_compile(bytes, input.stream.bytes.offset, &output, map, 16, &compiled).code == GFX_OK);
	test_assert(gfx_tier1_compile(bytes, input.stream.bytes.offset, &output, map, 16, NULL).code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(output.bytes.offset == 0);
	test_assert(gfx_tier1_compile(bytes, input.stream.bytes.offset, NULL, map, 16, &compiled).code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(compiled.bytes == NULL && compiled.map_count == 0);
}

void GfxTier1_test_execution_mapping(void)
{
	uint8_t                bytes[512], out[512];
	gfx_tier1_stream_t     input  = { .stream = { .bytes = { .buf = bytes, .capacity = sizeof(bytes) } } };
	gfx_stream_t           output = { .bytes = { .buf = out, .capacity = sizeof(out) } };
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t  compiled;
	frame(&input);
	test_assert(gfx_tier1_compile(bytes, input.stream.bytes.offset, &output, map, 16, &compiled).code == GFX_OK);
	test_assert(gfx_compiled_validate(&compiled).code == GFX_OK);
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
	test_assert(gfx_compiled_validate(&compiled).code == GFX_ERROR_INVALID_ARGUMENT);
	map[2].input_offset--;
	out[map[4].output_offset + sizeof(gfx_cmd_header_t)] ^= 1u;
	test_assert(gfx_compiled_validate(&compiled).code == GFX_ERROR_INVALID_ARGUMENT);
	out[map[4].output_offset + sizeof(gfx_cmd_header_t)] ^= 1u;
	map[0].output_offset++;
	test_assert(gfx_compiled_validate(&compiled).code == GFX_ERROR_INVALID_ARGUMENT);
}
