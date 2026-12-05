#include <gfx/gfx_backend_sdlgpu.h>
#include "../../demo1/src/gfx_triangle_shaders.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	WINDOW_ONE = 1,
	WINDOW_TWO,
	TARGET_ONE = 1,
	TARGET_TWO,
	PIPELINE_ONE = 1,
	PIPELINE_TWO,
	BUFFER        = 1,
	VERTEX_SHADER = 1,
	FRAGMENT_SHADER,
	PASS_ONE = 1,
	PASS_TWO
};

enum {
	TITLE_ONE = 1,
	TITLE_TWO,
	VERTEX_DATA,
	VS_CODE,
	FS_CODE,
	ENTRYPOINT,
	ATTRIBUTES
};

typedef struct {
	float position[2];
	float color[3];
} vertex_t;

static const vertex_t vertices[] = {
{{-0.8f, -0.8f}, {1, 0, 0}}, {{0.8f, -0.8f}, {1, 0, 0}}, {{0, 0.8f}, {1, 0, 0}},
{{-0.7f, -0.7f}, {0, 1, 0}}, {{0.7f, -0.7f}, {0, 1, 0}}, {{0, 0.7f}, {0, 1, 0}},
{{-0.4f, -0.4f}, {0, 0, 1}}, {{0.4f, -0.4f}, {0, 0, 1}}, {{0, 0.4f}, {0, 0, 1}}};

static gfx_result_t record_setup(gfx_bytebuf_t *stream)
{
	static const char       title1[] = "Window 1: red then blue";
	static const char       title2[] = "Window 2: green";
	static const char       entry[]  = "main";
	static const gfx_vertex_attr_t attrs[] = {
    {.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)},
    {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	cmd_window_create_t window = {
	.header = {GFX_OP_LL_WINDOW_CREATE, 0, sizeof(window)}, .window_id = WINDOW_ONE, .swapchain_tex_id = TARGET_ONE, .width = 640, .height = 480, .present_mode = GFX_PRESENT_VSYNC, .window_flags = GFX_WINDOW_RESIZABLE | GFX_WINDOW_HIGH_DPI, .title_data_id = TITLE_ONE};
	cmd_buffer_create_t buffer = {
	.header = {GFX_OP_LL_BUFFER_CREATE, 0, sizeof(buffer)}, .buffer_id = BUFFER, .size_bytes = sizeof(vertices), .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t upload = {
	.header = {GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(upload)}, .buffer_id = BUFFER, .data_id = VERTEX_DATA};
	cmd_shader_create_t vs = {
	.header = {GFX_OP_LL_SHADER_CREATE, 0, sizeof(vs)}, .shader_id = VERTEX_SHADER, .stage = GFX_STAGE_VERTEX, .format = GFX_SHADER_SPIRV, .code_data_id = VS_CODE, .entrypoint_data_id = ENTRYPOINT};
	cmd_shader_create_t fs = {
	.header = {GFX_OP_LL_SHADER_CREATE, 0, sizeof(fs)}, .shader_id = FRAGMENT_SHADER, .stage = GFX_STAGE_FRAGMENT, .format = GFX_SHADER_SPIRV, .code_data_id = FS_CODE, .entrypoint_data_id = ENTRYPOINT};
	cmd_pipeline_create_t pipeline = {
	.header = {GFX_OP_LL_PIPELINE_CREATE, 0, sizeof(pipeline)}, .pipeline_id = PIPELINE_ONE, .vs_id = VERTEX_SHADER, .fs_id = FRAGMENT_SHADER, .target_window_id = WINDOW_ONE, .vertex_stride = sizeof(vertex_t), .attr_count = 2, .topology = GFX_TOPOLOGY_TRIANGLES, .cull_mode = GFX_CULL_NONE, .depth_test = GFX_DEPTH_OFF, .blend_mode = GFX_BLEND_OPAQUE, .attrs_data_id = ATTRIBUTES};
	gfx_result_t result;
	if ((result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = TITLE_ONE, .size = sizeof(title1) - 1, .bytes = title1})) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = TITLE_TWO, .size = sizeof(title2) - 1, .bytes = title2})) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &window)) != GFX_OK)
		return result;
	window.window_id        = WINDOW_TWO;
	window.swapchain_tex_id = TARGET_TWO;
	window.title_data_id    = TITLE_TWO;
	if ((result = gfx_cmd_push(stream, &window)) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &buffer)) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = VERTEX_DATA, .size = sizeof(vertices), .bytes = vertices})) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &upload)) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = VS_CODE, .size = triangle_vertex_spv_len, .bytes = triangle_vertex_spv})) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = FS_CODE, .size = triangle_fragment_spv_len, .bytes = triangle_fragment_spv})) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = ENTRYPOINT, .size = sizeof(entry) - 1, .bytes = entry})) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &vs)) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &fs)) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = ATTRIBUTES, .size = sizeof(attrs), .bytes = attrs})) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &pipeline)) != GFX_OK)
		return result;
	pipeline.pipeline_id      = PIPELINE_TWO;
	pipeline.target_window_id = WINDOW_TWO;
	return gfx_cmd_push(stream, &pipeline);
}

