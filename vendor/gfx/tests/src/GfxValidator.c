#include <bake_test.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <gfx/gfx_stream.h>
void GfxValidator_test_iterator(void)
{
	union {
		uint64_t align;
		uint8_t  bytes[128];
	} storage                      = {0};
	gfx_bytebuf_t           stream  = {.buf = storage.bytes + 1, .capacity = sizeof(storage.bytes) - 1};
	gfx_cmd_header_t       nop     = {0};
	cmd_window_destroy_t   destroy = {.window_id = 1};

	test_assert((nop.opcode = GFX_OP_LL_NOP, gfx_cmd_append(&stream, &nop, sizeof(nop), NULL, 0)) == GFX_OK);
	test_assert((destroy.header.opcode = GFX_OP_LL_WINDOW_DESTROY, gfx_cmd_append(&stream, &destroy, sizeof(destroy), NULL, 0)) == GFX_OK);
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream.buf, stream.offset);
	gfx_cmd_view_t cmd;
	test_assert(gfx_cmd_next(&iter, &cmd) && cmd.offset == 0 && cmd.header.opcode == GFX_OP_LL_NOP);
	test_assert(cmd.bytes == stream.buf && cmd.header.byte_size == sizeof(nop));
	test_assert(gfx_cmd_next(&iter, &cmd) && cmd.offset == sizeof(nop) && cmd.header.opcode == GFX_OP_LL_WINDOW_DESTROY);
	test_assert(!gfx_cmd_next(&iter, &cmd) && iter.result.code == GFX_OK && iter.result.offset == stream.offset);
	iter = gfx_cmd_iter(stream.buf, stream.offset - 1);
	test_assert(gfx_cmd_next(&iter, &cmd));
	test_assert(!gfx_cmd_next(&iter, &cmd) && iter.result.code == GFX_ERROR_TRUNCATED_RECORD);
	test_assert(iter.result.offset == sizeof(nop) && iter.result.opcode == GFX_OP_LL_WINDOW_DESTROY);
	test_assert(!gfx_cmd_next(&iter, &cmd) && iter.result.code == GFX_ERROR_TRUNCATED_RECORD);
	iter = gfx_cmd_iter(stream.buf, 1);
	test_assert(!gfx_cmd_next(&iter, &cmd) && iter.result.code == GFX_ERROR_TRUNCATED_HEADER);
	iter = gfx_cmd_iter(NULL, 1);
	test_assert(!gfx_cmd_next(&iter, &cmd) && iter.result.code == GFX_ERROR_NULL_STREAM);
	iter = gfx_cmd_iter(NULL, 0);
	test_assert(!gfx_cmd_next(&iter, &cmd) && iter.result.code == GFX_OK);
	nop.byte_size = 0;
	memcpy(stream.buf, &nop, sizeof(nop));
	iter = gfx_cmd_iter(stream.buf, sizeof(nop));
	test_assert(!gfx_cmd_next(&iter, &cmd) && iter.result.code == GFX_ERROR_INVALID_RECORD_SIZE);
}

static void expect(const void *stream, uint32_t size, gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	gfx_validation_result_t result = gfx_validate_stream(stream, size);
	if (result.code != code || result.offset != offset || result.opcode != opcode) {
		fprintf(stderr, "expected %d/%u/%u, got %d/%u/%u\n", code, offset, opcode, result.code, result.offset, result.opcode);
	}
	test_assert(result.code == code);
	test_assert(result.offset == offset);
	test_assert(result.opcode == opcode);
}

