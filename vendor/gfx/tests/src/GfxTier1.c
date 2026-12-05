#include "gfx_test_data.h"
#include <bake_test.h>
#include "gfx_test_tier1.h"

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
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 4, .draws = draws, .draw_capacity = 8};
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
	test_assert(gfx_test_tier1_compile(input.buf, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_OK);
	const uint16_t expected[] = {
		GFX_OP_LL_FRAME_BEGIN, GFX_OP_LL_PASS_BEGIN, GFX_OP_LL_BIND_PIPELINE, GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_DRAW,
		GFX_OP_LL_DRAW, GFX_OP_LL_PASS_END, GFX_OP_LL_FRAME_END,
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
	memcpy(&frame, compiled.bytes + map[8].output_offset, sizeof(frame));
	test_assert(frame.window_id == 2);
	cmd_draw_t draw;
	memcpy(&draw, compiled.bytes + map[4].output_offset, sizeof(draw));
	test_assert(draw.first_vertex == 1);
	memcpy(&draw, compiled.bytes + map[5].output_offset, sizeof(draw));
	test_assert(draw.first_vertex == 3);
	memcpy(&draw, compiled.bytes + map[12].output_offset, sizeof(draw));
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
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 3, .draws = draws, .draw_capacity = 2};
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t compiled;
	gfx_cmd_header_t nop = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	test_assert(gfx_bytebuf_append(&input, &nop, sizeof(nop)) == GFX_OK);
	push_pass(&input, 2, 1, 2);
	push_pass(&input, 1, 1, 1);
	push_draw(&input, 2, 0);
	push_draw(&input, 2, 0);
	submit(&input);
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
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
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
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
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 2, .draws = draws, .draw_capacity = 2};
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
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 4, .draws = draws, .draw_capacity = 4};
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
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_OK);
}

void GfxTier1_test_transient(void)
{
	uint8_t bytes[1024], out[2048];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[1], draws[4];
	gfx_tier1_workspace_t work = {
		.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 4
	};
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t compiled;
	uint32_t a[] = {1, 2, 3, 4}, b[] = {5, 6, 7};
	push_pass(&input, 1, 1, 0);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = sizeof(a), .bytes = a}) == GFX_OK);
	gfx_hl_draw_packet_t packet = {
		.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(packet)}, .pass_id = 1,
		.pipeline_id = 2, .vertex_data_id = 1,
		.first_vertex = 1, .vertex_count = 3
	};
	uint32_t first = input.offset;
	test_assert(gfx_cmd_push(&input, &packet) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 2, .size = sizeof(b), .bytes = b}) == GFX_OK);
	packet.vertex_data_id = 2;
	packet.first_vertex = 0;
	test_assert(gfx_cmd_push(&input, &packet) == GFX_OK);
	packet.vertex_data_id = 1;
	packet.first_vertex = 1;
	test_assert(gfx_cmd_push(&input, &packet) == GFX_OK);
	packet.vertex_data_id = 0;
	packet.vertex_buffer_id = 5;
	packet.first_vertex = 0;
	test_assert(gfx_cmd_push(&input, &packet) == GFX_OK);
	submit(&input);
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	uint32_t data_definitions = 0, uploads = 0, creates = 0, destroys = 0, draws_seen = 0, pipeline_binds = 0, buffer_binds = 0;
	gfx_cmd_iter_t iter = gfx_cmd_iter(compiled.bytes, compiled.size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_LL_BUFFER_CREATE) {
			cmd_buffer_create_t create;
			memcpy(&create, cmd.bytes, sizeof(create));
			test_assert(create.buffer_id == 2047 && create.size_bytes == 2 * sizeof(a) + sizeof(b));
			creates++;
		} else if (cmd.header.opcode == GFX_OP_LL_DATA) {
			cmd_data_t data;
			memcpy(&data, cmd.bytes, sizeof(data));
			test_assert((data.id == 1 && data.bytes == a && data.size == sizeof(a)) ||
			            (data.id == 2 && data.bytes == b && data.size == sizeof(b)));
			data_definitions++;
		} else if (cmd.header.opcode == GFX_OP_LL_BUFFER_UPLOAD) {
			cmd_buffer_upload_t upload;
			memcpy(&upload, cmd.bytes, sizeof(upload));
			test_assert(upload.buffer_id == 2047);
			test_assert(upload.data_id == (uploads == 1 ? 2 : 1));
			test_assert(upload.dst_offset == (uploads == 0 ? 0 : uploads == 1 ? sizeof(a) : sizeof(a) + sizeof(b)));
			test_assert(upload.size_bytes == (uploads == 1 ? sizeof(b) : sizeof(a)));
			uploads++;
		} else if (cmd.header.opcode == GFX_OP_LL_BIND_PIPELINE) {
			pipeline_binds++;
		} else if (cmd.header.opcode == GFX_OP_LL_BIND_VBUFFER) {
			cmd_bind_vbuffer_t bind;
			memcpy(&bind, cmd.bytes, sizeof(bind));
			test_assert(bind.buffer_id == (buffer_binds == 3 ? 5 : 2047));
			test_assert(bind.offset_bytes == (buffer_binds == 1 ? sizeof(a) : buffer_binds == 2 ? sizeof(a) + sizeof(b) : 0));
			test_assert(bind.expected_stride == 0);
			buffer_binds++;
		} else if (cmd.header.opcode == GFX_OP_LL_DRAW) {
			cmd_draw_t draw;
			memcpy(&draw, cmd.bytes, sizeof(draw));
			test_assert(draw.first_vertex == (draws_seen == 0 || draws_seen == 2 ? 1 : 0));
			test_assert(draw.vertex_count == 3);
			draws_seen++;
		} else if (cmd.header.opcode == GFX_OP_LL_BUFFER_DESTROY) destroys++;
	}
	test_assert(iter.result.code == GFX_OK);
	test_assert(data_definitions == 2 && creates == 1 && uploads == 3 && destroys == 0 && draws_seen == 4 && pipeline_binds == 1 && buffer_binds == 4);
	test_assert(map[2].input_offset == first && map[2].input_opcode == GFX_OP_HL_DRAW_PACKET);
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_OK);
}

