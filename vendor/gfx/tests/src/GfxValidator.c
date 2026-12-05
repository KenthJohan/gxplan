#include "gfx_test_data.h"
#include <bake_test.h>
#include <stdbool.h>
#include <stddef.h>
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

	test_assert((nop.opcode = GFX_OP_LL_NOP, (nop.byte_size = sizeof(nop), gfx_bytebuf_append(&stream, &nop, sizeof(nop)))) == GFX_OK);
	test_assert((destroy.header.opcode = GFX_OP_LL_WINDOW_DESTROY, (destroy.header.byte_size = sizeof(destroy), gfx_bytebuf_append(&stream, &destroy, sizeof(destroy)))) == GFX_OK);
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
	gfx_validation_result_t result = gfx_validate_stream(stream, size, TEST_DATA_TABLE);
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
	test_assert((high.opcode = GFX_OP_TIER1_MIN, (high.byte_size = sizeof(high), gfx_bytebuf_append(&stream, &high, sizeof(high)))) == GFX_OK);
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

	gfx_bytebuf_reset(&buffer);
	test_assert(buffer.offset == 0 && buffer.buf == bytes && buffer.capacity == sizeof(bytes));
	test_assert(memcmp(bytes, before, sizeof(bytes)) == 0);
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
	uint8_t bytes[64] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	const char title[] = "abc";
	cmd_window_create_t window = {.header = {GFX_OP_LL_WINDOW_CREATE, 7, sizeof(window)}};
	test_assert(test_data_append(&stream, title, 3, &window.title_data_id) == GFX_OK);
	test_assert(window.title_data_id == 1);
	test_assert(stream.offset == sizeof(cmd_data_t));
	cmd_data_t data;
	memcpy(&data, bytes, sizeof(data));
	test_assert(data.header.byte_size == sizeof(data) && data.id == 1 && data.size == 3);
	test_assert(data.bytes == title && memcmp(data.bytes, title, 3) == 0);
	test_assert(gfx_bytebuf_append(&stream, &window, sizeof(window)) == GFX_OK);
	expect(bytes, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
}

