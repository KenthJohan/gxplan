#include "gfx_test_data.h"
#include <bake_test.h>
#include <gfx/gfx_tier1.h>

#include <math.h>
#include <string.h>

static void push_pass(gfx_bytebuf_t *stream, uint32_t id, uint32_t window, uint32_t order)
{
	gfx_hl_pass_define_t pass = {
		.header = {GFX_OP_HL_PASS_DEFINE, 0, sizeof(pass)},
		.pass_id = id, .window_id = window, .pass_order = order,
		.color_target = window + 10, .clear_rgba = {0, 0, 0, 1}
	};
	test_assert(gfx_bytebuf_append(stream, &pass, sizeof(pass)) == GFX_OK);
}

static void push_draw(gfx_bytebuf_t *stream, uint32_t pass, uint32_t first)
{
	gfx_hl_draw_packet_t draw = {
		.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)},
		.pass_id = pass, .pipeline_id = pass + 1,
		.vertex_buffer_id = 5, .first_vertex = first, .vertex_count = 3
	};
	test_assert(gfx_bytebuf_append(stream, &draw, sizeof(draw)) == GFX_OK);
}

static void submit(gfx_bytebuf_t *stream)
{
	gfx_cmd_header_t end = {GFX_OP_HL_FRAME_SUBMIT_ALL, 0, sizeof(end)};
	test_assert(gfx_bytebuf_append(stream, &end, sizeof(end)) == GFX_OK);
}

void GfxTier1_test_lowering(void)
{
	uint8_t in[1025], out[2049];
	gfx_bytebuf_t input = {in + 1, 0, sizeof(in) - 1};
	gfx_bytebuf_t output = {out + 1, 0, sizeof(out) - 1};
	uint32_t passes[4], draws[8];
	gfx_tier1_workspace_t work = {passes, 4, draws, 8};
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t compiled;

	push_draw(&input, 10, 1);
	push_pass(&input, 20, 2, 0);
	push_draw(&input, 20, 2);
	push_pass(&input, 10, 1, 0);
	push_draw(&input, 10, 3);
	submit(&input);
	gfx_tier1_workspace_size_t needed;
	test_assert(gfx_tier1_workspace_size(input.buf, input.offset, &needed).code == GFX_OK);
	test_assert(needed.passes == 2 && needed.draws == 3);
	test_assert(gfx_tier1_validate(input.buf, input.offset, TEST_DATA_TABLE, work).code == GFX_OK);
	test_assert(gfx_tier1_compile(input.buf, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_OK);
	const uint16_t expected[] = {
		GFX_OP_LL_FRAME_BEGIN, GFX_OP_LL_PASS_BEGIN, GFX_OP_LL_BIND_PIPELINE, GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_DRAW,
		GFX_OP_LL_BIND_PIPELINE, GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_DRAW, GFX_OP_LL_PASS_END, GFX_OP_LL_FRAME_END,
		GFX_OP_LL_FRAME_BEGIN, GFX_OP_LL_PASS_BEGIN, GFX_OP_LL_BIND_PIPELINE, GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_DRAW,
		GFX_OP_LL_PASS_END, GFX_OP_LL_FRAME_END
	};
	test_assert(compiled.map_count == sizeof(expected) / sizeof(expected[0]));
	for (uint32_t i = 0; i < compiled.map_count; i++) {
		gfx_cmd_header_t header;
		memcpy(&header, compiled.bytes + map[i].output_offset, sizeof(header));
		test_assert(header.opcode == expected[i]);
	}
	cmd_frame_t frame;
	memcpy(&frame, compiled.bytes + map[0].output_offset, sizeof(frame));
	test_assert(frame.window_id == 1);
	memcpy(&frame, compiled.bytes + map[10].output_offset, sizeof(frame));
	test_assert(frame.window_id == 2);
	cmd_draw_t draw;
	memcpy(&draw, compiled.bytes + map[4].output_offset, sizeof(draw));
	test_assert(draw.first_vertex == 1);
	memcpy(&draw, compiled.bytes + map[7].output_offset, sizeof(draw));
	test_assert(draw.first_vertex == 3);
	memcpy(&draw, compiled.bytes + map[14].output_offset, sizeof(draw));
	test_assert(draw.first_vertex == 2);
	test_assert(map[2].input_offset == 0 && map[2].input_opcode == GFX_OP_HL_DRAW_PACKET);
	test_assert(map[0].input_offset > map[2].input_offset);
	test_assert(gfx_validate_stream(input.buf, input.offset, TEST_DATA_TABLE).code == GFX_ERROR_UNSUPPORTED_OPCODE);
}

void GfxTier1_test_mixed_passes(void)
{
	uint8_t bytes[1024], out[1024];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[3], draws[2];
	gfx_tier1_workspace_t work = {passes, 3, draws, 2};
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t compiled;
	gfx_cmd_header_t nop = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	test_assert(gfx_bytebuf_append(&input, &nop, sizeof(nop)) == GFX_OK);
	push_pass(&input, 2, 1, 2);
	push_pass(&input, 1, 1, 1);
	push_draw(&input, 2, 0);
	push_draw(&input, 2, 0);
	submit(&input);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	test_assert(map[0].input_opcode == GFX_OP_LL_NOP);
	cmd_pass_begin_t pass;
	memcpy(&pass, compiled.bytes + map[2].output_offset, sizeof(pass));
	test_assert(pass.color_tex_id == 11);
	test_assert(map[2].input_offset > map[4].input_offset);
	uint32_t draw_count = 0;
	gfx_cmd_iter_t iter = gfx_cmd_iter(compiled.bytes, compiled.size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd))
		if (cmd.header.opcode == GFX_OP_LL_DRAW)
			draw_count++;
	test_assert(iter.result.code == GFX_OK && draw_count == 2);
	test_assert(gfx_validate_stream(compiled.bytes, compiled.size, TEST_DATA_TABLE).code == GFX_OK);

	input.offset = 0;
	uint32_t title_id;
	const char title[] = "window";
	test_assert(test_data_append(&input, title, sizeof(title) - 1, &title_id) == GFX_OK);
	cmd_window_create_t window = {.header = {GFX_OP_LL_WINDOW_CREATE, 0, sizeof(window)}, .window_id = 1, .swapchain_tex_id = 11, .title_data_id = title_id};
	test_assert(gfx_bytebuf_append(&input, &window, sizeof(window)) == GFX_OK);
	push_pass(&input, 1, 1, 0);
	submit(&input);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	test_assert(map[0].input_opcode == GFX_OP_LL_DATA && map[1].input_opcode == GFX_OP_LL_WINDOW_CREATE);
	test_assert(map[2].input_opcode == GFX_OP_HL_PASS_DEFINE);
	test_assert(memcmp(bytes, out, map[2].output_offset) == 0);
	input.offset = 0;
	test_assert(gfx_bytebuf_append(&input, &window, sizeof(window)) == GFX_OK);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_HANDLE);
}