void GfxTier1_test_transient_errors(void)
{
	uint8_t bytes[1024], out[1024];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[1], draws[1], data[4] = {0};
	gfx_tier1_workspace_t work = {
		.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 1
	};
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t compiled;
	gfx_hl_draw_packet_t draw = {
		.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)}, .pass_id = 1, .pipeline_id = 1,
		.vertex_data_id = 1, .vertex_count = 3
	};
	push_pass(&input, 1, 1, 0);
	uint32_t draw_offset = input.offset;
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = sizeof(data), .bytes = data}) == GFX_OK);
	submit(&input);
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_HANDLE);
	input.offset = 0;
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = sizeof(data), .bytes = data}) == GFX_OK);
	push_pass(&input, 1, 1, 0);
	draw_offset = input.offset;
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	submit(&input);
	draw.vertex_buffer_id = 2;
	memcpy(bytes + draw_offset, &draw, sizeof(draw));
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_HANDLE);
	draw.vertex_buffer_id = 0;
	memcpy(bytes + draw_offset, &draw, sizeof(draw));
	draw.vertex_buffer_id = 2047;
	draw.vertex_data_id = 0;
	memcpy(bytes + draw_offset, &draw, sizeof(draw));
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_HANDLE);
	draw.vertex_buffer_id = 0;
	draw.vertex_data_id = 1;
	draw.depth = NAN;
	memcpy(bytes + draw_offset, &draw, sizeof(draw));
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_UNSUPPORTED_VALUE);
	draw.depth = 0;
	draw.layer = 99;
	memcpy(bytes + draw_offset, &draw, sizeof(draw));
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work).code == GFX_ERROR_UNSUPPORTED_VALUE);
	draw.layer = GFX_DRAW_ORDERED;
	memcpy(bytes + draw_offset, &draw, sizeof(draw));
	output.capacity = 32;
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE, work).code == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(output.offset == 0 && compiled.bytes == NULL);
	input.offset = 0;
	cmd_buffer_create_t collision = {
		.header = {GFX_OP_LL_BUFFER_CREATE, 0, sizeof(collision)}, .buffer_id = 2047,
		.size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX
	};
	test_assert(gfx_cmd_push(&input, &collision) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = sizeof(data), .bytes = data}) == GFX_OK);
	push_pass(&input, 1, 1, 0);
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	submit(&input);
	gfx_validation_result_t invalid = gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, work);
	test_assert(invalid.code == GFX_ERROR_INVALID_HANDLE && invalid.offset == 0 && invalid.opcode == GFX_OP_LL_BUFFER_CREATE);
}