static gfx_result_t record_frame(gfx_bytebuf_t *stream)
{
	gfx_hl_pass_define_t pass = {
	.header = {GFX_OP_HL_PASS_DEFINE, 0, sizeof(pass)}, .pass_id = PASS_ONE, .window_id = WINDOW_ONE, .color_target = TARGET_ONE, .clear_rgba = {0.08f, 0.1f, 0.15f, 1}};
	gfx_hl_draw_packet_t draw = {
	.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)}, .pass_id = PASS_ONE, .pipeline_id = PIPELINE_ONE, .vertex_buffer_id = BUFFER, .vertex_count = 3};
	gfx_cmd_header_t submit = {GFX_OP_HL_FRAME_SUBMIT_ALL, 0, sizeof(submit)};
	gfx_result_t     result;
	if ((result = gfx_cmd_push(stream, &pass)) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &draw)) != GFX_OK)
		return result;
	pass.pass_id       = PASS_TWO;
	pass.window_id     = WINDOW_TWO;
	pass.color_target  = TARGET_TWO;
	pass.clear_rgba[0] = 0.15f;
	pass.clear_rgba[1] = 0.08f;
	draw.pass_id       = PASS_TWO;
	draw.pipeline_id   = PIPELINE_TWO;
	draw.first_vertex  = 3;
	if ((result = gfx_cmd_push(stream, &pass)) != GFX_OK ||
	    (result = gfx_cmd_push(stream, &draw)) != GFX_OK)
		return result;
	draw.pass_id      = PASS_ONE;
	draw.pipeline_id  = PIPELINE_ONE;
	draw.first_vertex = 6;
	if ((result = gfx_cmd_push(stream, &draw)) != GFX_OK)
		return result;
	return gfx_cmd_push(stream, &submit);
}

