#include <gfx/gfx_tier1.h>

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static const char *opcode_name(uint16_t opcode)
{
	switch (opcode) {
	case GFX_OP_HL_PASS_DEFINE:
		return "HL_PASS_DEFINE";
	case GFX_OP_HL_DRAW_PACKET:
		return "HL_DRAW_PACKET";
	case GFX_OP_HL_FRAME_SUBMIT_ALL:
		return "HL_FRAME_SUBMIT_ALL";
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

static gfx_result_t record_frame(gfx_bytebuf_t *stream)
{
	gfx_result_t         append_result;
	gfx_hl_pass_define_t pass   = {.header = {.opcode = GFX_OP_HL_PASS_DEFINE, .byte_size = sizeof(pass)}, .pass_id = 10, .window_id = 1, .color_target = 2, .clear_rgba = {0.08f, 0.1f, 0.15f, 1.0f}};
	gfx_hl_pass_define_t other  = {.header = {.opcode = GFX_OP_HL_PASS_DEFINE, .byte_size = sizeof(other)}, .pass_id = 20, .window_id = 2, .color_target = 3, .clear_rgba = {0.1f, 0.2f, 0.3f, 1.0f}};
	gfx_hl_draw_packet_t first  = {.header = {.opcode = GFX_OP_HL_DRAW_PACKET, .byte_size = sizeof(first)}, .pass_id = 10, .pipeline_id = 10, .vertex_buffer_id = 20, .vertex_count = 3};
	gfx_hl_draw_packet_t second = {.header = {.opcode = GFX_OP_HL_DRAW_PACKET, .byte_size = sizeof(second)}, .pass_id = 20, .pipeline_id = 11, .vertex_buffer_id = 21, .vertex_count = 6};
	gfx_cmd_header_t     end    = {.opcode = GFX_OP_HL_FRAME_SUBMIT_ALL, .byte_size = sizeof(end)};
	if ((append_result = gfx_cmd_push(stream, &pass)) != GFX_OK ||
	    (append_result = gfx_cmd_push(stream, &first)) != GFX_OK ||
	    (append_result = gfx_cmd_push(stream, &other)) != GFX_OK ||
	    (append_result = gfx_cmd_push(stream, &second)) != GFX_OK ||
	    (append_result = gfx_cmd_push(stream, &first)) != GFX_OK ||
	    (append_result = gfx_cmd_push(stream, &end)) != GFX_OK) {
		stream->offset = 0;
		return append_result;
	}
	return GFX_OK;
}

static gfx_result_t record_pipeline_state(gfx_bytebuf_t *stream)
{
	cmd_data_t attributes = {
		.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(attributes)},
		.id = 1, .size = 0, .bytes = NULL
	};
	cmd_pipeline_create_t first = {
		.header = {.opcode = GFX_OP_LL_PIPELINE_CREATE, .byte_size = sizeof(first)},
		.pipeline_id = 10, .vertex_stride = 4, .attrs_data_id = 1
	};
	cmd_pipeline_create_t second = first;
	second.pipeline_id = 11;
	gfx_result_t result = gfx_cmd_push(stream, &attributes);
	if (result == GFX_OK)
		result = gfx_cmd_push(stream, &first);
	if (result == GFX_OK)
		result = gfx_cmd_push(stream, &second);
	return result;
}

int main(void)
{
	uint8_t                input_bytes[1024];
	uint8_t                output_bytes[1024];
	gfx_bytebuf_t          input  = {.buf = input_bytes, .capacity = sizeof(input_bytes)};
	gfx_bytebuf_t          output = {.buf = output_bytes, .capacity = sizeof(output_bytes)};
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t  compiled;
	gfx_data_entry_t       entries[2];
	gfx_data_table_t       table = {.entries = entries, .capacity = sizeof(entries) / sizeof(entries[0])};
	uint32_t               passes[2], draws[3];
	gfx_tier1_workspace_t  workspace = {.passes = passes, .pass_capacity = 2, .draws = draws, .draw_capacity = 3};
	gfx_tier1_pipeline_state_t pipelines[32], pipeline_staging[32];
	gfx_layout_id_t data_layout_ids[2];
	gfx_tier1_compiler_t compiler;
	if (gfx_tier1_compiler_init(&compiler, pipelines, pipeline_staging, 32, data_layout_ids, 2, 100, 1, 1) != GFX_OK) {
		fprintf(stderr, "compiler initialization failed\n");
		return 1;
	}
	if (record_pipeline_state(&input) != GFX_OK) {
		fprintf(stderr, "pipeline setup recording failed\n");
		return 1;
	}

	gfx_result_t recorded = record_frame(&input);
	if (recorded != GFX_OK) {
		fprintf(stderr, "recording failed: %d\n", recorded);
		return 1;
	}
	gfx_tier1_workspace_size_t required;
	gfx_validation_result_t    result = gfx_tier1_workspace_size(input.buf, input.offset, &required);
	if (result.code != GFX_OK || required.passes > workspace.pass_capacity || required.draws > workspace.draw_capacity) {
		fprintf(stderr, "workspace sizing failed: %d\n", result.code);
		return 1;
	}
	result = gfx_tier1_compile(input.buf, input.offset, &output, map, 32, &compiled, table, workspace, &compiler);
	if (result.code != GFX_OK) {
		fprintf(stderr, "compile failed: code=%d input_offset=%" PRIu32 " opcode=0x%02x\n", result.code, result.offset, result.opcode);
		return 1;
	}
	print_stream("Recorded Tier 1 input:", input.buf, input.offset);
	print_stream("Compiled Tier 2 output (validated; not executed):", compiled.bytes, compiled.size);
	puts("Source map:");
	for (uint32_t i = 0; i < compiled.map_count; i++)
		printf("  output=%" PRIu32 " -> input=%" PRIu32 " %s\n", map[i].output_offset, map[i].input_offset, opcode_name(map[i].input_opcode));
	return 0;
}