void GfxTier1_test_layer_sorting(void)
{
	uint8_t bytes[2048], out[2048];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[1], draws[8];
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 8};
	gfx_source_map_entry_t map[48];
	gfx_compiled_stream_t compiled;
	push_pass(&input, 1, 1, 0);
	gfx_hl_draw_packet_t draw = {
		.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)}, .pass_id = 1,
		.pipeline_id = 2, .vertex_buffer_id = 5, .vertex_count = 3, .layer = GFX_DRAW_OPAQUE
	};
	const uint32_t pipeline[] = {2, 1, 1, 2, 1, 1, 1};
	const uint32_t layer[] = {GFX_DRAW_OPAQUE, GFX_DRAW_OPAQUE, GFX_DRAW_OPAQUE, GFX_DRAW_ORDERED, GFX_DRAW_TRANSPARENT, GFX_DRAW_TRANSPARENT, GFX_DRAW_TRANSPARENT};
	const float depth[] = {0, 0, 0, 0, 1, 3, 3};
	for (uint32_t i = 0; i < 7; i++) {
		draw.pipeline_id = pipeline[i];
		draw.layer = layer[i];
		draw.depth = depth[i];
		draw.first_vertex = i;
		test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	}
	submit(&input);
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 48, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	const uint32_t expected[] = {1, 2, 0, 3, 5, 6, 4};
	uint32_t count = 0;
	gfx_cmd_iter_t iter = gfx_cmd_iter(compiled.bytes, compiled.size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_LL_DRAW) {
			cmd_draw_t result;
			memcpy(&result, cmd.bytes, sizeof(result));
			test_assert(count < 7 && result.first_vertex == expected[count]);
			count++;
		}
	}
	test_assert(count == 7 && iter.result.code == GFX_OK);

	input.offset = 0;
	uint32_t vertices[] = {1, 2, 3};
	push_pass(&input, 1, 1, 0);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = sizeof(vertices), .bytes = vertices}) == GFX_OK);
	draw.vertex_buffer_id = 0;
	draw.vertex_data_id = 1;
	draw.layer = GFX_DRAW_OPAQUE;
	draw.depth = 0;
	draw.first_vertex = 0;
	draw.pipeline_id = 2;
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 2, .size = sizeof(vertices), .bytes = vertices}) == GFX_OK);
	draw.vertex_data_id = 2;
	draw.pipeline_id = 1;
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	submit(&input);
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 48, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	iter = gfx_cmd_iter(compiled.bytes, compiled.size);
	count = 0;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_LL_BIND_VBUFFER) {
			cmd_bind_vbuffer_t bind;
			memcpy(&bind, cmd.bytes, sizeof(bind));
			test_assert(count < 2 && bind.offset_bytes == (count == 0 ? sizeof(vertices) : 0));
			count++;
		}
	}
	test_assert(count == 2 && iter.result.code == GFX_OK);
}

void GfxTier1_test_capacity(void)
{
	uint8_t bytes[512], out[512];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[1], draws[1];
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 1};
	gfx_source_map_entry_t map[8];
	gfx_compiled_stream_t compiled;
	push_pass(&input, 1, 1, 0);
	push_draw(&input, 1, 0);
	submit(&input);
	gfx_tier1_workspace_t empty = {0};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, empty).code == GFX_ERROR_CAPACITY_EXCEEDED);
	output.capacity = 1;
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 8, &compiled, TEST_DATA_TABLE, work).code == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(output.offset == 0 && compiled.bytes == NULL);
	output.capacity = sizeof(out);
	gfx_tier1_workspace_t overlapping = {.passes = passes, .pass_capacity = 1, .draws = passes, .draw_capacity = 1};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, overlapping).code == GFX_ERROR_INVALID_ARGUMENT);
	gfx_tier1_workspace_t input_overlap = {.passes = (uint32_t *)bytes, .pass_capacity = 1, .draws = draws, .draw_capacity = 1};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, input_overlap).code == GFX_ERROR_INVALID_ARGUMENT);
	union { gfx_data_entry_t entries[32]; uint8_t bytes[512]; } table_input;
	memcpy(table_input.bytes, bytes, input.offset);
	gfx_data_table_t aliased_table = {table_input.entries, 32};
	test_assert(gfx_tier1_validate(table_input.bytes, input.offset, aliased_table, work).code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(memcmp(table_input.bytes, bytes, input.offset) == 0);
	union { uint32_t aligned; uint8_t bytes[8]; } unaligned;
	gfx_tier1_workspace_t bad_alignment = {.passes = (uint32_t *)(unaligned.bytes + 1), .pass_capacity = 1, .draws = draws, .draw_capacity = 1};
	test_assert(gfx_tier1_validate(bytes, input.offset, TEST_DATA_TABLE, bad_alignment).code == GFX_ERROR_INVALID_ARGUMENT);
	gfx_bytebuf_t aliased_output = {bytes, 0, sizeof(bytes)};
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &aliased_output, map, 8, &compiled, TEST_DATA_TABLE, work).code == GFX_ERROR_INVALID_ARGUMENT);
	gfx_tier1_workspace_size_t needed;
	test_assert(gfx_tier1_workspace_size(bytes, input.offset - 1, &needed).code == GFX_ERROR_TRUNCATED_HEADER);
	input.offset = 0;
	submit(&input);
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 8, &compiled, TEST_DATA_TABLE, empty).code == GFX_OK);
	test_assert(compiled.size == 0 && compiled.map_count == 0);
	test_assert(gfx_compiled_validate(&compiled, TEST_DATA_TABLE).code == GFX_OK);
}

