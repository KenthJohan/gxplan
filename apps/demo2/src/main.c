#include <gfx/gfx_stream.h>

#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Demo-local proposals, not gfx API or adopted opcode assignments. */
typedef enum {
	DEMO_OP_HL_PASS_DEFINE = GFX_OP_TIER1_MIN,
	DEMO_OP_HL_DATA_DEFINE,
	DEMO_OP_HL_DRAW_PACKET,
	DEMO_OP_HL_CREATE_VERTEX_LAYOUT,
	DEMO_OP_HL_PIPELINE_CREATE
} demo_opcode_t;

typedef enum {
	DEMO_DRAW_ORDERED = 0,
	DEMO_DRAW_OPAQUE,
	DEMO_DRAW_TRANSPARENT
} demo_draw_category_t;

typedef struct {
	gfx_cmd_header_t header;
	uint32_t         pass_id;
	uint32_t         pass_order;
	gfx_handle_t     color_tex_id;
	float            clear_rgba[4];
} demo_pass_t;

typedef struct {
	gfx_cmd_header_t header;
	uint32_t         layout_id;
	uint32_t         stride;
	uint32_t         attr_count;
} demo_vertex_layout_t;

typedef struct {
	gfx_cmd_header_t header;
	gfx_handle_t     pipeline_id;
	uint32_t         layout_id;
	gfx_handle_t     vs_id;
	gfx_handle_t     fs_id;
	gfx_handle_t     target_window_id;
	uint8_t          topology;
	uint8_t          cull_mode;
	uint8_t          depth_test;
	uint8_t          blend_mode;
} demo_pipeline_t;

typedef struct {
	gfx_cmd_header_t header;
	uint32_t         data_id;
	uint32_t         layout_id;
	uint32_t         element_count;
	uint32_t         data_size;
} demo_data_t;

typedef struct {
	gfx_cmd_header_t header;
	uint32_t         pass_id;
	gfx_handle_t     pipeline_id;
	uint32_t         data_id;
	uint32_t         category;
	uint32_t         depth_key;
} demo_draw_t;

typedef struct {
	float position[2];
	float color[3];
} vertex_t;

enum {
	WINDOW_ID               = 1,
	SWAPCHAIN_ID            = 1,
	MAIN_PASS_ID            = 1,
	COLOR_LAYOUT_ID         = 1,
	VERTEX_SHADER_ID        = 1,
	FRAGMENT_SHADER_ID      = 2,
	OPAQUE_PIPELINE_ID      = 1,
	TRANSPARENT_PIPELINE_ID = 2,
	RED_DATA_ID             = 1,
	BLUE_DATA_ID            = 2
};

#define RECORD_LL(command) \
	&(const gfx_stream_record_t) { .cmd = &(command), .cmd_size = sizeof(command) }
#define RECORD_HL(command) \
	&(const gfx_stream_record_t) { .cmd = &(command), .cmd_size = sizeof(command), .unsafe = true }
#define RECORD_HL_PAYLOAD(command, payload) \
	&(const gfx_stream_record_t) { .cmd = &(command), .cmd_size = sizeof(command), .extra = (payload), .extra_size = sizeof(payload), .unsafe = true }

