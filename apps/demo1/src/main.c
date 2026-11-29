#include <gfx/gfx_backend_sdlgpu.h>
#include <gfx/gfx_stream.h>
#include "gfx_triangle_shaders.h"

#include <SDL3/SDL.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	WINDOW_ID = 1,
	SWAPCHAIN_ID,
	BUFFER_ID,
	VS_ID,
	FS_ID,
	PIPELINE_ID
};

enum {
	TITLE_DATA_ID = 1,
	VERTEX_DATA_ID,
	VS_CODE_DATA_ID,
	FS_CODE_DATA_ID,
	ENTRYPOINT_DATA_ID,
	ATTRS_DATA_ID
};

typedef struct {
	float position[2];
	float color[3];
} vertex_t;

static const vertex_t vertices[] = {{{0.0f, -0.75f}, {1.0f, 0.0f, 0.0f}}, {{0.75f, 0.75f}, {0.0f, 1.0f, 0.0f}}, {{-0.75f, 0.75f}, {0.0f, 0.0f, 1.0f}}};

static gfx_result_t record_setup(gfx_bytebuf_t *stream)
{
	gfx_result_t            append_result;
	const char              title[]      = "gxplan SDL3 GPU";
	const char              entry[]      = "main";
	cmd_data_t              title_data   = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + sizeof(title) - 1}, .id = TITLE_DATA_ID, .size = sizeof(title) - 1};
	cmd_window_create_t     window       = {.header = {.opcode = GFX_OP_LL_WINDOW_CREATE, .byte_size = sizeof(window)}, .window_id = WINDOW_ID, .swapchain_tex_id = SWAPCHAIN_ID, .width = 800, .height = 600, .present_mode = GFX_PRESENT_VSYNC, .window_flags = GFX_WINDOW_RESIZABLE | GFX_WINDOW_HIGH_DPI, .title_data_id = TITLE_DATA_ID};
	cmd_buffer_create_t     buffer       = {.header = {.opcode = GFX_OP_LL_BUFFER_CREATE, .byte_size = sizeof(buffer)}, .buffer_id = BUFFER_ID, .size_bytes = sizeof(vertices), .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t     upload       = {.header = {.opcode = GFX_OP_LL_BUFFER_UPLOAD, .byte_size = sizeof(upload)}, .buffer_id = BUFFER_ID, .data_id = VERTEX_DATA_ID};
	cmd_data_t              vertex_data  = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + sizeof(vertices)}, .id = VERTEX_DATA_ID, .size = sizeof(vertices)};
	cmd_data_t              vs_code_data = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + triangle_vertex_spv_len + ((4 - (triangle_vertex_spv_len & 3)) & 3)}, .id = VS_CODE_DATA_ID, .size = triangle_vertex_spv_len};
	cmd_data_t              fs_code_data = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + triangle_fragment_spv_len + ((4 - (triangle_fragment_spv_len & 3)) & 3)}, .id = FS_CODE_DATA_ID, .size = triangle_fragment_spv_len};
	cmd_data_t              entry_data   = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + sizeof(entry) - 1}, .id = ENTRYPOINT_DATA_ID, .size = sizeof(entry) - 1};
	const gfx_vertex_attr_t attrs[]      = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)}, {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	cmd_data_t              attrs_data   = {.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t) + sizeof(attrs)}, .id = ATTRS_DATA_ID, .size = sizeof(attrs)};
	cmd_shader_create_t     vs           = {.header = {.opcode = GFX_OP_LL_SHADER_CREATE, .byte_size = sizeof(vs)}, .shader_id = VS_ID, .stage = GFX_STAGE_VERTEX, .format = GFX_SHADER_SPIRV, .code_data_id = VS_CODE_DATA_ID, .entrypoint_data_id = ENTRYPOINT_DATA_ID};
	cmd_shader_create_t     fs           = {.header = {.opcode = GFX_OP_LL_SHADER_CREATE, .byte_size = sizeof(fs)}, .shader_id = FS_ID, .stage = GFX_STAGE_FRAGMENT, .format = GFX_SHADER_SPIRV, .code_data_id = FS_CODE_DATA_ID, .entrypoint_data_id = ENTRYPOINT_DATA_ID};
	cmd_pipeline_create_t   pipeline     = {.header = {.opcode = GFX_OP_LL_PIPELINE_CREATE, .byte_size = sizeof(pipeline)}, .pipeline_id = PIPELINE_ID, .vs_id = VS_ID, .fs_id = FS_ID, .target_window_id = WINDOW_ID, .vertex_stride = sizeof(vertex_t), .attr_count = 2, .topology = GFX_TOPOLOGY_TRIANGLES, .cull_mode = GFX_CULL_NONE, .depth_test = GFX_DEPTH_OFF, .blend_mode = GFX_BLEND_OPAQUE, .attrs_data_id = ATTRS_DATA_ID};
	const uint8_t           padding[3]   = {0};

	title_data.header.byte_size += (4 - (title_data.size & 3)) & 3;
	vertex_data.header.byte_size += (4 - (vertex_data.size & 3)) & 3;
	entry_data.header.byte_size += (4 - (entry_data.size & 3)) & 3;
	attrs_data.header.byte_size += (4 - (attrs_data.size & 3)) & 3;

	if ((append_result = gfx_bytebuf_append(stream, &title_data, sizeof(title_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, title, sizeof(title) - 1)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (title_data.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &window, sizeof(window))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &buffer, sizeof(buffer))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &vertex_data, sizeof(vertex_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, vertices, sizeof(vertices))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (vertex_data.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &upload, sizeof(upload))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &vs_code_data, sizeof(vs_code_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, triangle_vertex_spv, triangle_vertex_spv_len)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (vs_code_data.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &fs_code_data, sizeof(fs_code_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, triangle_fragment_spv, triangle_fragment_spv_len)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (fs_code_data.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &entry_data, sizeof(entry_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, entry, sizeof(entry) - 1)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (entry_data.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &vs, sizeof(vs))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &fs, sizeof(fs))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &attrs_data, sizeof(attrs_data))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, attrs, sizeof(attrs))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, padding, (4 - (attrs_data.size & 3)) & 3)) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &pipeline, sizeof(pipeline))) != GFX_OK)
		goto failed;
	return GFX_OK;