void GfxTier1_test_deferred_validation(void)
{
	uint8_t bytes[512];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)};
	uint32_t passes[2], draws[2];
	gfx_tier1_workspace_t work = {passes, 2, draws, 2};
	push_draw(&input, 42, 0);
	submit(&input);
	gfx_validation_result_t r = gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work);
	test_assert(r.code == GFX_ERROR_INVALID_HANDLE && r.offset == 0 && r.opcode == GFX_OP_HL_DRAW_PACKET);
	input.offset = 0;
	push_draw(&input, 42, 0);
	push_pass(&input, 42, 1, 0);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_OK);
}

void GfxTier1_test_validation_errors(void)
{
	uint8_t bytes[512];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)};
	uint32_t passes[4], draws[4];
	gfx_tier1_workspace_t work = {passes, 4, draws, 4};
	push_pass(&input, 1, 1, 0);
	push_pass(&input, 1, 2, 0);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_HANDLE);
	input.offset = 0;
	push_pass(&input, 1, 1, 0);
	push_pass(&input, 2, 1, 0);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_HANDLE);
	input.offset = 0;
	push_pass(&input, 1, 1, 0);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_ORDER);
	submit(&input);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_ORDER);
	input.offset = 0;
	push_pass(&input, 1, 1, 0);
	gfx_cmd_header_t nop = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	test_assert(gfx_bytebuf_append(&input, &nop, sizeof(nop)) == GFX_OK);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_ORDER);
	input.offset = 0;
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_OK);
	input.offset = 0;
	gfx_cmd_header_t frame = {GFX_OP_LL_FRAME_BEGIN, 0, sizeof(cmd_frame_t)};
	cmd_frame_t low_frame = {.header = frame, .window_id = 1};
	test_assert(gfx_bytebuf_append(&input, &low_frame, sizeof(low_frame)) == GFX_OK);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_ORDER);
	input.offset = 0;
	push_pass(&input, 1, 1, 0);
	gfx_hl_pass_define_t pass;
	memcpy(&pass, bytes, sizeof(pass));
	pass.clear_rgba[0] = NAN;
	memcpy(bytes, &pass, sizeof(pass));
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_UNSUPPORTED_VALUE);
	pass.clear_rgba[0] = 0;
	pass.header.flags = 1;
	memcpy(bytes, &pass, sizeof(pass));
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_UNSUPPORTED_VALUE);
	input.offset = 0;
	push_draw(&input, 1, 0);
	gfx_hl_draw_packet_t packet;
	memcpy(&packet, bytes, sizeof(packet));
	packet.vertex_count = 0;
	memcpy(bytes, &packet, sizeof(packet));
	push_pass(&input, 1, 1, 0);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_UNSUPPORTED_VALUE);
	packet.vertex_count = 3;
	packet.first_vertex = UINT32_MAX;
	memcpy(bytes, &packet, sizeof(packet));
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_UNSUPPORTED_VALUE);
	input.offset = 0;
	push_pass(&input, 1, 1, 0);
	uint32_t id;
	test_assert(test_data_append(&input, "late", 4, &id) == GFX_OK);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_ORDER);
}

