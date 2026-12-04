#ifndef GFX_TEST_FIXTURE_H
#define GFX_TEST_FIXTURE_H

#include <gfx/gfx_stream.h>
#include "gfx_test_data.h"

#include <stddef.h>
#include <string.h>

#include "gfx_test_shaders.h"

enum {
	WINDOW_ID = 1,
	SWAPCHAIN_ID,
	BUFFER_ID,
	VS_ID,
	FS_ID,
	PIPELINE_ID
};

typedef struct {
	float position[2];
	float color[3];
} vertex_t;

static const vertex_t vertices[] = {{{0.0f, -0.75f}, {1.0f, 0.0f, 0.0f}}, {{0.75f, 0.75f}, {0.0f, 1.0f, 0.0f}}, {{-0.75f, 0.75f}, {0.0f, 0.0f, 1.0f}}};

static const vertex_t baseline_vertices[] = {
{{-0.8f, -0.8f}, {1, 0, 0}}, {{0.8f, -0.8f}, {1, 0, 0}}, {{0.0f, 0.8f}, {1, 0, 0}},
{{-0.8f, -0.8f}, {0, 0, 1}}, {{0.8f, -0.8f}, {0, 0, 1}}, {{0.0f, 0.8f}, {0, 0, 1}}
};

static gfx_result_t shader(gfx_bytebuf_t *stream, gfx_handle_t id, uint8_t stage, const unsigned char *code, uint32_t size)
{
	static const char entry[] = "main";
	cmd_shader_create_t cmd = {.header = {GFX_OP_LL_SHADER_CREATE, 0, sizeof(cmd)}, .shader_id = id, .stage = stage, .format = GFX_SHADER_SPIRV};
	gfx_result_t result = test_data_append(stream, code, size, &cmd.code_data_id);
	if (result != GFX_OK)
		return result;
	result = test_data_append(stream, entry, sizeof(entry) - 1, &cmd.entrypoint_data_id);
	if (result != GFX_OK)
		return result;
	return gfx_bytebuf_append(stream, &cmd, sizeof(cmd));
}


static gfx_result_t record_baseline_setup(gfx_bytebuf_t *stream)
{
	gfx_result_t append_result;
	static const char       title[] = "gfx baseline conformance";
	cmd_window_create_t     window = {.window_id = WINDOW_ID, .swapchain_tex_id = SWAPCHAIN_ID, .width = 64, .height = 64, .present_mode = GFX_PRESENT_VSYNC};
	cmd_buffer_create_t     buffer = {.buffer_id = BUFFER_ID, .size_bytes = 4096, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t     upload = {.buffer_id = BUFFER_ID};
	cmd_pipeline_create_t   pipeline = {.pipeline_id = PIPELINE_ID, .vs_id = VS_ID, .fs_id = FS_ID, .target_window_id = WINDOW_ID, .vertex_stride = sizeof(vertex_t), .attr_count = 2, .topology = GFX_TOPOLOGY_TRIANGLES, .cull_mode = GFX_CULL_NONE, .depth_test = GFX_DEPTH_OFF, .blend_mode = GFX_BLEND_OPAQUE};
	static const gfx_vertex_attr_t attrs[] = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)}, {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	window.header = (gfx_cmd_header_t){GFX_OP_LL_WINDOW_CREATE, 0, sizeof(window)};
	buffer.header = (gfx_cmd_header_t){GFX_OP_LL_BUFFER_CREATE, 0, sizeof(buffer)};
	upload.header = (gfx_cmd_header_t){GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(upload)};
	if ((append_result = test_data_append(stream, title, sizeof(title) - 1, &window.title_data_id)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &window, sizeof(window))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &buffer, sizeof(buffer))) != GFX_OK ||
	    (append_result = test_data_append(stream, baseline_vertices, sizeof(baseline_vertices), &upload.data_id)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &upload, sizeof(upload))) != GFX_OK)
		return append_result;
	gfx_result_t result = shader(stream, VS_ID, GFX_STAGE_VERTEX, triangle_vertex_spv, triangle_vertex_spv_len);
	if (result != GFX_OK)
		return result;
	result = shader(stream, FS_ID, GFX_STAGE_FRAGMENT, triangle_fragment_spv, triangle_fragment_spv_len);
	if (result != GFX_OK)
		return result;
	result = test_data_append(stream, attrs, sizeof(attrs), &pipeline.attrs_data_id);
	if (result != GFX_OK)
		return result;
	pipeline.header = (gfx_cmd_header_t){GFX_OP_LL_PIPELINE_CREATE, 0, sizeof(pipeline)};
	return gfx_bytebuf_append(stream, &pipeline, sizeof(pipeline));
}