static gfx_result_t record_frame(gfx_stream_t *stream)
{
	cmd_frame_t             frame         = {.window_id = WINDOW_ID};
	demo_pass_t             pass          = {.pass_id = MAIN_PASS_ID, .pass_order = 0, .color_tex_id = SWAPCHAIN_ID, .clear_rgba = {0.08f, 0.1f, 0.15f, 1.0f}};
	const gfx_vertex_attr_t color_attrs[] = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)},
	{.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	demo_vertex_layout_t    color_layout  = {.layout_id = COLOR_LAYOUT_ID, .stride = sizeof(vertex_t), .attr_count = sizeof(color_attrs) / sizeof(color_attrs[0])};

	demo_pipeline_t opaque_pipeline = {.pipeline_id = OPAQUE_PIPELINE_ID,
	.layout_id                                      = COLOR_LAYOUT_ID,
	.vs_id                                          = VERTEX_SHADER_ID,
	.fs_id                                          = FRAGMENT_SHADER_ID,
	.target_window_id                               = WINDOW_ID,
	.topology                                       = GFX_TOPOLOGY_TRIANGLES,
	.cull_mode                                      = GFX_CULL_NONE,
	.depth_test                                     = GFX_DEPTH_OFF,
	.blend_mode                                     = GFX_BLEND_OPAQUE};

	demo_pipeline_t transparent_pipeline = {.pipeline_id = TRANSPARENT_PIPELINE_ID,
	.layout_id                                           = COLOR_LAYOUT_ID,
	.vs_id                                               = VERTEX_SHADER_ID,
	.fs_id                                               = FRAGMENT_SHADER_ID,
	.target_window_id                                    = WINDOW_ID,
	.topology                                            = GFX_TOPOLOGY_TRIANGLES,
	.cull_mode                                           = GFX_CULL_NONE,
	.depth_test                                          = GFX_DEPTH_OFF,
	.blend_mode                                          = GFX_BLEND_ALPHA};

	// clang-format off
	const vertex_t red[] = {
		{ { -0.8f, -0.5f }, { 1.0f, 0.0f, 0.0f } },
		{ { -0.1f, -0.5f }, { 1.0f, 0.0f, 0.0f } },
		{ { -0.45f, 0.5f }, { 1.0f, 0.0f, 0.0f } }
	};

	const vertex_t blue[] = {
		{ { 0.1f, -0.5f }, { 0.0f, 0.0f, 1.0f } },
		{ { 0.8f, -0.5f }, { 0.0f, 0.0f, 1.0f } },
		{ { 0.45f, 0.5f }, { 0.0f, 0.0f, 1.0f } }
	};
	// clang-format on

	demo_data_t red_data     = {.data_id = RED_DATA_ID, .layout_id = COLOR_LAYOUT_ID, .element_count = sizeof(red) / sizeof(red[0]), .data_size = sizeof(red)};
	demo_data_t blue_data    = {.data_id = BLUE_DATA_ID, .layout_id = COLOR_LAYOUT_ID, .element_count = sizeof(blue) / sizeof(blue[0]), .data_size = sizeof(blue)};
	demo_draw_t opaque_draw  = {.pass_id = MAIN_PASS_ID, .pipeline_id = OPAQUE_PIPELINE_ID, .data_id = RED_DATA_ID, .category = DEMO_DRAW_OPAQUE};
	demo_draw_t near_draw    = {.pass_id = MAIN_PASS_ID, .pipeline_id = TRANSPARENT_PIPELINE_ID, .data_id = BLUE_DATA_ID, .category = DEMO_DRAW_TRANSPARENT, .depth_key = 10};
	demo_draw_t far_draw     = {.pass_id = MAIN_PASS_ID, .pipeline_id = TRANSPARENT_PIPELINE_ID, .data_id = BLUE_DATA_ID, .category = DEMO_DRAW_TRANSPARENT, .depth_key = 20};
	demo_draw_t ordered_draw = {.pass_id = MAIN_PASS_ID, .pipeline_id = OPAQUE_PIPELINE_ID, .data_id = RED_DATA_ID, .category = DEMO_DRAW_ORDERED};

	frame.header.opcode = GFX_OP_LL_FRAME_BEGIN;
	cmd_frame_t frame_end = frame;
	frame_end.header.opcode = GFX_OP_LL_FRAME_END;
	pass.header.opcode = DEMO_OP_HL_PASS_DEFINE;
	color_layout.header.opcode = DEMO_OP_HL_CREATE_VERTEX_LAYOUT;
	opaque_pipeline.header.opcode = transparent_pipeline.header.opcode = DEMO_OP_HL_PIPELINE_CREATE;
	red_data.header.opcode = blue_data.header.opcode = DEMO_OP_HL_DATA_DEFINE;
	opaque_draw.header.opcode = near_draw.header.opcode = far_draw.header.opcode = ordered_draw.header.opcode = DEMO_OP_HL_DRAW_PACKET;

	const gfx_stream_record_t *records[] = {
	RECORD_HL_PAYLOAD(color_layout, color_attrs),
	RECORD_HL(opaque_pipeline),
	RECORD_HL(transparent_pipeline),
	RECORD_LL(frame),
	RECORD_HL(pass),
	RECORD_HL_PAYLOAD(red_data, red),
	RECORD_HL(opaque_draw),
	RECORD_HL_PAYLOAD(blue_data, blue),
	RECORD_HL(near_draw),
	RECORD_HL(far_draw),
	RECORD_HL(ordered_draw),
	RECORD_LL(frame_end),
	};
	return gfx_stream_pushv(stream, records, sizeof(records) / sizeof(records[0]));
}