void GfxValidator_test_cmd_push(void)
{
	uint8_t storage[320];
	memset(storage, 0xa5, sizeof(storage));
	gfx_bytebuf_t stream = {storage + 1, 0, sizeof(storage) - 1};
	const uint8_t payload[] = {1, 2, 3, 4};
	for (uint32_t size = 0; size <= sizeof(payload); size++) {
		uint32_t start = stream.offset;
		test_assert(gfx_cmd_push(&stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = size + 1, .size = size, .bytes = size ? payload : NULL}) == GFX_OK);
		test_assert(stream.offset == start + sizeof(cmd_data_t));
		cmd_data_t data;
		memcpy(&data, stream.buf + start, sizeof(data));
		test_assert(data.header.opcode == GFX_OP_LL_DATA && data.header.flags == 0);
		test_assert(data.header.byte_size == sizeof(data) && data.id == size + 1 && data.size == size);
		test_assert(data.bytes == (size ? payload : NULL));
	}
	static uint8_t large_payload[500u * 1024u];
	uint8_t reference_bytes[sizeof(cmd_data_t)];
	gfx_bytebuf_t reference_stream = {reference_bytes, 0, sizeof(reference_bytes)};
	test_assert(gfx_cmd_push(&reference_stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 99, .size = sizeof(large_payload), .bytes = large_payload}) == GFX_OK);
	cmd_data_t large_reference;
	memcpy(&large_reference, reference_bytes, sizeof(large_reference));
	test_assert(reference_stream.offset == sizeof(cmd_data_t));
	test_assert(large_reference.bytes == large_payload && large_reference.size == sizeof(large_payload));
	gfx_cmd_header_t nop = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	test_assert(gfx_cmd_push(&stream, &nop) == GFX_OK);
	test_assert(memcmp(stream.buf + stream.offset - sizeof(nop), &nop, sizeof(nop)) == 0);
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream.buf, stream.offset);
	gfx_cmd_view_t view;
	for (uint32_t i = 0; i < 5; i++)
		test_assert(gfx_cmd_next(&iter, &view) && view.header.opcode == GFX_OP_LL_DATA);
	test_assert(gfx_cmd_next(&iter, &view) && view.header.opcode == GFX_OP_LL_NOP && view.header.byte_size == sizeof(nop));
	test_assert(!gfx_cmd_next(&iter, &view) && iter.result.code == GFX_OK);
	expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);

	uint8_t fixed_bytes[sizeof(cmd_window_destroy_t) + 1];
	cmd_window_destroy_t destroy = {.header = {GFX_OP_LL_WINDOW_DESTROY, 42, sizeof(destroy)}, .window_id = 9};
	memcpy(fixed_bytes + 1, &destroy, sizeof(destroy));
	uint8_t fixed_output[sizeof(destroy)];
	gfx_bytebuf_t fixed = {fixed_output, 0, sizeof(fixed_output)};
	test_assert(gfx_cmd_push(&fixed, fixed_bytes + 1) == GFX_OK);
	cmd_window_destroy_t written;
	memcpy(&written, fixed_output, sizeof(written));
	test_assert(written.header.opcode == destroy.header.opcode && written.header.flags == 42);
	test_assert(written.header.byte_size == sizeof(destroy) && written.window_id == destroy.window_id);
	test_assert(memcmp(fixed_output, fixed_bytes + 1, sizeof(destroy)) == 0);
	test_assert(memcmp(fixed_bytes + 1, &destroy, sizeof(destroy)) == 0);

	struct {
		gfx_cmd_header_t header;
		uint32_t words[2];
	} custom = {{0xfffe, 17, sizeof(gfx_cmd_header_t) + sizeof(uint32_t)}, {0x12345678, 0xabcdef01}};
	uint8_t custom_output[sizeof(custom)];
	memset(custom_output, 0xa5, sizeof(custom_output));
	gfx_bytebuf_t custom_stream = {custom_output, 0, sizeof(custom_output)};
	test_assert(gfx_cmd_push(&custom_stream, &custom) == GFX_OK);
	test_assert(custom_stream.offset == custom.header.byte_size);
	test_assert(memcmp(custom_output, &custom, custom.header.byte_size) == 0);
	test_assert(custom_output[custom.header.byte_size] == 0xa5);

	uint8_t before[sizeof(storage)];
	memcpy(before, storage, sizeof(storage));
	uint32_t offset = stream.offset;

	uint8_t malformed_data_bytes[sizeof(cmd_data_t)];
	gfx_bytebuf_t malformed_data_stream = {malformed_data_bytes, 0, sizeof(malformed_data_bytes)};
	test_assert(gfx_cmd_push(&malformed_data_stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 0, .size = 1, .bytes = payload}) == GFX_OK);
	test_assert(gfx_validate_stream(malformed_data_bytes, malformed_data_stream.offset, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_HANDLE);
	malformed_data_stream.offset = 0;
	test_assert(gfx_cmd_push(&malformed_data_stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = 1, .bytes = NULL}) == GFX_OK);
	test_assert(gfx_validate_stream(malformed_data_bytes, malformed_data_stream.offset, TEST_DATA_TABLE).code == GFX_ERROR_INVALID_ARGUMENT);

	stream.capacity = stream.offset + sizeof(cmd_data_t) - 1;
	test_assert(gfx_cmd_push(&stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 6, .size = 4, .bytes = payload}) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(gfx_cmd_push(NULL, &nop) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(gfx_cmd_push(&stream, NULL) == GFX_ERROR_INVALID_ARGUMENT);
	nop.byte_size = 0;
	test_assert(gfx_cmd_push(&stream, &nop) == GFX_ERROR_INVALID_COMMAND_SIZE);
	nop.byte_size = sizeof(nop) - 1;
	test_assert(gfx_cmd_push(&stream, &nop) == GFX_ERROR_INVALID_COMMAND_SIZE);
	nop.byte_size = sizeof(nop) + 1;
	test_assert(gfx_cmd_push(&stream, &nop) == GFX_ERROR_INVALID_COMMAND_SIZE);
	nop.byte_size = sizeof(nop);
	cmd_data_t data = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(data)}, .id = 1};
	uint8_t data_bytes[sizeof(data)];
	gfx_bytebuf_t data_stream = {data_bytes, 0, sizeof(data_bytes)};
	test_assert(gfx_cmd_push(&data_stream, &data) == GFX_OK);
	stream.capacity = stream.offset;
	test_assert(gfx_cmd_push(&stream, &nop) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(stream.offset == offset && memcmp(storage, before, sizeof(storage)) == 0);
	stream.offset++;
	test_assert(gfx_cmd_push(&stream, &nop) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(memcmp(storage, before, sizeof(storage)) == 0);
}

void GfxValidator_test_stream_push_unsafe(void)
{
	uint8_t bytes[16] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	gfx_cmd_header_t header = {0xffff, 42, sizeof(header)};
	test_assert(gfx_bytebuf_append(&stream, &header, sizeof(header)) == GFX_OK);
	test_assert(memcmp(bytes, &header, sizeof(header)) == 0);
	expect(bytes, stream.offset, GFX_ERROR_UNKNOWN_OPCODE, 0, 0xffff);
}

void GfxValidator_test_stream_pushv(void)
{
	uint8_t bytes[64] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	gfx_cmd_header_t nop = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	cmd_frame_t begin = {.header = {GFX_OP_LL_FRAME_BEGIN, 0, sizeof(begin)}, .window_id = 1};
	cmd_frame_t end = {.header = {GFX_OP_LL_FRAME_END, 0, sizeof(end)}, .window_id = 1};
	gfx_bytebuf_span_t spans[] = {{&nop, sizeof(nop)}, {&begin, sizeof(begin)}, {&end, sizeof(end)}};
	test_assert(gfx_bytebuf_appendv(&stream, spans, 3) == GFX_OK);
	gfx_cmd_iter_t iter = gfx_cmd_iter(bytes, stream.offset);
	gfx_cmd_view_t view;
	test_assert(gfx_cmd_next(&iter, &view) && view.header.opcode == GFX_OP_LL_NOP);
	test_assert(gfx_cmd_next(&iter, &view) && view.header.opcode == GFX_OP_LL_FRAME_BEGIN);
	test_assert(gfx_cmd_next(&iter, &view) && view.header.opcode == GFX_OP_LL_FRAME_END);
	test_assert(!gfx_cmd_next(&iter, &view) && iter.result.code == GFX_OK);
	expect(bytes, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
}

void GfxValidator_test_command_append_errors(void)
{
	uint8_t bytes[64] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(cmd_data_t) - 1};
	uint32_t id = 99;
	test_assert(test_data_append(&stream, "abcde", 5, &id) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(stream.offset == 0 && id == 99);
	test_assert(test_data_append(&stream, NULL, 1, &id) == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(stream.offset == 0 && id == 99);
	test_assert(test_data_append(&stream, (const void *)(uintptr_t)(UINTPTR_MAX - 1u), 4, &id) == GFX_ERROR_SIZE_OVERFLOW);
	test_assert(stream.offset == 0 && id == 99);
	stream.capacity = sizeof(bytes);
	test_assert(test_data_append(&stream, "abc", 3, &id) == GFX_OK);
	stream.offset = 0;
	cmd_data_t max_id = {.header = {GFX_OP_LL_DATA, 0, sizeof(max_id)}, .id = UINT32_MAX};
	test_assert(gfx_bytebuf_append(&stream, &max_id, sizeof(max_id)) == GFX_OK);
	uint8_t before[sizeof(bytes)];
	memcpy(before, bytes, sizeof(bytes));
	id = 99;
	test_assert(test_data_append(&stream, NULL, 0, &id) == GFX_ERROR_SIZE_OVERFLOW);
	test_assert(id == 99 && stream.offset == sizeof(max_id) && memcmp(before, bytes, sizeof(bytes)) == 0);
	stream.offset = 0;
	cmd_buffer_upload_t upload = {.header = {.flags = 7}};
	stream.capacity = sizeof(cmd_data_t) + sizeof(upload) - 1;
	test_assert(test_data_command_append(&stream, &upload, sizeof(upload), &upload.data_id, NULL, 0, GFX_OP_LL_BUFFER_UPLOAD) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(stream.offset == sizeof(cmd_data_t) && upload.data_id == 1 && upload.header.flags == 7);
	test_assert(upload.header.opcode == GFX_OP_LL_BUFFER_UPLOAD && upload.header.byte_size == sizeof(upload));
}

void GfxValidator_test_deferred_payload_sizes(void)
{
	uint8_t bytes[64] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	uint32_t id;
	test_assert(test_data_append(&stream, "abc", 3, &id) == GFX_OK);
	expect(bytes, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
	cmd_data_t data;
	memcpy(&data, bytes, sizeof(data));
	data.size = 5;
	memcpy(bytes, &data, sizeof(data));
	expect(bytes, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
	data.size = UINT32_MAX;
	memcpy(bytes, &data, sizeof(data));
	expect(bytes, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
	data.bytes = NULL;
	memcpy(bytes, &data, sizeof(data));
	expect(bytes, stream.offset, GFX_ERROR_INVALID_ARGUMENT, 0, GFX_OP_LL_DATA);
	data.bytes = "abc";
	data.header.byte_size += 4;
	memcpy(bytes, &data, sizeof(data));
	expect(bytes, stream.offset, GFX_ERROR_TRUNCATED_RECORD, 0, GFX_OP_LL_DATA);
}

void GfxValidator_test_payloads(void)
{
	uint8_t bytes[512] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	uint32_t id;
	test_assert(test_data_append(&stream, "abc", 3, &id) == GFX_OK);
	cmd_window_create_t window = {.header = {GFX_OP_LL_WINDOW_CREATE, 0, sizeof(window)}, .title_data_id = id};
	cmd_buffer_upload_t buffer = {.header = {GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(buffer)}, .data_id = id};
	cmd_texture_upload_t texture = {.header = {GFX_OP_LL_TEXTURE_UPLOAD, 0, sizeof(texture)}, .data_id = id};
	cmd_shader_create_t shader = {.header = {GFX_OP_LL_SHADER_CREATE, 0, sizeof(shader)}, .code_data_id = id, .entrypoint_data_id = id};
	cmd_pipeline_create_t pipeline = {.header = {GFX_OP_LL_PIPELINE_CREATE, 0, sizeof(pipeline)}};
	cmd_frame_t frame = {.header = {GFX_OP_LL_FRAME_BEGIN, 0, sizeof(frame)}, .window_id = 1};
	cmd_pass_begin_t pass = {.header = {GFX_OP_LL_PASS_BEGIN, 0, sizeof(pass)}};
	cmd_bind_uniform_t uniform = {.header = {GFX_OP_LL_BIND_UNIFORM, 0, sizeof(uniform)}, .data_id = id};
	gfx_cmd_header_t end = {GFX_OP_LL_PASS_END, 0, sizeof(end)};
	uint32_t positions[6];
	test_assert(test_data_append(&stream, NULL, 0, &pipeline.attrs_data_id) == GFX_OK);
	positions[0] = stream.offset;
	test_assert(gfx_bytebuf_append(&stream, &window, sizeof(window)) == GFX_OK);
	positions[1] = stream.offset;
	test_assert(gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)) == GFX_OK);
	positions[2] = stream.offset;
	test_assert(gfx_bytebuf_append(&stream, &texture, sizeof(texture)) == GFX_OK);
	positions[3] = stream.offset;
	test_assert(gfx_bytebuf_append(&stream, &shader, sizeof(shader)) == GFX_OK);
	uint32_t pipeline_offset = stream.offset;
	positions[4] = stream.offset;
	test_assert(gfx_bytebuf_append(&stream, &pipeline, sizeof(pipeline)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &frame, sizeof(frame)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &pass, sizeof(pass)) == GFX_OK);
	positions[5] = stream.offset;
	test_assert(gfx_bytebuf_append(&stream, &uniform, sizeof(uniform)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &end, sizeof(end)) == GFX_OK);
	frame.header.opcode = GFX_OP_LL_FRAME_END;
	test_assert(gfx_bytebuf_append(&stream, &frame, sizeof(frame)) == GFX_OK);
	expect(bytes, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
	for (size_t i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
		gfx_cmd_header_t header;
		memcpy(&header, bytes + positions[i], sizeof(header));
		header.byte_size -= 4;
		memcpy(bytes + positions[i], &header, sizeof(header));
		expect(bytes, stream.offset, GFX_ERROR_INVALID_RECORD_SIZE, positions[i], header.opcode);
		header.byte_size += 8;
		memcpy(bytes + positions[i], &header, sizeof(header));
		expect(bytes, stream.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, positions[i], header.opcode);
		header.byte_size -= 4;
		memcpy(bytes + positions[i], &header, sizeof(header));
	}
	const size_t fields[] = {
		offsetof(cmd_window_create_t, title_data_id),
		offsetof(cmd_buffer_upload_t, data_id),
		offsetof(cmd_texture_upload_t, data_id),
		offsetof(cmd_shader_create_t, code_data_id),
		offsetof(cmd_pipeline_create_t, attrs_data_id),
		offsetof(cmd_bind_uniform_t, data_id)
	};
	for (size_t i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
		uint32_t saved, invalid = 0;
		memcpy(&saved, bytes + positions[i] + fields[i], sizeof(saved));
		memcpy(bytes + positions[i] + fields[i], &invalid, sizeof(invalid));
		gfx_cmd_header_t header;
		memcpy(&header, bytes + positions[i], sizeof(header));
		expect(bytes, stream.offset, GFX_ERROR_INVALID_HANDLE, positions[i], header.opcode);
		invalid = 3;
		memcpy(bytes + positions[i] + fields[i], &invalid, sizeof(invalid));
		expect(bytes, stream.offset, GFX_ERROR_INVALID_HANDLE, positions[i], header.opcode);
		memcpy(bytes + positions[i] + fields[i], &saved, sizeof(saved));
	}
	uint32_t invalid_entrypoint = 0;
	memcpy(bytes + positions[3] + offsetof(cmd_shader_create_t, entrypoint_data_id), &invalid_entrypoint, sizeof(invalid_entrypoint));
	expect(bytes, stream.offset, GFX_ERROR_INVALID_HANDLE, positions[3], GFX_OP_LL_SHADER_CREATE);
	memcpy(bytes + positions[3] + offsetof(cmd_shader_create_t, entrypoint_data_id), &id, sizeof(id));
	pipeline.attr_count = 1;
	memcpy(bytes + pipeline_offset, &pipeline, sizeof(pipeline));
	expect(bytes, stream.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, pipeline_offset, GFX_OP_LL_PIPELINE_CREATE);
}

void GfxValidator_test_data_ids(void)
{
	uint8_t bytes[128] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	gfx_data_entry_t entries[4] = {{0}};
	gfx_data_table_t table = {entries, 4};
	cmd_data_t data = {.header = {GFX_OP_LL_DATA, 0, sizeof(data)}, .id = 1};
	cmd_buffer_upload_t upload = {.header = {GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(upload)}, .data_id = 1};
	test_assert(gfx_bytebuf_append(&stream, &upload, sizeof(upload)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &data, sizeof(data)) == GFX_OK);
	test_assert(gfx_validate_stream(bytes, stream.offset, table).code == GFX_ERROR_INVALID_HANDLE);
	stream.offset = 0;
	test_assert(gfx_bytebuf_append(&stream, &data, sizeof(data)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &upload, sizeof(upload)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &upload, sizeof(upload)) == GFX_OK);
	test_assert(gfx_validate_stream(bytes, stream.offset, table).code == GFX_OK);
	test_assert(entries[1].defined && entries[1].size == 0);
	test_assert(gfx_validate_stream(&upload, sizeof(upload), table).code == GFX_ERROR_INVALID_HANDLE);
	test_assert(!entries[1].defined);
	stream.offset = sizeof(data);
	test_assert(gfx_bytebuf_append(&stream, &data, sizeof(data)) == GFX_OK);
	gfx_validation_result_t result = gfx_validate_stream(bytes, stream.offset, table);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.offset == sizeof(data) && result.opcode == GFX_OP_LL_DATA);
	data.id = 0;
	memcpy(bytes, &data, sizeof(data));
	test_assert(gfx_validate_stream(bytes, sizeof(data), table).code == GFX_ERROR_INVALID_HANDLE);
	data.id = 4;
	memcpy(bytes, &data, sizeof(data));
	test_assert(gfx_validate_stream(bytes, sizeof(data), table).code == GFX_ERROR_CAPACITY_EXCEEDED);
	data.id = 3;
	memcpy(bytes, &data, sizeof(data));
	upload.data_id = 4;
	memcpy(bytes + sizeof(data), &upload, sizeof(upload));
	test_assert(gfx_validate_stream(bytes, sizeof(data) + sizeof(upload), table).code == GFX_ERROR_CAPACITY_EXCEEDED);

	/* A high ID indexes the table, independent of how few records precede it. */
	gfx_data_entry_t large[4096] = {{0}};
	data.id = 4095;
	upload.data_id = 4095;
	memcpy(bytes, &data, sizeof(data));
	memcpy(bytes + sizeof(data), &upload, sizeof(upload));
	result = gfx_validate_stream(bytes, sizeof(data) + sizeof(upload), (gfx_data_table_t){large, 4096});
	test_assert(result.code == GFX_OK && large[4095].defined);
	result = gfx_validate_stream(bytes, sizeof(data) + sizeof(upload), (gfx_data_table_t){large, 4095});
	test_assert(result.code == GFX_ERROR_CAPACITY_EXCEEDED && result.offset == 0);
}

void GfxValidator_test_data_limits(void)
{
	uint8_t payload[UINT16_MAX + 1u] = {0};
	uint8_t bytes[UINT16_MAX + 128u] = {0};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	uint32_t id;
	test_assert(test_data_append(&stream, payload, sizeof(payload), &id) == GFX_OK);
	uint32_t offset = stream.offset;
	cmd_window_create_t window = {.header = {GFX_OP_LL_WINDOW_CREATE, 0, sizeof(window)}, .title_data_id = id};
	test_assert(gfx_bytebuf_append(&stream, &window, sizeof(window)) == GFX_OK);
	expect(bytes, stream.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, offset, GFX_OP_LL_WINDOW_CREATE);
	stream.offset = offset;
	cmd_shader_create_t shader = {.header = {GFX_OP_LL_SHADER_CREATE, 0, sizeof(shader)}, .code_data_id = id, .entrypoint_data_id = id};
	test_assert(gfx_bytebuf_append(&stream, &shader, sizeof(shader)) == GFX_OK);
	expect(bytes, stream.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, offset, GFX_OP_LL_SHADER_CREATE);
	stream.offset = offset;
	cmd_frame_t frame = {.header = {GFX_OP_LL_FRAME_BEGIN, 0, sizeof(frame)}, .window_id = 1};
	cmd_pass_begin_t pass = {.header = {GFX_OP_LL_PASS_BEGIN, 0, sizeof(pass)}};
	cmd_bind_uniform_t uniform = {.header = {GFX_OP_LL_BIND_UNIFORM, 0, sizeof(uniform)}, .data_id = id};
	test_assert(gfx_bytebuf_append(&stream, &frame, sizeof(frame)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &pass, sizeof(pass)) == GFX_OK);
	offset = stream.offset;
	test_assert(gfx_bytebuf_append(&stream, &uniform, sizeof(uniform)) == GFX_OK);
	expect(bytes, stream.offset, GFX_ERROR_INVALID_PAYLOAD_SIZE, offset, GFX_OP_LL_BIND_UNIFORM);

	stream.offset = 0;
	test_assert(test_data_append(&stream, payload, UINT16_MAX, &id) == GFX_OK);
	window.title_data_id = id;
	test_assert(gfx_bytebuf_append(&stream, &window, sizeof(window)) == GFX_OK);
	expect(bytes, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
}

void GfxValidator_test_large_data_index(void)
{
	enum { COUNT = 2048 };
	uint8_t bytes[COUNT * sizeof(cmd_data_t) + sizeof(cmd_buffer_upload_t)];
	gfx_data_entry_t entries[COUNT + 1];
	gfx_data_table_t table = {entries, COUNT + 1};
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)};
	cmd_data_t data = {.header = {GFX_OP_LL_DATA, 0, sizeof(data)}};
	for (uint32_t i = 1; i <= COUNT; i++) {
		data.id = i;
		test_assert(gfx_bytebuf_append(&stream, &data, sizeof(data)) == GFX_OK);
	}
	cmd_buffer_upload_t upload = {.header = {GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(upload)}, .data_id = COUNT};
	test_assert(gfx_bytebuf_append(&stream, &upload, sizeof(upload)) == GFX_OK);
	test_assert(gfx_validate_stream(bytes, stream.offset, table).code == GFX_OK);
	test_assert(entries[COUNT].defined && entries[COUNT].bytes == NULL);
	data.id = 1;
	memcpy(bytes + (COUNT - 1) * sizeof(data), &data, sizeof(data));
	gfx_validation_result_t result = gfx_validate_stream(bytes, stream.offset, table);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.offset == (COUNT - 1) * sizeof(data));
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
			union {
				uint64_t align;
				uint8_t bytes[128];
			} command_storage = {0};
			uint8_t *command = command_storage.bytes;
			gfx_bytebuf_t buffer = {.buf = bytes, .capacity = sizeof(bytes)};
			cmd_frame_t frame = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN}};
			cmd_pass_begin_t pass = {.header = {.opcode = GFX_OP_LL_PASS_BEGIN}};
			gfx_cmd_header_t end = {.opcode = GFX_OP_LL_PASS_END};
			uint32_t data_id;
			test_assert(test_data_append(&buffer, NULL, 0, &data_id) == GFX_OK);
			if (initial >= 1)
				test_assert((frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&buffer, &frame, sizeof(frame))) == GFX_OK);
			if (initial == 2)
				test_assert((pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&buffer, &pass, sizeof(pass))) == GFX_OK);
			uint32_t offset = buffer.offset;
			gfx_cmd_header_t command_header = {cases[i].opcode, 0, cases[i].size};
			memcpy(command, &command_header, sizeof(command_header));
			switch (cases[i].opcode) {
			case GFX_OP_LL_WINDOW_CREATE: ((cmd_window_create_t *)command)->title_data_id = data_id; break;
			case GFX_OP_LL_BUFFER_UPLOAD: ((cmd_buffer_upload_t *)command)->data_id = data_id; break;
			case GFX_OP_LL_TEXTURE_UPLOAD: ((cmd_texture_upload_t *)command)->data_id = data_id; break;
			case GFX_OP_LL_SHADER_CREATE:
				((cmd_shader_create_t *)command)->code_data_id = data_id;
				((cmd_shader_create_t *)command)->entrypoint_data_id = data_id;
				break;
			case GFX_OP_LL_PIPELINE_CREATE: ((cmd_pipeline_create_t *)command)->attrs_data_id = data_id; break;
			case GFX_OP_LL_BIND_UNIFORM: ((cmd_bind_uniform_t *)command)->data_id = data_id; break;
			}
			test_assert(gfx_bytebuf_append(&buffer, command, cases[i].size) == GFX_OK);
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
				test_assert((end.byte_size = sizeof(end), gfx_bytebuf_append(&buffer, &end, sizeof(end))) == GFX_OK);
			if (final >= 1) {
				frame.header.opcode = GFX_OP_LL_FRAME_END;
				test_assert((frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&buffer, &frame, sizeof(frame))) == GFX_OK);
			}
			expect(bytes, buffer.offset, GFX_OK, buffer.offset, UINT16_MAX);
		}
	}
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
			test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
			test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
		}
		gfx_cmd_header_t command_header = {cases[i].opcode, 0, cases[i].size};
		memcpy(zero, &command_header, sizeof(command_header));
		test_assert(gfx_bytebuf_append(&stream, zero, cases[i].size) == GFX_OK);
		if (cases[i].pass) {
			test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
			test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
		}
		expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
	}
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

	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&stream, &draw, sizeof(draw)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_DRAW);
	stream.offset = 0;
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_PASS_END);
	stream.offset = 0;
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_PASS_BEGIN);
	stream.offset = 0;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, 0, GFX_OP_LL_FRAME_END);
	stream.offset = 0;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INCOMPLETE_FRAME, stream.offset, UINT16_MAX);
	pos = stream.offset;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_FRAME_BEGIN);
	stream.offset = pos;
	test_assert((other.header.opcode = GFX_OP_LL_FRAME_END, (other.header.byte_size = sizeof(other), gfx_bytebuf_append(&stream, &other, sizeof(other)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_FRAME_WINDOW_MISMATCH, pos, GFX_OP_LL_FRAME_END);
	stream.offset = pos;
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INCOMPLETE_PASS, stream.offset, UINT16_MAX);
	pos = stream.offset;
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_PASS_BEGIN);
	stream.offset = pos;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_FRAME_END);
	stream.offset = pos;
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_ERROR_INVALID_ORDER, pos, GFX_OP_LL_BUFFER_CREATE);
	stream.offset = pos;
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	test_assert((other.header.opcode = GFX_OP_LL_FRAME_BEGIN, (other.header.byte_size = sizeof(other), gfx_bytebuf_append(&stream, &other, sizeof(other)))) == GFX_OK);
	test_assert((other.header.opcode = GFX_OP_LL_FRAME_END, (other.header.byte_size = sizeof(other), gfx_bytebuf_append(&stream, &other, sizeof(other)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);

	stream.offset = 0;
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	expect(stream.buf, stream.offset, GFX_OK, stream.offset, UINT16_MAX);
}