static gfx_result_t record_teardown(gfx_bytebuf_t *stream)
{
	cmd_pipeline_destroy_t pipeline_one = {.header = {GFX_OP_LL_PIPELINE_DESTROY, 0, sizeof(pipeline_one)}, .pipeline_id = PIPELINE_ONE};
	cmd_pipeline_destroy_t pipeline_two = {.header = {GFX_OP_LL_PIPELINE_DESTROY, 0, sizeof(pipeline_two)}, .pipeline_id = PIPELINE_TWO};
	cmd_shader_destroy_t vs = {.header = {GFX_OP_LL_SHADER_DESTROY, 0, sizeof(vs)}, .shader_id = VERTEX_SHADER};
	cmd_shader_destroy_t fs = {.header = {GFX_OP_LL_SHADER_DESTROY, 0, sizeof(fs)}, .shader_id = FRAGMENT_SHADER};
	cmd_buffer_destroy_t buffer = {.header = {GFX_OP_LL_BUFFER_DESTROY, 0, sizeof(buffer)}, .buffer_id = BUFFER};
	cmd_window_destroy_t window_one = {.header = {GFX_OP_LL_WINDOW_DESTROY, 0, sizeof(window_one)}, .window_id = WINDOW_ONE};
	cmd_window_destroy_t window_two = {.header = {GFX_OP_LL_WINDOW_DESTROY, 0, sizeof(window_two)}, .window_id = WINDOW_TWO};
	gfx_result_t result = gfx_cmd_push(stream, &pipeline_one);
	if (result == GFX_OK) result = gfx_cmd_push(stream, &pipeline_two);
	if (result == GFX_OK) result = gfx_cmd_push(stream, &vs);
	if (result == GFX_OK) result = gfx_cmd_push(stream, &fs);
	if (result == GFX_OK) result = gfx_cmd_push(stream, &buffer);
	if (result == GFX_OK) result = gfx_cmd_push(stream, &window_one);
	if (result == GFX_OK) result = gfx_cmd_push(stream, &window_two);
	return result;
}