void GfxTier1_test_execution_mapping(void)
{
	uint8_t bytes[512], out[512];
	gfx_bytebuf_t input = {bytes, 0, sizeof(bytes)}, output = {out, 0, sizeof(out)};
	uint32_t passes[1], draws[1];
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 1};
	gfx_source_map_entry_t map[8];
	gfx_compiled_stream_t compiled;
	push_draw(&input, 1, 0);
	push_pass(&input, 1, 1, 0);
	submit(&input);
	test_assert(gfx_test_tier1_compile(bytes, input.offset, &output, map, 8, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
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

void GfxTier1_test_stateful_lifecycle(void)
{
	uint8_t input_bytes[1024], output_bytes[1024], output_two[1024], output_three[1024];
	gfx_bytebuf_t input = {.buf = input_bytes, .capacity = sizeof(input_bytes)};
	gfx_bytebuf_t output = {.buf = output_bytes, .capacity = sizeof(output_bytes)};
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t compiled;
	gfx_tier1_pipeline_state_t pipelines[16], staging[16];
	gfx_layout_id_t layouts[16];
	gfx_tier1_compiler_t compiler;
	gfx_data_entry_t entries[16] = {0};
	gfx_data_table_t table = {entries, 16};
	uint32_t passes[2], draws[2];
	gfx_tier1_workspace_t workspace = {.passes = passes, .pass_capacity = 2, .draws = draws, .draw_capacity = 2};
	gfx_validation_result_t (*compile_fn)(
		const void *, uint32_t, gfx_bytebuf_t *, gfx_source_map_entry_t *, uint32_t,
		gfx_compiled_stream_t *, gfx_data_table_t, gfx_tier1_workspace_t, gfx_tier1_compiler_t *) = gfx_test_stateful_compile;
	gfx_validation_result_t result;
	gfx_vertex_attr_t attr = {.location = 0, .format = GFX_ATTR_FLOAT, .offset = 0};
	const uint32_t vertices[] = {1, 2, 3, 4};

	gfx_tier1_pipeline_state_t overlap_storage[8];
	for (uint32_t i = 0; i < 8; i++)
		overlap_storage[i] = (gfx_tier1_pipeline_state_t){.alive = true, .vertex_stride = 12};
	test_assert(gfx_tier1_compiler_init(
		&compiler, overlap_storage, overlap_storage + 1, 4, layouts, 4, 15, 41, 1) == GFX_ERROR_INVALID_ARGUMENT);
	for (uint32_t i = 0; i < 8; i++)
		test_assert(overlap_storage[i].alive && overlap_storage[i].vertex_stride == 12);

	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 16, layouts, 16, 15, 41, 1) == GFX_OK);
	uint8_t preserved[8];
	memset(output.buf, 0x5a, sizeof(output_bytes));
	memcpy(preserved, output.buf, sizeof(preserved));
	output.offset = 12;
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){
		.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)},
		.id = 1, .size = sizeof(preserved), .bytes = output.buf
	}) == GFX_OK);
	compiled = (gfx_compiled_stream_t){.sequence = 44};
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(output.offset == 12 && compiled.sequence == 44);
	test_assert(memcmp(output.buf, preserved, sizeof(preserved)) == 0);

	input.offset = 0;
	output.offset = 0;
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){
		.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)},
		.id = 1, .size = sizeof(attr), .bytes = &attr
	}) == GFX_OK);
	gfx_hl_typed_pipeline_create_t pipeline = {
		.header = {.opcode = GFX_OP_HL_TYPED_PIPELINE_CREATE, .byte_size = sizeof(pipeline)},
		.pipeline_id = 2, .vs_id = 3, .fs_id = 4, .target_window_id = 1,
		.vertex_stride = 4, .attr_count = 1, .topology = GFX_TOPOLOGY_TRIANGLES,
		.cull_mode = GFX_CULL_NONE, .depth_test = GFX_DEPTH_OFF,
		.blend_mode = GFX_BLEND_OPAQUE, .attrs_data_id = 1, .layout_id = 99
	};
	test_assert(gfx_cmd_push(&input, &pipeline) == GFX_OK);
	push_pass(&input, 1, 1, 0);
	gfx_hl_typed_data_t data = {
		.header = {.opcode = GFX_OP_HL_TYPED_DATA, .byte_size = sizeof(data)},
		.id = 2, .size = sizeof(vertices), .bytes = vertices, .layout_id = 100
	};
	test_assert(gfx_cmd_push(&input, &data) == GFX_OK);
	gfx_hl_draw_packet_t draw = {
		.header = {.opcode = GFX_OP_HL_DRAW_PACKET, .byte_size = sizeof(draw)},
		.pass_id = 1, .pipeline_id = 2, .vertex_data_id = 2, .vertex_count = 3
	};
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	submit(&input);

	compiled = (gfx_compiled_stream_t){.sequence = 44};
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.opcode == GFX_OP_HL_DRAW_PACKET);
	test_assert(output.offset == 0 && compiled.bytes == NULL && compiled.sequence == 0);
	test_assert(!pipelines[2].alive && compiler.next_sequence == 1 && compiler.pending_submissions == 0);

	data.layout_id = 99;
	memcpy(input.buf + sizeof(cmd_data_t) + sizeof(pipeline) + sizeof(gfx_hl_pass_define_t), &data, sizeof(data));
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_OK && compiled.sequence == 1);
	test_assert(pipelines[2].alive && pipelines[2].vertex_stride == 4 && pipelines[2].layout_id == 99);
	test_assert(compiler.next_sequence == 2 && compiler.pending_submissions == 1);
	gfx_cmd_iter_t iter = gfx_cmd_iter(compiled.bytes, compiled.size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd))
		test_assert(cmd.header.opcode < GFX_OP_TIER1_MIN);
	test_assert(iter.result.code == GFX_OK);

	output = (gfx_bytebuf_t){.buf = output_two, .capacity = sizeof(output_two)};
	input.offset = 0;
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){
		.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)},
		.id = 1, .size = sizeof(attr), .bytes = &attr
	}) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_pipeline_destroy_t){
		.header = {.opcode = GFX_OP_LL_PIPELINE_DESTROY, .byte_size = sizeof(cmd_pipeline_destroy_t)},
		.pipeline_id = 2
	}) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &pipeline) == GFX_OK);
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_OK && compiled.sequence == 2);
	test_assert(pipelines[2].alive && pipelines[2].vertex_stride == 4 && pipelines[2].layout_id == 99);
	test_assert(compiler.next_sequence == 3 && compiler.pending_submissions == 2);

	output = (gfx_bytebuf_t){.buf = output_three, .capacity = sizeof(output_three)};
	input.offset = 0;
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){
		.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)},
		.id = 1, .size = sizeof(attr), .bytes = &attr
	}) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_pipeline_destroy_t){
		.header = {.opcode = GFX_OP_LL_PIPELINE_DESTROY, .byte_size = sizeof(cmd_pipeline_destroy_t)},
		.pipeline_id = 2
	}) == GFX_OK);
	pipeline.layout_id = 99;
	test_assert(gfx_cmd_push(&input, &pipeline) == GFX_OK);
	output.capacity = 1;
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_ERROR_CAPACITY_EXCEEDED && output.offset == 0 && compiled.bytes == NULL);
	test_assert(pipelines[2].alive && pipelines[2].layout_id == 99);
	test_assert(compiler.next_sequence == 3 && compiler.pending_submissions == 2);
	output.capacity = sizeof(output_bytes);

	input.offset = 0;
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){
		.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)},
		.id = 1, .size = sizeof(attr), .bytes = &attr
	}) == GFX_OK);
	push_pass(&input, 1, 1, 0);
	pipeline.pipeline_id = 3;
	test_assert(gfx_cmd_push(&input, &pipeline) == GFX_OK);
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.opcode == GFX_OP_HL_TYPED_PIPELINE_CREATE);
	test_assert(!pipelines[3].alive && compiler.next_sequence == 3 && compiler.pending_submissions == 2);

	input.offset = 0;
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){
		.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)},
		.id = 1, .size = sizeof(attr), .bytes = &attr
	}) == GFX_OK);
	pipeline.pipeline_id = 2;
	pipeline.layout_id = 99;
	test_assert(gfx_cmd_push(&input, &pipeline) == GFX_OK);
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_HL_TYPED_PIPELINE_CREATE);
	test_assert(pipelines[2].alive && compiler.next_sequence == 3 && compiler.pending_submissions == 2);

	input.offset = 0;
	submit(&input);
	compiler.next_sequence = UINT64_MAX;
	output.offset = 8;
	compiled = (gfx_compiled_stream_t){.sequence = 45};
	result = compile_fn(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	test_assert(result.code == GFX_ERROR_SIZE_OVERFLOW);
	test_assert(output.offset == 0 && compiled.sequence == 0);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
}