void GfxValidator_test_tier1_preflight(void)
{
	uint8_t                        bytes[2 * sizeof(gfx_cmd_header_t) + 1] = {0};
	gfx_cmd_header_t               nop                                     = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	gfx_cmd_header_t               high                                    = {0, 0, sizeof(high)};

	for (uint16_t opcode = GFX_OP_TIER1_MIN; opcode <= GFX_OP_TIER1_MAX; opcode++) {
		for (unsigned prefix = 0; prefix <= 1; prefix++) {
			uint8_t *stream = bytes + 1;
			uint32_t offset = prefix * sizeof(nop);
			high.opcode     = opcode;
			if (prefix) {
				memcpy(stream, &nop, sizeof(nop));
			}
			memcpy(stream + offset, &high, sizeof(high));
			expect(stream, offset + sizeof(high), GFX_ERROR_UNSUPPORTED_OPCODE, offset, opcode);
		}
	}

	high.byte_size = 0;
	memcpy(bytes, &high, sizeof(high));
	expect(bytes, sizeof(high), GFX_ERROR_INVALID_RECORD_SIZE, 0, high.opcode);
	high.byte_size = sizeof(high) + 4;
	memcpy(bytes, &high, sizeof(high));
	expect(bytes, sizeof(high), GFX_ERROR_TRUNCATED_RECORD, 0, high.opcode);

	gfx_bytebuf_t stream = {.buf = bytes, .capacity = sizeof(bytes)};
	test_assert((high.opcode = GFX_OP_TIER1_MIN, gfx_cmd_append(&stream, &high, sizeof(high), NULL, 0)) == GFX_OK);
	expect(bytes, stream.offset, GFX_ERROR_UNSUPPORTED_OPCODE, 0, high.opcode);
}

void GfxValidator_test_boundaries(void)
{
	uint8_t          bytes[64] = {0};
	gfx_cmd_header_t header    = {GFX_OP_LL_NOP, 0, sizeof(header)};

	expect(NULL, 0, GFX_OK, 0, UINT16_MAX);
	expect(NULL, 1, GFX_ERROR_NULL_STREAM, 0, UINT16_MAX);
	expect(bytes, 7, GFX_ERROR_TRUNCATED_HEADER, 0, UINT16_MAX);

	header.byte_size = 0;
	memcpy(bytes, &header, sizeof(header));
	expect(bytes, 8, GFX_ERROR_INVALID_RECORD_SIZE, 0, GFX_OP_LL_NOP);
	header.byte_size = 9;
	memcpy(bytes, &header, sizeof(header));
	expect(bytes, 12, GFX_ERROR_INVALID_RECORD_SIZE, 0, GFX_OP_LL_NOP);
	header.byte_size = UINT32_MAX - 3u;
	memcpy(bytes, &header, sizeof(header));
	expect(bytes, 8, GFX_ERROR_TRUNCATED_RECORD, 0, GFX_OP_LL_NOP);
	header.opcode    = 0xfffe;
	header.byte_size = 8;
	memcpy(bytes, &header, sizeof(header));
	expect(bytes, 8, GFX_ERROR_UNKNOWN_OPCODE, 0, 0xfffe);
	const uint16_t unknown[] = {0x3f, 0x40, 0x7f, 0x100};
	for (size_t i = 0; i < sizeof(unknown) / sizeof(unknown[0]); i++) {
		header.opcode = unknown[i];
		memcpy(bytes, &header, sizeof(header));
		expect(bytes, 8, GFX_ERROR_UNKNOWN_OPCODE, 0, unknown[i]);
	}
	header.opcode = GFX_OP_LL_DRAW;
	memcpy(bytes, &header, sizeof(header));
	expect(bytes, 8, GFX_ERROR_INVALID_RECORD_SIZE, 0, GFX_OP_LL_DRAW);
	header.opcode    = GFX_OP_LL_NOP;
	header.byte_size = 12;
	memcpy(bytes, &header, sizeof(header));
	expect(bytes, 12, GFX_ERROR_INVALID_PAYLOAD_SIZE, 0, GFX_OP_LL_NOP);

	header.byte_size = 8;
	memcpy(bytes + 1, &header, sizeof(header));
	expect(bytes + 1, 8, GFX_OK, 8, UINT16_MAX);
	expect(bytes + 1, 9, GFX_ERROR_TRUNCATED_HEADER, 8, UINT16_MAX);
}