void GfxTier1_test_capacity(void)
{
	uint8_t bytes[512], out[512];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[1], draws[1];
	gfx_tier1_workspace_t work = {passes, 1, draws, 1};
	gfx_source_map_entry_t map[8];
	gfx_compiled_stream_t compiled;
	push_pass(&input, 1, 1, 0);
	push_draw(&input, 1, 0);
	submit(&input);
	gfx_tier1_workspace_t empty = {0};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, empty).code == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 1, &compiled, TEST_DATA_TABLE, work).code == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(output.offset == 0 && compiled.bytes == NULL);
	output.capacity = 1;
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 8, &compiled, TEST_DATA_TABLE, work).code == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(output.offset == 0 && compiled.bytes == NULL);
	output.capacity = sizeof(out);
	gfx_tier1_workspace_t overlapping = {passes, 1, passes, 1};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, overlapping).code == GFX_ERROR_INVALID_ARGUMENT);
	gfx_tier1_workspace_t input_overlap = {(uint32_t *)bytes, 1, draws, 1};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, input_overlap).code == GFX_ERROR_INVALID_ARGUMENT);
	union { gfx_data_entry_t entries[32]; uint8_t bytes[512]; } table_input;
	memcpy(table_input.bytes, bytes, input.offset);
	gfx_data_table_t aliased_table = {table_input.entries, 32};
	test_assert(gfx_tier1_validate(table_input.bytes, input.offset, aliased_table, work).code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(memcmp(table_input.bytes, bytes, input.offset) == 0);
	union { uint32_t aligned; uint8_t bytes[8]; } unaligned;
	gfx_tier1_workspace_t bad_alignment = {(uint32_t *)(unaligned.bytes + 1), 1, draws, 1};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, bad_alignment).code == GFX_ERROR_INVALID_ARGUMENT);
	gfx_tier1_workspace_t output_overlap = {(uint32_t *)out, 1, draws, 1};
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 8, &compiled, TEST_DATA_TABLE, output_overlap).code == GFX_ERROR_INVALID_ARGUMENT);
	gfx_bytebuf_t aliased_output = {bytes, 0, sizeof(bytes)};
	test_assert(gfx_tier1_compile(bytes, input.offset, &aliased_output, map, 8, &compiled, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_ARGUMENT);
	gfx_tier1_workspace_size_t needed;
	test_assert(gfx_tier1_workspace_size(bytes, input.offset - 1, &needed).code == GFX_ERROR_TRUNCATED_HEADER);
	input.offset = 0;
	submit(&input);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 8, &compiled, TEST_DATA_TABLE, empty).code == GFX_OK);
	test_assert(compiled.size == 0 && compiled.map_count == 0);
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_OK);
}

void GfxTier1_test_execution_mapping(void)
{
	uint8_t bytes[512], out[512];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[1], draws[1];
	gfx_tier1_workspace_t work = {passes, 1, draws, 1};
	gfx_source_map_entry_t map[8];
	gfx_compiled_stream_t compiled;
	push_draw(&input, 1, 0);
	push_pass(&input, 1, 1, 0);
	submit(&input);
	test_assert(gfx_tier1_compile(bytes, input.offset, &output, map, 8, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	gfx_execution_result_t failure = {.code = GFX_ERROR_BACKEND, .offset = map[2].output_offset, .opcode = GFX_OP_LL_BIND_PIPELINE};
	gfx_compiled_execution_result_t mapped = gfx_compiled_map_result(&compiled, failure);
	test_assert(mapped.input_offset == 0 && mapped.input_opcode == GFX_OP_HL_DRAW_PACKET);
	map[2].input_offset++;
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ARGUMENT);
	map[2].input_offset--;
	failure.offset = map[0].output_offset;
	failure.opcode = GFX_OP_LL_FRAME_BEGIN;
	mapped = gfx_compiled_map_result(&compiled, failure);
	test_assert(mapped.input_offset == sizeof(gfx_hl_draw_packet_t) && mapped.input_opcode == GFX_OP_HL_PASS_DEFINE);
	failure.offset = compiled.size;
	failure.opcode = UINT16_MAX;
	mapped = gfx_compiled_map_result(&compiled, failure);
	test_assert(mapped.input_offset == UINT32_MAX && mapped.input_opcode == UINT16_MAX);
}