failed:
	stream->offset = 0;
	return append_result;
}

static gfx_result_t record_frame(gfx_bytebuf_t *stream)
{
	gfx_result_t        append_result;
	cmd_frame_t         frame     = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN, .byte_size = sizeof(frame)}, .window_id = WINDOW_ID};
	cmd_frame_t         frame_end = {.header = {.opcode = GFX_OP_LL_FRAME_END, .byte_size = sizeof(frame_end)}, .window_id = WINDOW_ID};
	cmd_pass_begin_t    pass      = {.header = {.opcode = GFX_OP_LL_PASS_BEGIN, .byte_size = sizeof(pass)}, .color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR, .clear_rgba = {0.08f, 0.1f, 0.15f, 1.0f}};
	cmd_bind_pipeline_t pipeline  = {.header = {.opcode = GFX_OP_LL_BIND_PIPELINE, .byte_size = sizeof(pipeline)}, .pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t  buffer    = {.header = {.opcode = GFX_OP_LL_BIND_VBUFFER, .byte_size = sizeof(buffer)}, .buffer_id = BUFFER_ID};
	cmd_draw_t          draw      = {.header = {.opcode = GFX_OP_LL_DRAW, .byte_size = sizeof(draw)}, .vertex_count = 3};
	gfx_cmd_header_t    end       = {.opcode = GFX_OP_LL_PASS_END, .byte_size = sizeof(end)};
	if ((append_result = gfx_bytebuf_append(stream, &frame, sizeof(frame))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &pass, sizeof(pass))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &pipeline, sizeof(pipeline))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &buffer, sizeof(buffer))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &draw, sizeof(draw))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &end, sizeof(end))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &frame_end, sizeof(frame_end))) != GFX_OK) {
		stream->offset = 0;
		return append_result;
	}
	return GFX_OK;
}