void GfxTier1_test_compile_api(void)
{
	uint8_t input_bytes[64], first_bytes[128], second_bytes[128], third_bytes[128];
	gfx_bytebuf_t input = {input_bytes, 0, sizeof(input_bytes)};
	gfx_bytebuf_t first_output = {first_bytes, 0, sizeof(first_bytes)};
	gfx_bytebuf_t second_output = {second_bytes, 0, sizeof(second_bytes)};
	gfx_bytebuf_t third_output = {third_bytes, 0, sizeof(third_bytes)};
	gfx_tier1_pipeline_state_t pipelines[8], staging[8];
	gfx_layout_id_t layouts[8];
	gfx_tier1_compiler_t compiler;
	gfx_compiled_stream_t first, second;
	union {
		gfx_compiled_stream_t descriptor;
		uint32_t value;
	} payload = {.value = 0x12345678};
	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 8, layouts, 8, 7, 81, 1) == GFX_OK);
	cmd_data_t data = {
		.header = {GFX_OP_LL_DATA, 0, sizeof(data)}, .id = 1,
		.size = sizeof(payload.value), .bytes = &payload.value
	};
	test_assert(gfx_cmd_push(&input, &data) == GFX_OK);
	test_assert(gfx_tier1_compile(&compiler, &input, &first_output) == GFX_OK);
	test_assert(gfx_tier1_compiler_get_compiled(&compiler, &first_output, &first) == GFX_OK);
	test_assert(first.sequence == 1 && first.map_count == 1 && first.map[0].input_opcode == GFX_OP_LL_DATA);
	input.offset = 0;
	gfx_cmd_header_t nop = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	test_assert(gfx_cmd_push(&input, &nop) == GFX_OK);
	test_assert(gfx_tier1_compile(&compiler, &input, &second_output) == GFX_OK);
	test_assert(gfx_tier1_compiler_get_compiled(&compiler, &second_output, &second) == GFX_OK);
	test_assert(second.sequence == 2 && second.map_count == 1 && first.map != second.map);
	test_assert(gfx_tier1_compiler_get_compiled(&compiler, &second_output, &payload.descriptor) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(payload.value == 0x12345678);
	test_assert(first.map[0].input_opcode == GFX_OP_LL_DATA);
	test_assert(gfx_compiled_validate(&first, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(gfx_compiled_validate(&second, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(gfx_tier1_compile(&compiler, &input, &first_output) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(first_output.offset == first.size && compiler.pending_submissions == 2);
	gfx_bytebuf_t aliased_payload = {(uint8_t *)&payload.value, 0, sizeof(payload.value)};
	test_assert(gfx_tier1_compile(&compiler, &input, &aliased_payload) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(payload.value == 0x12345678 && compiler.pending_submissions == 2);
	input.offset = 1;
	test_assert(gfx_tier1_compile(&compiler, &input, &third_output) == GFX_ERROR_TRUNCATED_HEADER);
	test_assert(compiler.last_result.code == GFX_ERROR_TRUNCATED_HEADER && third_output.offset == 0);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
}