void GfxValidator_test_bytebuf_append(void)
{
	uint8_t            bytes[8] = {0};
	uint8_t            before[sizeof(bytes)];
	const uint8_t      a[]        = {1, 2, 3};
	const uint8_t      b[]        = {4, 5};
	gfx_bytebuf_t      buffer     = {bytes, 0, sizeof(bytes)};
	gfx_bytebuf_t      empty      = {0};
	gfx_bytebuf_span_t spans[]    = {{a, sizeof(a)}, {NULL, 0}, {b, sizeof(b)}};
	gfx_bytebuf_span_t overflow[] = {{a, UINT32_MAX}, {b, 1}};

	test_assert(gfx_bytebuf_append(NULL, a, sizeof(a)) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_bytebuf_appendv(&empty, NULL, 0) == GFX_OK);
	test_assert(gfx_bytebuf_append(&empty, NULL, 0) == GFX_OK);
	test_assert(gfx_bytebuf_append(&empty, a, 1) == GFX_ERROR_CAPACITY_EXCEEDED);
	empty.capacity = 1;
	test_assert(gfx_bytebuf_append(&empty, a, 1) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_bytebuf_append(&buffer, NULL, 0) == GFX_OK);
	test_assert(gfx_bytebuf_append(&buffer, a, sizeof(a)) == GFX_OK);
	test_assert(buffer.offset == sizeof(a) && memcmp(bytes, a, sizeof(a)) == 0);
	test_assert(gfx_bytebuf_appendv(&buffer, spans, 3) == GFX_OK);
	test_assert(buffer.offset == sizeof(bytes));
	test_assert(memcmp(bytes + 3, a, sizeof(a)) == 0);
	test_assert(memcmp(bytes + 6, b, sizeof(b)) == 0);

	memcpy(before, bytes, sizeof(bytes));
	test_assert(gfx_bytebuf_append(&buffer, b, sizeof(b)) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(gfx_bytebuf_append(&buffer, NULL, 1) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_bytebuf_appendv(&buffer, NULL, 1) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_bytebuf_appendv(&buffer, overflow, 2) == GFX_ERROR_SIZE_OVERFLOW);
	test_assert(buffer.offset == sizeof(bytes) && memcmp(bytes, before, sizeof(bytes)) == 0);

	buffer.offset = 0;
	spans[1].size = 1;
	test_assert(gfx_bytebuf_appendv(&buffer, spans, 3) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(buffer.offset == 0 && memcmp(bytes, before, sizeof(bytes)) == 0);
	spans[1].size   = 0;
	buffer.capacity = 4;
	test_assert(gfx_bytebuf_appendv(&buffer, spans, 3) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(buffer.offset == 0 && memcmp(bytes, before, sizeof(bytes)) == 0);
	buffer.offset = 5;
	test_assert(gfx_bytebuf_append(&buffer, a, sizeof(a)) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(buffer.offset == 5 && memcmp(bytes, before, sizeof(bytes)) == 0);
}

void GfxValidator_test_stream_push(void)
{
	uint8_t             bytes[64] = {0};
	const char          title[]   = "abc";
	cmd_window_create_t window    = {.header = {.opcode = GFX_OP_LL_WINDOW_CREATE, .flags = 7, .byte_size = 123}, .title_len = 3};
	gfx_bytebuf_t        stream    = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_cmd_header_t    header;
	union {
		uint64_t align;
		uint8_t bytes[sizeof(window) + 1];
	} source;

	memcpy(source.bytes + 1, &window, sizeof(window));
	test_assert(gfx_cmd_append(&stream, source.bytes + 1, sizeof(window), title, 3) == GFX_OK);
	test_assert(memcmp(source.bytes + 1, &window, sizeof(window)) == 0);
	test_assert(stream.offset == sizeof(window) + 4);
	memcpy(&header, bytes, sizeof(header));
	test_assert(header.opcode == GFX_OP_LL_WINDOW_CREATE);
	test_assert(header.flags == 7);
	test_assert(header.byte_size == sizeof(window) + 4);
	test_assert(memcmp(bytes + sizeof(window), title, 3) == 0);
	test_assert(bytes[sizeof(window) + 3] == 0);

	stream.capacity = stream.offset;
	test_assert((header.opcode = GFX_OP_LL_NOP, gfx_cmd_append(&stream, &header, sizeof(header), NULL, 0)) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(stream.offset == sizeof(window) + 4);
	test_assert((header.opcode = GFX_OP_LL_NOP, gfx_cmd_append(&stream, &header, sizeof(header), NULL, 0)) == GFX_ERROR_CAPACITY_EXCEEDED);
	stream.capacity = sizeof(bytes);
	test_assert(gfx_cmd_append(&stream, &header, sizeof(header), NULL, 0) == GFX_OK);
}

void GfxValidator_test_stream_push_unsafe(void)
{
	uint8_t          bytes[16] = {0};
	gfx_cmd_header_t header    = {.opcode = 0xffff, .flags = 42, .byte_size = 123};
	gfx_bytebuf_t     stream    = {.buf = bytes, .capacity = sizeof(bytes)};

	test_assert(gfx_cmd_append(&stream, &header, sizeof(header), NULL, 0) == GFX_OK);
	gfx_cmd_header_t recorded;
	memcpy(&recorded, bytes, sizeof(recorded));
	test_assert(recorded.opcode == 0xffff && recorded.flags == 42 && recorded.byte_size == sizeof(header));
	test_assert(header.byte_size == 123);
	expect(bytes, stream.offset, GFX_ERROR_UNKNOWN_OPCODE, 0, 0xffff);
}

void GfxValidator_test_stream_pushv(void)
{
	uint8_t                bytes[128] = {0};
	uint8_t                expected[sizeof(bytes)] = {0};
	const char             title[] = "abc";
	cmd_window_create_t    window = {.header = {.opcode = GFX_OP_LL_WINDOW_CREATE, .flags = 7}, .title_len = 3};
	cmd_frame_t            frame = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN}, .window_id = 1};
	cmd_frame_t            frame_end = {.header = {.opcode = GFX_OP_LL_FRAME_END}, .window_id = 1};
	gfx_cmd_header_t       high = {.opcode = GFX_OP_TIER1_MIN};
	gfx_bytebuf_t           stream = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_bytebuf_t           reference = {.buf = expected, .capacity = sizeof(expected)};
	const gfx_cmd_record_t window_record = {.cmd = &window, .cmd_size = sizeof(window), .extra = title, .extra_size = 3};
	const gfx_cmd_record_t begin_record = {.cmd = &frame, .cmd_size = sizeof(frame)};
	const gfx_cmd_record_t high_record = {.cmd = &high, .cmd_size = sizeof(high)};
	const gfx_cmd_record_t end_record = {.cmd = &frame_end, .cmd_size = sizeof(frame_end)};
	const gfx_cmd_record_t *records[] = {&window_record, &begin_record, &high_record, &end_record};

	test_assert(gfx_cmd_appendv(NULL, records, 4) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_cmd_appendv(&stream, NULL, 0) == GFX_OK);
	gfx_bytebuf_t invalid_buffer = {.capacity = 1};
	test_assert(gfx_cmd_appendv(&invalid_buffer, NULL, 0) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_cmd_appendv(&stream, records, 4) == GFX_OK);
	test_assert(gfx_cmd_append(&reference, &window, sizeof(window), title, 3) == GFX_OK);
	test_assert(gfx_cmd_append(&reference, &frame, sizeof(frame), NULL, 0) == GFX_OK);
	test_assert(gfx_cmd_append(&reference, &high, sizeof(high), NULL, 0) == GFX_OK);
	test_assert(gfx_cmd_append(&reference, &frame_end, sizeof(frame_end), NULL, 0) == GFX_OK);
	test_assert(stream.offset == reference.offset && memcmp(bytes, expected, stream.offset) == 0);
	gfx_cmd_iter_t iter = gfx_cmd_iter(bytes, stream.offset);
	gfx_cmd_view_t record;
	test_assert(gfx_cmd_next(&iter, &record) && record.header.opcode == GFX_OP_LL_WINDOW_CREATE && record.header.flags == 7);
	test_assert(gfx_cmd_next(&iter, &record) && record.header.opcode == GFX_OP_LL_FRAME_BEGIN);
	test_assert(gfx_cmd_next(&iter, &record) && record.header.opcode == GFX_OP_TIER1_MIN);
	test_assert(gfx_cmd_next(&iter, &record) && record.header.opcode == GFX_OP_LL_FRAME_END);
	test_assert(!gfx_cmd_next(&iter, &record) && iter.result.code == GFX_OK);

	stream.offset = 0;
	stream.capacity = sizeof(window) + 4 + sizeof(frame);
	test_assert(gfx_cmd_appendv(&stream, records, 4) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(stream.offset == stream.capacity);
	test_assert(gfx_cmd_appendv(&stream, NULL, 0) == GFX_OK);

	stream.offset = 0;
	stream.capacity = sizeof(bytes);
	const gfx_cmd_record_t *invalid[] = {&begin_record, NULL, &end_record};
	test_assert(gfx_cmd_appendv(&stream, invalid, 3) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(stream.offset == sizeof(frame));
	stream.offset = 0;
	test_assert(gfx_cmd_appendv(&stream, NULL, 1) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(stream.offset == 0);

	stream.offset = 0;
	const gfx_cmd_record_t *bad_order[] = {&end_record, &begin_record};
	test_assert(gfx_cmd_appendv(&stream, bad_order, 2) == GFX_OK);
	expect(bytes, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_FRAME_END);
}

void GfxValidator_test_command_append_errors(void)
{
	uint8_t bytes[64] = {0};
	uint8_t before[sizeof(bytes)];
	gfx_bytebuf_t buffer = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_cmd_header_t nop = {.opcode = GFX_OP_LL_NOP};
	test_assert(gfx_cmd_append(&buffer, &nop, sizeof(nop), NULL, 0) == GFX_OK);
	memcpy(before, bytes, sizeof(bytes));
	uint32_t offset = buffer.offset;
	test_assert(gfx_cmd_append(NULL, &nop, sizeof(nop), NULL, 0) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_cmd_append(&buffer, NULL, sizeof(nop), NULL, 0) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_cmd_append(&buffer, &nop, sizeof(nop) - 1, NULL, 0) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_cmd_append(&buffer, &nop, sizeof(nop), NULL, 1) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_cmd_append(&buffer, &nop, sizeof(nop), bytes, UINT32_MAX) == GFX_ERROR_SIZE_OVERFLOW);
	buffer.capacity = offset;
	test_assert(gfx_cmd_append(&buffer, &nop, sizeof(nop), NULL, 0) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(buffer.offset == offset && memcmp(bytes, before, sizeof(bytes)) == 0);
	expect(bytes, buffer.offset, GFX_OK, buffer.offset, UINT16_MAX);
	buffer.capacity = sizeof(bytes);
	test_assert(gfx_cmd_append(&buffer, &nop, sizeof(nop), NULL, 0) == GFX_OK);
}

void GfxValidator_test_validation_transitions(void)
{
	const struct {
		uint16_t opcode;
		uint32_t size;
		unsigned allowed;
	} cases[] = {
		{GFX_OP_LL_NOP, sizeof(gfx_cmd_header_t), 7},
		{GFX_OP_LL_WINDOW_CREATE, sizeof(cmd_window_create_t), 3},
		{GFX_OP_LL_WINDOW_RESIZE, sizeof(cmd_window_resize_t), 3},
		{GFX_OP_LL_WINDOW_DESTROY, sizeof(cmd_window_destroy_t), 3},
		{GFX_OP_LL_FRAME_BEGIN, sizeof(cmd_frame_t), 1},
		{GFX_OP_LL_FRAME_END, sizeof(cmd_frame_t), 2},
		{GFX_OP_LL_BUFFER_CREATE, sizeof(cmd_buffer_create_t), 3},
		{GFX_OP_LL_BUFFER_UPLOAD, sizeof(cmd_buffer_upload_t), 3},
		{GFX_OP_LL_BUFFER_DESTROY, sizeof(cmd_buffer_destroy_t), 3},
		{GFX_OP_LL_TEXTURE_CREATE, sizeof(cmd_texture_create_t), 3},
		{GFX_OP_LL_TEXTURE_UPLOAD, sizeof(cmd_texture_upload_t), 3},
		{GFX_OP_LL_TEXTURE_DESTROY, sizeof(cmd_texture_destroy_t), 3},
		{GFX_OP_LL_SHADER_CREATE, sizeof(cmd_shader_create_t), 3},
		{GFX_OP_LL_SHADER_DESTROY, sizeof(cmd_shader_destroy_t), 3},
		{GFX_OP_LL_PIPELINE_CREATE, sizeof(cmd_pipeline_create_t), 3},
		{GFX_OP_LL_PIPELINE_DESTROY, sizeof(cmd_pipeline_destroy_t), 3},
		{GFX_OP_LL_PASS_BEGIN, sizeof(cmd_pass_begin_t), 2},
		{GFX_OP_LL_PASS_END, sizeof(gfx_cmd_header_t), 4},
		{GFX_OP_LL_SET_VIEWPORT, sizeof(cmd_set_viewport_t), 4},
		{GFX_OP_LL_SET_SCISSOR, sizeof(cmd_set_scissor_t), 4},
		{GFX_OP_LL_BIND_PIPELINE, sizeof(cmd_bind_pipeline_t), 4},
		{GFX_OP_LL_BIND_VBUFFER, sizeof(cmd_bind_vbuffer_t), 4},
		{GFX_OP_LL_BIND_IBUFFER, sizeof(cmd_bind_ibuffer_t), 4},
		{GFX_OP_LL_BIND_UNIFORM, sizeof(cmd_bind_uniform_t), 4},
		{GFX_OP_LL_BIND_TEXTURE, sizeof(cmd_bind_texture_t), 4},
		{GFX_OP_LL_DRAW, sizeof(cmd_draw_t), 4},
		{GFX_OP_LL_DRAW_INDEXED, sizeof(cmd_draw_indexed_t), 4}
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		for (unsigned initial = 0; initial < 3; initial++) {
			uint8_t bytes[512] = {0};
			uint8_t command[128] = {0};
			gfx_bytebuf_t buffer = {.buf = bytes, .capacity = sizeof(bytes)};
			cmd_frame_t frame = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN}};
			cmd_pass_begin_t pass = {.header = {.opcode = GFX_OP_LL_PASS_BEGIN}};
			gfx_cmd_header_t end = {.opcode = GFX_OP_LL_PASS_END};
			if (initial >= 1)
				test_assert(gfx_cmd_append(&buffer, &frame, sizeof(frame), NULL, 0) == GFX_OK);
			if (initial == 2)
				test_assert(gfx_cmd_append(&buffer, &pass, sizeof(pass), NULL, 0) == GFX_OK);
			uint32_t offset = buffer.offset;
			memcpy(command, &cases[i].opcode, sizeof(cases[i].opcode));
			test_assert(gfx_cmd_append(&buffer, command, cases[i].size, NULL, 0) == GFX_OK);
			if (!(cases[i].allowed & (1u << initial))) {
				expect(bytes, buffer.offset, GFX_ERROR_INVALID_ORDER, offset, cases[i].opcode);
				continue;
			}
			unsigned final = initial;
			if (cases[i].opcode == GFX_OP_LL_FRAME_BEGIN || cases[i].opcode == GFX_OP_LL_PASS_END)
				final = 1;
			else if (cases[i].opcode == GFX_OP_LL_FRAME_END)
				final = 0;
			else if (cases[i].opcode == GFX_OP_LL_PASS_BEGIN)
				final = 2;
			if (final == 2)
				test_assert(gfx_cmd_append(&buffer, &end, sizeof(end), NULL, 0) == GFX_OK);
			if (final >= 1) {
				frame.header.opcode = GFX_OP_LL_FRAME_END;
				test_assert(gfx_cmd_append(&buffer, &frame, sizeof(frame), NULL, 0) == GFX_OK);
			}
			expect(bytes, buffer.offset, GFX_OK, buffer.offset, UINT16_MAX);
		}
	}
}

void GfxValidator_test_deferred_payload_sizes(void)
{
	cmd_buffer_upload_t upload = {.header = {.opcode = GFX_OP_LL_BUFFER_UPLOAD}, .data_size = 5};
	uint8_t bytes[64], payload[5] = {0};
	gfx_bytebuf_t buffer = {.buf = bytes, .capacity = sizeof(bytes)};
	test_assert(gfx_cmd_append(&buffer, &upload, sizeof(upload), payload, 1) == GFX_OK);
	expect(bytes, buffer.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, 0, GFX_OP_LL_BUFFER_UPLOAD);
	buffer.offset = 0;
	test_assert(gfx_cmd_append(&buffer, &upload, sizeof(upload), payload, sizeof(payload)) == GFX_OK);
	expect(bytes, buffer.offset, GFX_OK, buffer.offset, UINT16_MAX);
}

void GfxValidator_test_fixed_commands(void)
{
	const struct {
		uint16_t opcode;
		uint32_t size;
		int      pass;
	} cases[] = {{GFX_OP_LL_NOP, sizeof(gfx_cmd_header_t), 0}, {GFX_OP_LL_WINDOW_RESIZE, sizeof(cmd_window_resize_t), 0}, {GFX_OP_LL_WINDOW_DESTROY, sizeof(cmd_window_destroy_t), 0}, {GFX_OP_LL_BUFFER_CREATE, sizeof(cmd_buffer_create_t), 0}, {GFX_OP_LL_BUFFER_DESTROY, sizeof(cmd_buffer_destroy_t), 0}, {GFX_OP_LL_TEXTURE_CREATE, sizeof(cmd_texture_create_t), 0}, {GFX_OP_LL_TEXTURE_DESTROY, sizeof(cmd_texture_destroy_t), 0}, {GFX_OP_LL_SHADER_DESTROY, sizeof(cmd_shader_destroy_t), 0}, {GFX_OP_LL_PIPELINE_DESTROY, sizeof(cmd_pipeline_destroy_t), 0}, {GFX_OP_LL_SET_VIEWPORT, sizeof(cmd_set_viewport_t), 1}, {GFX_OP_LL_SET_SCISSOR, sizeof(cmd_set_scissor_t), 1}, {GFX_OP_LL_BIND_PIPELINE, sizeof(cmd_bind_pipeline_t), 1}, {GFX_OP_LL_BIND_VBUFFER, sizeof(cmd_bind_vbuffer_t), 1}, {GFX_OP_LL_BIND_IBUFFER, sizeof(cmd_bind_ibuffer_t), 1}, {GFX_OP_LL_BIND_TEXTURE, sizeof(cmd_bind_texture_t), 1}, {GFX_OP_LL_DRAW, sizeof(cmd_draw_t), 1}, {GFX_OP_LL_DRAW_INDEXED, sizeof(cmd_draw_indexed_t), 1}};
	uint8_t          zero[128] = {0};
	cmd_frame_t      frame     = {.window_id = 1};
	cmd_pass_begin_t pass      = {0};
	gfx_cmd_header_t end       = {0};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		uint8_t      bytes[1024] = {0};
		gfx_bytebuf_t stream      = {.buf = bytes, .capacity = sizeof(bytes)};
		if (cases[i].pass) {
			test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
			test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_cmd_append(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
		}
		test_assert((memcpy(zero, &(uint16_t){cases[i].opcode}, sizeof(uint16_t)), gfx_cmd_append(&stream, zero, cases[i].size, NULL, 0)) == GFX_OK);
		if (cases[i].pass) {
			test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_cmd_append(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
			test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
		}
		expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
	}
}

void GfxValidator_test_payloads(void)
{
	uint8_t               bytes[1024] = {0};
	gfx_bytebuf_t          stream      = {.buf = bytes, .capacity = sizeof(bytes)};
	uint8_t               payload[5]  = {0};
	gfx_vertex_attr_t     attrs[2]    = {0};
	cmd_window_create_t   window      = {.title_len = 3};
	cmd_buffer_upload_t   buffer      = {.data_size = 5};
	cmd_texture_upload_t  texture     = {.data_size = 1};
	cmd_shader_create_t   shader      = {.code_size = 4};
	cmd_pipeline_create_t pipeline    = {.attr_count = 2};
	cmd_frame_t           frame       = {.window_id = 1};
	cmd_pass_begin_t      pass        = {0};
	cmd_bind_uniform_t    uniform     = {.data_size = 3};
	gfx_cmd_header_t      end         = {0};
	uint32_t              positions[6];

	positions[0] = stream.offset;
	test_assert((window.header.opcode = GFX_OP_LL_WINDOW_CREATE, gfx_cmd_append(&stream, &window, sizeof(window), payload, window.title_len)) == GFX_OK);
	positions[1] = stream.offset;
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_cmd_append(&stream, &buffer, sizeof(buffer), payload, buffer.data_size)) == GFX_OK);
	positions[2] = stream.offset;
	test_assert((texture.header.opcode = GFX_OP_LL_TEXTURE_UPLOAD, gfx_cmd_append(&stream, &texture, sizeof(texture), payload, texture.data_size)) == GFX_OK);
	positions[3] = stream.offset;
	test_assert((shader.header.opcode = GFX_OP_LL_SHADER_CREATE, gfx_cmd_append(&stream, &shader, sizeof(shader), payload, shader.code_size)) == GFX_OK);
	positions[4] = stream.offset;
	test_assert((pipeline.header.opcode = GFX_OP_LL_PIPELINE_CREATE, gfx_cmd_append(&stream, &pipeline, sizeof(pipeline), attrs, pipeline.attr_count * sizeof(gfx_vertex_attr_t))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_cmd_append(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	positions[5] = stream.offset;
	test_assert((uniform.header.opcode = GFX_OP_LL_BIND_UNIFORM, gfx_cmd_append(&stream, &uniform, sizeof(uniform), payload, uniform.data_size)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_cmd_append(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);

	for (size_t i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
		gfx_cmd_header_t header;
		uint32_t         pos = positions[i];
		memcpy(&header, stream.buf + pos, sizeof(header));
		uint16_t opcode = header.opcode;
		header.byte_size -= 4;
		memcpy(stream.buf + pos, &header, sizeof(header));
		expect(stream.buf, stream.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, pos, opcode);
		header.byte_size += 4;
		memcpy(stream.buf + pos, &header, sizeof(header));
	}
	buffer.data_size = UINT32_MAX;
	memcpy(stream.buf + positions[1], &buffer, sizeof(buffer));
	gfx_cmd_header_t header = {GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(buffer)};
	memcpy(stream.buf + positions[1], &header, sizeof(header));
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, positions[1], GFX_OP_LL_BUFFER_UPLOAD);
}

void GfxValidator_test_order(void)
{
	uint8_t             bytes[1024] = {0};
	gfx_bytebuf_t        stream      = {.buf = bytes, .capacity = sizeof(bytes)};
	cmd_frame_t         frame       = {.window_id = 1};
	cmd_frame_t         other       = {.window_id = 2};
	cmd_pass_begin_t    pass        = {0};
	cmd_draw_t          draw        = {0};
	cmd_buffer_create_t buffer      = {0};
	gfx_cmd_header_t    end         = {0};
	uint32_t            pos;

	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, gfx_cmd_append(&stream, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_DRAW);
	stream.offset = 0;
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_cmd_append(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_PASS_END);
	stream.offset = 0;
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_cmd_append(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_PASS_BEGIN);
	stream.offset = 0;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_FRAME_END);
	stream.offset = 0;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INCOMPLETE_FRAME, stream.offset, UINT16_MAX);
	pos = stream.offset;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_FRAME_BEGIN);
	stream.offset = pos;
	test_assert((other.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &other, sizeof(other), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_FRAME_WINDOW_MISMATCH, pos, GFX_OP_LL_FRAME_END);
	stream.offset = pos;
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_cmd_append(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INCOMPLETE_PASS, stream.offset, UINT16_MAX);
	pos = stream.offset;
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_cmd_append(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_PASS_BEGIN);
	stream.offset = pos;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_FRAME_END);
	stream.offset = pos;
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_cmd_append(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_BUFFER_CREATE);
	stream.offset = pos;
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_cmd_append(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((other.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_cmd_append(&stream, &other, sizeof(other), NULL, 0)) == GFX_OK);
	test_assert((other.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &other, sizeof(other), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);

	stream.offset = 0;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_cmd_append(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_cmd_append(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
}