static int print_stream(const gfx_stream_t *stream)
{
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream->bytes.buf, stream->bytes.offset);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		uint32_t         offset = cmd.offset;
		gfx_cmd_header_t header = cmd.header;
		switch (header.opcode) {
		case DEMO_OP_HL_CREATE_VERTEX_LAYOUT: {
			demo_vertex_layout_t layout;
			memcpy(&layout, stream->bytes.buf + offset, sizeof(layout));
			printf("%04" PRIu32 "  HL_CREATE_VERTEX_LAYOUT layout=%" PRIu32 " stride=%" PRIu32 " attributes=%" PRIu32 "\n", offset, layout.layout_id, layout.stride,
			layout.attr_count);
			for (uint32_t i = 0; i < layout.attr_count; i++) {
				gfx_vertex_attr_t attr;
				memcpy(&attr, stream->bytes.buf + offset + sizeof(layout) + i * sizeof(attr), sizeof(attr));
				printf("      attribute location=%u format=%u offset=%u\n", attr.location, attr.format, attr.offset);
			}
			break;
		}
		case DEMO_OP_HL_PIPELINE_CREATE: {
			demo_pipeline_t pipeline;
			memcpy(&pipeline, stream->bytes.buf + offset, sizeof(pipeline));
			printf("%04" PRIu32 "  HL_PIPELINE_CREATE pipeline=%" PRIu32 " layout=%" PRIu32 " vs=%" PRIu32 " fs=%" PRIu32 " window=%" PRIu32
			       " topology=%u cull=%u depth=%u blend=%u\n",
			offset, pipeline.pipeline_id, pipeline.layout_id, pipeline.vs_id, pipeline.fs_id, pipeline.target_window_id, pipeline.topology, pipeline.cull_mode,
			pipeline.depth_test, pipeline.blend_mode);
			break;
		}
		case GFX_OP_LL_FRAME_BEGIN:
		case GFX_OP_LL_FRAME_END: {
			cmd_frame_t frame;
			memcpy(&frame, stream->bytes.buf + offset, sizeof(frame));
			printf("%04" PRIu32 "  %s window=%" PRIu32 "\n", offset, header.opcode == GFX_OP_LL_FRAME_BEGIN ? "FRAME_BEGIN" : "FRAME_END", frame.window_id);
			break;
		}
		case DEMO_OP_HL_PASS_DEFINE: {
			demo_pass_t pass;
			memcpy(&pass, stream->bytes.buf + offset, sizeof(pass));
			printf("%04" PRIu32 "  HL_PASS_DEFINE pass=%" PRIu32 " order=%" PRIu32 " target=%" PRIu32 " clear=(%.2f, %.2f, %.2f, %.2f)\n", offset, pass.pass_id, pass.pass_order,
			pass.color_tex_id, pass.clear_rgba[0], pass.clear_rgba[1], pass.clear_rgba[2], pass.clear_rgba[3]);
			break;
		}
		case DEMO_OP_HL_DATA_DEFINE: {
			demo_data_t data;
			vertex_t    first_vertex;
			memcpy(&data, stream->bytes.buf + offset, sizeof(data));
			memcpy(&first_vertex, stream->bytes.buf + offset + sizeof(data), sizeof(first_vertex));
			printf("%04" PRIu32 "  HL_DATA_DEFINE data=%" PRIu32 " layout=%" PRIu32 " elements=%" PRIu32 " bytes=%" PRIu32 " first_color=(%.1f, %.1f, %.1f)\n", offset,
			data.data_id, data.layout_id, data.element_count, data.data_size, first_vertex.color[0], first_vertex.color[1], first_vertex.color[2]);
			break;
		}
		case DEMO_OP_HL_DRAW_PACKET: {
			demo_draw_t draw;
			const char *category;
			memcpy(&draw, stream->bytes.buf + offset, sizeof(draw));
			switch (draw.category) {
			case DEMO_DRAW_ORDERED:
				category = "ordered";
				break;
			case DEMO_DRAW_OPAQUE:
				category = "opaque";
				break;
			case DEMO_DRAW_TRANSPARENT:
				category = "transparent";
				break;
			default:
				fprintf(stderr, "unexpected draw category %" PRIu32 " at offset %" PRIu32 "\n", draw.category, offset);
				return 1;
			}
			printf(
			"%04" PRIu32 "  HL_DRAW_PACKET pass=%" PRIu32 " pipeline=%" PRIu32 " data=%" PRIu32 " category=%s", offset, draw.pass_id, draw.pipeline_id, draw.data_id, category);
			if (draw.category == DEMO_DRAW_TRANSPARENT)
				printf(" depth_key=%" PRIu32, draw.depth_key);
			putchar('\n');
			break;
		}
		default:
			fprintf(stderr, "unexpected demo opcode %u at offset %" PRIu32 "\n", header.opcode, offset);
			return 1;
		}
	}
	if (iter.result.code != GFX_OK) {
		fprintf(stderr, "invalid stream: code=%d offset=%" PRIu32 " opcode=%u\n", iter.result.code, iter.result.offset, iter.result.opcode);
		return 1;
	}
	return 0;
}

int main(void)
{
	uint8_t      bytes[1024];
	gfx_stream_t stream = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_result_t result = record_frame(&stream);
	if (result != GFX_OK) {
		fprintf(stderr, "recording failed: %d\n", result);
		return 1;
	}

	puts("Proposed high-level setup and frame (submission order; no rendering):");
	if (print_stream(&stream))
		return 1;

	gfx_validation_result_t validation = gfx_validate_stream(stream.bytes.buf, stream.bytes.offset);
	if (validation.code != GFX_ERROR_UNSUPPORTED_OPCODE || validation.opcode != DEMO_OP_HL_CREATE_VERTEX_LAYOUT || validation.offset != 0) {
		fprintf(stderr, "unexpected validation result: code=%d offset=%" PRIu32 " opcode=%u\n", validation.code, validation.offset, validation.opcode);
		return 1;
	}
	printf("Tier 2 validator: high-level opcode 0x%02x unsupported at offset %" PRIu32 " (expected)\n", validation.opcode, validation.offset);
	return 0;
}
