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
	uint32_t         attrs_data_id;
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
	TRANSPARENT_PIPELINE_ID = 2
};

enum {
	ATTRS_DATA_ID = 1,
	RED_DATA_ID,
	BLUE_DATA_ID
};

static gfx_result_t record_frame(gfx_bytebuf_t *stream)
{
	gfx_result_t            append_result;
	cmd_frame_t             frame         = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN, .byte_size = sizeof(frame)}, .window_id = WINDOW_ID};
	demo_pass_t             pass          = {.pass_id = MAIN_PASS_ID, .pass_order = 0, .color_tex_id = SWAPCHAIN_ID, .clear_rgba = {0.08f, 0.1f, 0.15f, 1.0f}};
	const gfx_vertex_attr_t color_attrs[] = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)},
	{.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	demo_vertex_layout_t    color_layout  = {.layout_id = COLOR_LAYOUT_ID, .stride = sizeof(vertex_t), .attr_count = sizeof(color_attrs) / sizeof(color_attrs[0]), .attrs_data_id = ATTRS_DATA_ID};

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

	cmd_frame_t frame_end       = frame;
	frame_end.header.opcode     = GFX_OP_LL_FRAME_END;
	cmd_data_t attrs_data       = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + sizeof(color_attrs)}, .id = ATTRS_DATA_ID, .size = sizeof(color_attrs)};
	cmd_data_t red_raw          = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + sizeof(red)}, .id = RED_DATA_ID, .size = sizeof(red)};
	cmd_data_t blue_raw         = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + sizeof(blue)}, .id = BLUE_DATA_ID, .size = sizeof(blue)};
	pass.header                 = (gfx_cmd_header_t){.opcode = DEMO_OP_HL_PASS_DEFINE, .byte_size = sizeof(pass)};
	color_layout.header         = (gfx_cmd_header_t){.opcode = DEMO_OP_HL_CREATE_VERTEX_LAYOUT, .byte_size = sizeof(color_layout)};
	opaque_pipeline.header      = (gfx_cmd_header_t){.opcode = DEMO_OP_HL_PIPELINE_CREATE, .byte_size = sizeof(opaque_pipeline)};
	transparent_pipeline.header = opaque_pipeline.header;
	red_data.header             = (gfx_cmd_header_t){.opcode = DEMO_OP_HL_DATA_DEFINE, .byte_size = sizeof(red_data)};
	blue_data.header            = red_data.header;
	opaque_draw.header          = (gfx_cmd_header_t){.opcode = DEMO_OP_HL_DRAW_PACKET, .byte_size = sizeof(opaque_draw)};
	near_draw.header            = opaque_draw.header;
	far_draw.header             = opaque_draw.header;
	ordered_draw.header         = opaque_draw.header;
	const uint8_t padding[3]    = {0};

	if ((append_result = gfx_bytebuf_append(stream, &attrs_data, sizeof(attrs_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, color_attrs, sizeof(color_attrs))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (attrs_data.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &color_layout, sizeof(color_layout))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &opaque_pipeline, sizeof(opaque_pipeline))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &transparent_pipeline, sizeof(transparent_pipeline))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &frame, sizeof(frame))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &pass, sizeof(pass))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &red_raw, sizeof(red_raw))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, red, sizeof(red))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (red_raw.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &red_data, sizeof(red_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &opaque_draw, sizeof(opaque_draw))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &blue_raw, sizeof(blue_raw))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, blue, sizeof(blue))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (blue_raw.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &blue_data, sizeof(blue_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &near_draw, sizeof(near_draw))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &far_draw, sizeof(far_draw))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &ordered_draw, sizeof(ordered_draw))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &frame_end, sizeof(frame_end))) != GFX_OK) {
		stream->offset = 0;
		return append_result;
	}
	return GFX_OK;
}

static bool find_data(const gfx_bytebuf_t *stream, uint32_t id, const uint8_t **bytes, uint32_t *size)
{
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream->buf, stream->offset);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_LL_DATA) {
			cmd_data_t data;
			memcpy(&data, cmd.bytes, sizeof(data));
			if (data.id == id) {
				*bytes = cmd.bytes + sizeof(data);
				*size  = data.size;
				return true;
			}
		}
	}
	return false;
}