int main(int argc, char **argv)
{
	unsigned long frame_limit = 0;
	if (argc == 3 && strcmp(argv[1], "--frames") == 0) {
		char *end;
		errno       = 0;
		frame_limit = strtoul(argv[2], &end, 10);
		if (errno || argv[2][0] == '-' || end == argv[2] || *end || !frame_limit) {
			fprintf(stderr, "invalid frame count: %s\n", argv[2]);
			return 1;
		}
	} else if (argc != 1) {
		fprintf(stderr, "usage: %s [--frames count]\n", argv[0]);
		return 1;
	}
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		fprintf(stderr, "SDL initialization failed: %s\n", SDL_GetError());
		return 1;
	}
	const char           *error   = NULL;
	gfx_backend_sdlgpu_t *backend = gfx_backend_sdlgpu_create(&error);
	if (!backend) {
		fprintf(stderr, "GPU creation failed: %s\n", error);
		SDL_Quit();
		return 1;
	}
	uint8_t                input_bytes[16384], output_bytes[4096];
	gfx_bytebuf_t          input  = {.buf = input_bytes, .capacity = sizeof(input_bytes)};
	gfx_bytebuf_t          output = {.buf = output_bytes, .capacity = sizeof(output_bytes)};
	gfx_data_entry_t       entries[8];
	gfx_data_table_t       table = {entries, 8};
	gfx_tier1_pipeline_state_t pipelines[GFX_BACKEND_SDLGPU_MAX_HANDLES], pipeline_staging[GFX_BACKEND_SDLGPU_MAX_HANDLES];
	gfx_layout_id_t data_layout_ids[8];
	gfx_tier1_compiler_t compiler;
	gfx_managed_session_t session;
	gfx_result_t initialized = gfx_tier1_compiler_init(
		&compiler, pipelines, pipeline_staging, GFX_BACKEND_SDLGPU_MAX_HANDLES,
		data_layout_ids, 8, 100, 1, 1);
	if (initialized == GFX_OK)
		initialized = gfx_backend_sdlgpu_managed_session_init(&session, backend, &compiler);
	if (initialized != GFX_OK) {
		fprintf(stderr, "managed session initialization failed: %d\n", initialized);
		gfx_backend_sdlgpu_destroy(backend);
		SDL_Quit();
		return 1;
	}
	gfx_compiled_stream_t  compiled;
	bool                   ok        = true;
	gfx_result_t           recording = record_setup(&input);
	if (recording != GFX_OK) {
		fprintf(stderr, "setup recording failed: %d\n", recording);
		ok = false;
	} else {
		gfx_result_t code = gfx_tier1_compile(&compiler, &input, &output);
		if (code == GFX_OK)
			code = gfx_tier1_compiler_get_compiled(&compiler, &output, &compiled);
		gfx_validation_result_t validation = compiler.last_result;
		validation.code = code;
		if (validation.code != GFX_OK) {
			fprintf(stderr, "setup compile failed: code=%d offset=%u opcode=%u\n", validation.code, validation.offset, validation.opcode);
			ok = false;
		} else {
			gfx_compiled_execution_result_t result = gfx_backend_sdlgpu_managed_execute(&session, &compiled, table);
			if (result.execution.code != GFX_OK) {
				fprintf(stderr, "setup failed: code=%d offset=%u opcode=%u: %s\n",
					result.execution.code, result.execution.offset, result.execution.opcode,
					result.execution.message ? result.execution.message : "validation failed");
				ok = false;
			}
		}
	}
	unsigned long frames  = 0;
	bool          running = ok;
	while (running) {
		SDL_Event event;
		while (SDL_PollEvent(&event))
			if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
				running = false;
		if (!running)
			break;
		input.offset = 0;
		recording    = record_frame(&input);
		if (recording != GFX_OK) {
			fprintf(stderr, "frame recording failed: %d\n", recording);
			ok = false;
			break;
		}
		gfx_result_t code = gfx_tier1_compile(&compiler, &input, &output);
		if (code == GFX_OK)
			code = gfx_tier1_compiler_get_compiled(&compiler, &output, &compiled);
		gfx_validation_result_t validation = compiler.last_result;
		validation.code = code;
		if (validation.code != GFX_OK) {
			fprintf(stderr, "frame compile failed: code=%d offset=%u opcode=%u\n", validation.code, validation.offset, validation.opcode);
			ok = false;
			break;
		}
		gfx_compiled_execution_result_t result = gfx_backend_sdlgpu_managed_execute(&session, &compiled, table);
		if (result.execution.code != GFX_OK) {
			fprintf(stderr, "frame execution failed: code=%d offset=%u opcode=%u input_offset=%u input_opcode=%u: %s\n",
			result.execution.code, result.execution.offset, result.execution.opcode, result.input_offset, result.input_opcode,
			result.execution.message ? result.execution.message : "validation failed");
			ok = false;
			break;
		}
		frames++;
		if (frame_limit && frames >= frame_limit)
			running = false;
	}
	if (ok) {
		input.offset = 0;
		recording = record_teardown(&input);
		gfx_result_t code = recording == GFX_OK ? gfx_tier1_compile(&compiler, &input, &output) : recording;
		if (code == GFX_OK)
			code = gfx_tier1_compiler_get_compiled(&compiler, &output, &compiled);
		gfx_validation_result_t validation = compiler.last_result;
		validation.code = code;
		if (validation.code != GFX_OK) {
			fprintf(stderr, "teardown compile failed: code=%d offset=%u opcode=%u\n", validation.code, validation.offset, validation.opcode);
			ok = false;
		} else {
			gfx_compiled_execution_result_t result = gfx_backend_sdlgpu_managed_execute(&session, &compiled, table);
			if (result.execution.code != GFX_OK) {
				fprintf(stderr, "teardown failed: code=%d offset=%u opcode=%u\n",
					result.execution.code, result.execution.offset, result.execution.opcode);
				ok = false;
			} else if (gfx_backend_sdlgpu_managed_session_close(&session) != GFX_OK) {
				fprintf(stderr, "managed session close failed\n");
				ok = false;
			}
		}
	}
	if (!ok && session.active && gfx_backend_sdlgpu_managed_cancel(&session) != GFX_OK)
		fprintf(stderr, "managed session cancellation failed\n");
	if (gfx_tier1_compiler_destroy(&compiler) != GFX_OK) {
		fprintf(stderr, "compiler destruction failed\n");
		ok = false;
	}
	gfx_backend_sdlgpu_destroy(backend);
	SDL_Quit();
	return ok ? 0 : 1;
}