static gfx_result_t record_teardown(gfx_bytebuf_t *stream)
{
	gfx_result_t           append_result;
	cmd_pipeline_destroy_t pipeline = {.header = {.opcode = GFX_OP_LL_PIPELINE_DESTROY, .byte_size = sizeof(pipeline)}, .pipeline_id = PIPELINE_ID};
	cmd_shader_destroy_t   vs       = {.header = {.opcode = GFX_OP_LL_SHADER_DESTROY, .byte_size = sizeof(vs)}, .shader_id = VS_ID};
	cmd_shader_destroy_t   fs       = {.header = {.opcode = GFX_OP_LL_SHADER_DESTROY, .byte_size = sizeof(fs)}, .shader_id = FS_ID};
	cmd_buffer_destroy_t   buffer   = {.header = {.opcode = GFX_OP_LL_BUFFER_DESTROY, .byte_size = sizeof(buffer)}, .buffer_id = BUFFER_ID};
	cmd_window_destroy_t   window   = {.header = {.opcode = GFX_OP_LL_WINDOW_DESTROY, .byte_size = sizeof(window)}, .window_id = WINDOW_ID};
	if ((append_result = gfx_bytebuf_append(stream, &pipeline, sizeof(pipeline))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &vs, sizeof(vs))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &fs, sizeof(fs))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &buffer, sizeof(buffer))) != GFX_OK ||
	    (append_result = gfx_bytebuf_append(stream, &window, sizeof(window))) != GFX_OK)
		goto failed;
	return GFX_OK;

failed:
	stream->offset = 0;
	return append_result;
}

static bool run_stream(gfx_backend_sdlgpu_t *backend, gfx_bytebuf_t *stream, gfx_result_t recording)
{
	if (recording != GFX_OK) {
		fprintf(stderr, "recording failed: %d\n", recording);
		return false;
	}
	gfx_data_entry_t       entries[7];
	gfx_data_table_t       table  = {.entries = entries, .capacity = sizeof(entries) / sizeof(entries[0])};
	gfx_execution_result_t result = gfx_backend_sdlgpu_execute(backend, stream->buf, stream->offset, table);
	if (result.code != GFX_OK) {
		fprintf(stderr, "execution failed: code=%d offset=%u opcode=%u: %s\n", result.code, result.offset, result.opcode, result.message ? result.message : "stream validation failed");
		return false;
	}
	return true;
}

int main(int argc, char **argv)
{
	unsigned long frame_limit = 0;
	if (argc == 3 && strcmp(argv[1], "--frames") == 0) {
		char *end;
		frame_limit = strtoul(argv[2], &end, 10);
		if (!frame_limit || *end) {
			fprintf(stderr, "invalid frame count\n");
			return 1;
		}
	} else if (argc != 1) {
		fprintf(stderr, "usage: %s [--frames count]\n", argv[0]);
		return 1;
	}
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	const char           *error   = NULL;
	gfx_backend_sdlgpu_t *backend = gfx_backend_sdlgpu_create(&error);
	if (!backend) {
		fprintf(stderr, "GPU creation: %s\n", error);
		SDL_Quit();
		return 1;
	}
	uint8_t       bytes[16384];
	gfx_bytebuf_t stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	bool          ok      = run_stream(backend, &stream, record_setup(&stream));
	unsigned long frames  = 0;
	bool          running = ok;
	while (running) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
				running = false;
		}
		if (!running)
			break;
		stream.offset = 0;
		if (!run_stream(backend, &stream, record_frame(&stream))) {
			ok = false;
			break;
		}
		frames++;
		if (frame_limit && frames >= frame_limit)
			running = false;
	}
	if (ok) {
		stream.offset = 0;
		ok            = run_stream(backend, &stream, record_teardown(&stream));
	}
	gfx_backend_sdlgpu_destroy(backend);
	SDL_Quit();
	return ok ? 0 : 1;
}