static int print_stream(const gfx_bytebuf_t *stream)
{
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream->buf, stream->offset);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		uint32_t         offset = cmd.offset;
		gfx_cmd_header_t header = cmd.header;
		switch (header.opcode) {
		case DEMO_OP_HL_CREATE_VERTEX_LAYOUT: {
			demo_vertex_layout_t layout;
			memcpy(&layout, stream->buf + offset, sizeof(layout));
			const uint8_t *attrs_bytes;
			uint32_t       attrs_size;
			if (!find_data(stream, layout.attrs_data_id, &attrs_bytes, &attrs_size) || attrs_size != layout.attr_count * sizeof(gfx_vertex_attr_t)) {
				fprintf(stderr, "missing or invalid attribute data ID %" PRIu32 "\n", layout.attrs_data_id);
				return 1;
			}
			printf("%04" PRIu32 "  HL_CREATE_VERTEX_LAYOUT layout=%" PRIu32 " stride=%" PRIu32 " attributes=%" PRIu32 "\n", offset, layout.layout_id, layout.stride,
			layout.attr_count);
			for (uint32_t i = 0; i < layout.attr_count; i++) {
				gfx_vertex_attr_t attr;
				memcpy(&attr, attrs_bytes + i * sizeof(attr), sizeof(attr));
				printf("      attribute location=%u format=%u offset=%u\n", attr.location, attr.format, attr.offset);
			}
			break;
		}
		case DEMO_OP_HL_PIPELINE_CREATE: {
			demo_pipeline_t pipeline;
			memcpy(&pipeline, stream->buf + offset, sizeof(pipeline));
			printf("%04" PRIu32 "  HL_PIPELINE_CREATE pipeline=%" PRIu32 " layout=%" PRIu32 " vs=%" PRIu32 " fs=%" PRIu32 " window=%" PRIu32
			       " topology=%u cull=%u depth=%u blend=%u\n",
			offset, pipeline.pipeline_id, pipeline.layout_id, pipeline.vs_id, pipeline.fs_id, pipeline.target_window_id, pipeline.topology, pipeline.cull_mode,
			pipeline.depth_test, pipeline.blend_mode);
			break;
		}
		case GFX_OP_LL_FRAME_BEGIN:
		case GFX_OP_LL_FRAME_END: {
			cmd_frame_t frame;
			memcpy(&frame, stream->buf + offset, sizeof(frame));
			printf("%04" PRIu32 "  %s window=%" PRIu32 "\n", offset, header.opcode == GFX_OP_LL_FRAME_BEGIN ? "FRAME_BEGIN" : "FRAME_END", frame.window_id);
			break;
		}
		case DEMO_OP_HL_PASS_DEFINE: {
			demo_pass_t pass;
			memcpy(&pass, stream->buf + offset, sizeof(pass));
			printf("%04" PRIu32 "  HL_PASS_DEFINE pass=%" PRIu32 " order=%" PRIu32 " target=%" PRIu32 " clear=(%.2f, %.2f, %.2f, %.2f)\n", offset, pass.pass_id, pass.pass_order,
			pass.color_tex_id, pass.clear_rgba[0], pass.clear_rgba[1], pass.clear_rgba[2], pass.clear_rgba[3]);
			break;
		}
		case DEMO_OP_HL_DATA_DEFINE: {
			demo_data_t data;
			vertex_t    first_vertex;
			memcpy(&data, stream->buf + offset, sizeof(data));
			const uint8_t *data_bytes;
			uint32_t       data_size;
			if (!find_data(stream, data.data_id, &data_bytes, &data_size) || data_size != data.data_size || data_size < sizeof(first_vertex)) {
				fprintf(stderr, "missing or invalid vertex data ID %" PRIu32 "\n", data.data_id);
				return 1;
			}
			memcpy(&first_vertex, data_bytes, sizeof(first_vertex));
			printf("%04" PRIu32 "  HL_DATA_DEFINE data=%" PRIu32 " layout=%" PRIu32 " elements=%" PRIu32 " bytes=%" PRIu32 " first_color=(%.1f, %.1f, %.1f)\n", offset,
			data.data_id, data.layout_id, data.element_count, data.data_size, first_vertex.color[0], first_vertex.color[1], first_vertex.color[2]);
			break;
		}
		case GFX_OP_LL_DATA:
			break;
		case DEMO_OP_HL_DRAW_PACKET: {
			demo_draw_t draw;
			const char *category;
			memcpy(&draw, stream->buf + offset, sizeof(draw));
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
	uint8_t          bytes[1024];
	gfx_bytebuf_t    stream = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_data_entry_t entries[4];
	gfx_data_table_t table  = {.entries = entries, .capacity = sizeof(entries) / sizeof(entries[0])};
	gfx_result_t     result = record_frame(&stream);
	if (result != GFX_OK) {
		fprintf(stderr, "recording failed: %d\n", result);
		return 1;
	}

	puts("Proposed high-level setup and frame (submission order; no rendering):");
	if (print_stream(&stream))
		return 1;

	gfx_validation_result_t validation = gfx_validate_stream(stream.buf, stream.offset, table);
	if (validation.code != GFX_ERROR_UNSUPPORTED_OPCODE || validation.opcode != DEMO_OP_HL_CREATE_VERTEX_LAYOUT) {
		fprintf(stderr, "unexpected validation result: code=%d offset=%" PRIu32 " opcode=%u\n", validation.code, validation.offset, validation.opcode);
		return 1;
	}
	printf("Tier 2 validator: high-level opcode 0x%02x unsupported at offset %" PRIu32 " (expected)\n", validation.opcode, validation.offset);
	return 0;
}
