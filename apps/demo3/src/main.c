#include <gfx/gfx_tier1.h>

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static const char *opcode_name(uint16_t opcode)
{
	switch (opcode) {
	case GFX_OP_HL_PASS_BEGIN:
		return "HL_PASS_BEGIN";
	case GFX_OP_HL_DRAW:
		return "HL_DRAW";
	case GFX_OP_HL_PASS_END:
		return "HL_PASS_END";
	case GFX_OP_LL_FRAME_BEGIN:
		return "LL_FRAME_BEGIN";
	case GFX_OP_LL_FRAME_END:
		return "LL_FRAME_END";
	case GFX_OP_LL_PASS_BEGIN:
		return "LL_PASS_BEGIN";
	case GFX_OP_LL_PASS_END:
		return "LL_PASS_END";
	case GFX_OP_LL_BIND_PIPELINE:
		return "LL_BIND_PIPELINE";
	case GFX_OP_LL_BIND_VBUFFER:
		return "LL_BIND_VBUFFER";
	case GFX_OP_LL_DRAW:
		return "LL_DRAW";
	default:
		return "OTHER";
	}
}

static void print_stream(const char *title, const uint8_t *bytes, uint32_t size)
{
	printf("%s\n", title);
	for (uint32_t offset = 0; offset < size;) {
		gfx_cmd_header_t header;
		memcpy(&header, bytes + offset, sizeof(header));
		printf("  %04" PRIu32 " %-18s opcode=0x%02x size=%" PRIu32 "\n", offset, opcode_name(header.opcode), header.opcode, header.byte_size);
		offset += header.byte_size;
	}
}

#define PUSH(stream, opcode, command) gfx_tier1_stream_push((stream), (opcode), 0, &(command), sizeof(command), NULL, 0)

static gfx_result_t record_frame(gfx_tier1_stream_t *stream)
{
	cmd_frame_t         frame  = { .window_id = 1 };
	gfx_hl_pass_begin_t pass   = { .color_target = 2, .clear_rgba = { 0.08f, 0.1f, 0.15f, 1.0f } };
	gfx_hl_draw_t       first  = { .pipeline_id = 10, .vertex_buffer_id = 20, .vertex_count = 3 };
	gfx_hl_draw_t       second = { .pipeline_id = 11, .vertex_buffer_id = 21, .vertex_count = 6 };
	gfx_cmd_header_t    end    = { 0 };
	if (PUSH(stream, GFX_OP_LL_FRAME_BEGIN, frame) != GFX_OK || PUSH(stream, GFX_OP_HL_PASS_BEGIN, pass) != GFX_OK || PUSH(stream, GFX_OP_HL_DRAW, first) != GFX_OK ||
	    PUSH(stream, GFX_OP_HL_DRAW, second) != GFX_OK || PUSH(stream, GFX_OP_HL_PASS_END, end) != GFX_OK || PUSH(stream, GFX_OP_LL_FRAME_END, frame) != GFX_OK)
		return stream->stream.error;
	return GFX_OK;
}

int main(void)
{
	uint8_t                input_bytes[1024];
	uint8_t                output_bytes[1024];
	gfx_tier1_stream_t     input  = { .stream = { .bytes = { .buf = input_bytes, .capacity = sizeof(input_bytes) } } };
	gfx_stream_t           output = { .bytes = { .buf = output_bytes, .capacity = sizeof(output_bytes) } };
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t  compiled;

	gfx_result_t recorded = record_frame(&input);
	if (recorded != GFX_OK) {
		fprintf(stderr, "recording failed: %d\n", recorded);
		return 1;
	}
	gfx_validation_result_t result = gfx_tier1_compile(input.stream.bytes.buf, input.stream.bytes.offset, &output, map, 32, &compiled);
	if (result.code != GFX_OK) {
		fprintf(stderr, "compile failed: code=%d input_offset=%" PRIu32 " opcode=0x%02x\n", result.code, result.offset, result.opcode);
		return 1;
	}
	print_stream("Recorded Tier 1 input:", input.stream.bytes.buf, input.stream.bytes.offset);
	print_stream("Compiled Tier 2 output (validated; not executed):", compiled.bytes, compiled.size);
	puts("Source map:");
	for (uint32_t i = 0; i < compiled.map_count; i++)
		printf("  output=%" PRIu32 " -> input=%" PRIu32 " %s\n", map[i].output_offset, map[i].input_offset, opcode_name(map[i].input_opcode));
	return 0;
}
