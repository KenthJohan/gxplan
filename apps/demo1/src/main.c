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

typedef struct {
	float position[2];
	float color[3];
} vertex_t;

static const vertex_t vertices[] = {{{0.0f, -0.75f}, {1.0f, 0.0f, 0.0f}}, {{0.75f, 0.75f}, {0.0f, 1.0f, 0.0f}}, {{-0.75f, 0.75f}, {0.0f, 0.0f, 1.0f}}};

static gfx_result_t shader(gfx_bytebuf_t *stream, gfx_handle_t id, uint8_t stage, const unsigned char *code, uint32_t size)
{
	const char entry[] = "main";
	uint8_t   *payload = SDL_malloc((size_t)size + sizeof(entry) - 1);
	if (!payload)
		return GFX_ERROR_BACKEND;
	memcpy(payload, code, size);
	memcpy(payload + size, entry, sizeof(entry) - 1);
	cmd_shader_create_t cmd    = {.header = {.opcode = GFX_OP_LL_SHADER_CREATE}, .shader_id = id, .stage = stage, .format = GFX_SHADER_SPIRV, .entrypoint_len = sizeof(entry) - 1, .code_size = size};
	gfx_result_t        result = gfx_cmd_append(stream, &cmd, sizeof(cmd), payload, size + sizeof(entry) - 1);
	SDL_free(payload);
	return result;
}

static gfx_result_t record_setup(gfx_bytebuf_t *stream)
{
	gfx_result_t append_result;
	const char              title[]  = "gxplan SDL3 GPU";
	cmd_window_create_t     window   = {.window_id = WINDOW_ID, .swapchain_tex_id = SWAPCHAIN_ID, .width = 800, .height = 600, .present_mode = GFX_PRESENT_VSYNC, .window_flags = GFX_WINDOW_RESIZABLE | GFX_WINDOW_HIGH_DPI, .title_len = sizeof(title) - 1};
	cmd_buffer_create_t     buffer   = {.buffer_id = BUFFER_ID, .size_bytes = sizeof(vertices), .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t     upload   = {.buffer_id = BUFFER_ID, .data_size = sizeof(vertices)};
	cmd_pipeline_create_t   pipeline = {.pipeline_id = PIPELINE_ID, .vs_id = VS_ID, .fs_id = FS_ID, .target_window_id = WINDOW_ID, .vertex_stride = sizeof(vertex_t), .attr_count = 2, .topology = GFX_TOPOLOGY_TRIANGLES, .cull_mode = GFX_CULL_NONE, .depth_test = GFX_DEPTH_OFF, .blend_mode = GFX_BLEND_OPAQUE};
	const gfx_vertex_attr_t attrs[]  = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)}, {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	window.header.opcode = GFX_OP_LL_WINDOW_CREATE;
	buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE;
	upload.header.opcode = GFX_OP_LL_BUFFER_UPLOAD;
	pipeline.header.opcode = GFX_OP_LL_PIPELINE_CREATE;
	if ((append_result = gfx_cmd_append(stream, &window, sizeof(window), title, sizeof(title) - 1)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &buffer, sizeof(buffer), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &upload, sizeof(upload), vertices, sizeof(vertices))) != GFX_OK)
		return append_result;
	gfx_result_t result = shader(stream, VS_ID, GFX_STAGE_VERTEX, triangle_vertex_spv, triangle_vertex_spv_len);
	if (result != GFX_OK)
		return result;
	result = shader(stream, FS_ID, GFX_STAGE_FRAGMENT, triangle_fragment_spv, triangle_fragment_spv_len);
	if (result != GFX_OK)
		return result;
	return gfx_cmd_append(stream, &pipeline, sizeof(pipeline), attrs, sizeof(attrs));
}

static gfx_result_t record_frame(gfx_bytebuf_t *stream)
{
	gfx_result_t append_result;
	cmd_frame_t         frame    = {.header = {.opcode = GFX_OP_LL_FRAME_BEGIN}, .window_id = WINDOW_ID};
	cmd_frame_t         frame_end = {.header = {.opcode = GFX_OP_LL_FRAME_END}, .window_id = WINDOW_ID};
	cmd_pass_begin_t    pass     = {.header = {.opcode = GFX_OP_LL_PASS_BEGIN}, .color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR, .clear_rgba = {0.08f, 0.1f, 0.15f, 1.0f}};
	cmd_bind_pipeline_t pipeline = {.header = {.opcode = GFX_OP_LL_BIND_PIPELINE}, .pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t  buffer   = {.header = {.opcode = GFX_OP_LL_BIND_VBUFFER}, .buffer_id = BUFFER_ID};
	cmd_draw_t          draw     = {.header = {.opcode = GFX_OP_LL_DRAW}, .vertex_count = 3};
	gfx_cmd_header_t    end      = {.opcode = GFX_OP_LL_PASS_END};
	if ((append_result = gfx_cmd_append(stream, &frame, sizeof(frame), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &pass, sizeof(pass), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &pipeline, sizeof(pipeline), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &buffer, sizeof(buffer), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &draw, sizeof(draw), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &end, sizeof(end), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &frame_end, sizeof(frame_end), NULL, 0)) != GFX_OK)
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
	pipeline.header.opcode = GFX_OP_LL_PIPELINE_DESTROY;
	vs.header.opcode = fs.header.opcode = GFX_OP_LL_SHADER_DESTROY;
	buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY;
	window.header.opcode = GFX_OP_LL_WINDOW_DESTROY;
	if ((append_result = gfx_cmd_append(stream, &pipeline, sizeof(pipeline), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &vs, sizeof(vs), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &fs, sizeof(fs), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &buffer, sizeof(buffer), NULL, 0)) != GFX_OK ||
	    (append_result = gfx_cmd_append(stream, &window, sizeof(window), NULL, 0)) != GFX_OK)
		return append_result;
	return GFX_OK;
}

static bool run_stream(gfx_backend_sdlgpu_t *backend, gfx_bytebuf_t *stream, gfx_result_t recording)
{
	if (recording != GFX_OK) {
		fprintf(stderr, "recording failed: %d\n", recording);
		return false;
	}
	gfx_execution_result_t result = gfx_backend_sdlgpu_execute(backend, stream->buf, stream->offset);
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
	gfx_bytebuf_t  stream  = {.buf = bytes, .capacity = sizeof(bytes)};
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
		ok = run_stream(backend, &stream, record_teardown(&stream));
	}
	gfx_backend_sdlgpu_destroy(backend);
	SDL_Quit();
	return ok ? 0 : 1;
}