static gfx_result_t record_setup(gfx_bytebuf_t *stream)
{
	gfx_result_t append_result;
	static const char       title[]  = "gfx SDL3 GPU tests";
	cmd_window_create_t     window   = {.window_id = WINDOW_ID, .swapchain_tex_id = SWAPCHAIN_ID, .width = 800, .height = 600, .present_mode = GFX_PRESENT_VSYNC, .window_flags = GFX_WINDOW_RESIZABLE | GFX_WINDOW_HIGH_DPI};
	cmd_buffer_create_t     buffer   = {.buffer_id = BUFFER_ID, .size_bytes = sizeof(vertices), .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t     upload   = {.buffer_id = BUFFER_ID};
	cmd_pipeline_create_t   pipeline = {.pipeline_id = PIPELINE_ID, .vs_id = VS_ID, .fs_id = FS_ID, .target_window_id = WINDOW_ID, .vertex_stride = sizeof(vertex_t), .attr_count = 2, .topology = GFX_TOPOLOGY_TRIANGLES, .cull_mode = GFX_CULL_NONE, .depth_test = GFX_DEPTH_OFF, .blend_mode = GFX_BLEND_OPAQUE};
	static const gfx_vertex_attr_t attrs[] = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)}, {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	window.header = (gfx_cmd_header_t){GFX_OP_LL_WINDOW_CREATE, 0, sizeof(window)};
	buffer.header = (gfx_cmd_header_t){GFX_OP_LL_BUFFER_CREATE, 0, sizeof(buffer)};
	upload.header = (gfx_cmd_header_t){GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(upload)};
	if ((append_result = test_data_append(stream, title, sizeof(title) - 1, &window.title_data_id)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &window, sizeof(window))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &buffer, sizeof(buffer))) != GFX_OK ||
	    (append_result = test_data_append(stream, vertices, sizeof(vertices), &upload.data_id)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &upload, sizeof(upload))) != GFX_OK)
		return append_result;
	gfx_result_t result = shader(stream, VS_ID, GFX_STAGE_VERTEX, triangle_vertex_spv, triangle_vertex_spv_len);
	if (result != GFX_OK)
		return result;
	result = shader(stream, FS_ID, GFX_STAGE_FRAGMENT, triangle_fragment_spv, triangle_fragment_spv_len);
	if (result != GFX_OK)
		return result;
	result = test_data_append(stream, attrs, sizeof(attrs), &pipeline.attrs_data_id);
	if (result != GFX_OK)
		return result;
	pipeline.header = (gfx_cmd_header_t){GFX_OP_LL_PIPELINE_CREATE, 0, sizeof(pipeline)};
	return gfx_bytebuf_append(stream, &pipeline, sizeof(pipeline));
}

static gfx_result_t record_frame(gfx_bytebuf_t *stream)
{
	gfx_result_t append_result;
	cmd_frame_t         frame    = {.window_id = WINDOW_ID};
	cmd_pass_begin_t    pass     = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR, .clear_rgba = {0.08f, 0.1f, 0.15f, 1.0f}};
	cmd_bind_pipeline_t pipeline = {.pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t  buffer   = {.buffer_id = BUFFER_ID};
	cmd_draw_t          draw     = {.vertex_count = 3};
	gfx_cmd_header_t    end      = {0};
	if ((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (append_result = (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(stream, &frame, sizeof(frame))))) != GFX_OK || (pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (append_result = (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(stream, &pass, sizeof(pass))))) != GFX_OK || (pipeline.header.opcode = GFX_OP_LL_BIND_PIPELINE, (append_result = (pipeline.header.byte_size = sizeof(pipeline), gfx_bytebuf_append(stream, &pipeline, sizeof(pipeline))))) != GFX_OK || (buffer.header.opcode = GFX_OP_LL_BIND_VBUFFER, (append_result = (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(stream, &buffer, sizeof(buffer))))) != GFX_OK || (draw.header.opcode = GFX_OP_LL_DRAW, (append_result = (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(stream, &draw, sizeof(draw))))) != GFX_OK || (end.opcode = GFX_OP_LL_PASS_END, (append_result = (end.byte_size = sizeof(end), gfx_bytebuf_append(stream, &end, sizeof(end))))) != GFX_OK || (frame.header.opcode = GFX_OP_LL_FRAME_END, (append_result = (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(stream, &frame, sizeof(frame))))) != GFX_OK)
		return append_result;
	return GFX_OK;
}

static gfx_result_t record_teardown(gfx_bytebuf_t *stream)
{
	gfx_result_t append_result;
	cmd_pipeline_destroy_t pipeline = {.pipeline_id = PIPELINE_ID};
	cmd_shader_destroy_t   vs = {.shader_id = VS_ID}, fs = {.shader_id = FS_ID};
	cmd_buffer_destroy_t   buffer = {.buffer_id = BUFFER_ID};
	cmd_window_destroy_t   window = {.window_id = WINDOW_ID};
	if ((pipeline.header.opcode = GFX_OP_LL_PIPELINE_DESTROY, (append_result = (pipeline.header.byte_size = sizeof(pipeline), gfx_bytebuf_append(stream, &pipeline, sizeof(pipeline))))) != GFX_OK || (vs.header.opcode = GFX_OP_LL_SHADER_DESTROY, (append_result = (vs.header.byte_size = sizeof(vs), gfx_bytebuf_append(stream, &vs, sizeof(vs))))) != GFX_OK || (fs.header.opcode = GFX_OP_LL_SHADER_DESTROY, (append_result = (fs.header.byte_size = sizeof(fs), gfx_bytebuf_append(stream, &fs, sizeof(fs))))) != GFX_OK || (buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, (append_result = (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(stream, &buffer, sizeof(buffer))))) != GFX_OK || (window.header.opcode = GFX_OP_LL_WINDOW_DESTROY, (append_result = (window.header.byte_size = sizeof(window), gfx_bytebuf_append(stream, &window, sizeof(window))))) != GFX_OK)
		return append_result;
	return GFX_OK;
}

#endif
