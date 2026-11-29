#include <bake_test.h>
#include <stdio.h>
#include <SDL3/SDL.h>
#include <gfx/gfx_tier1.h>

static int      acquire_mode;
static bool     fail_buffer_creation;
static bool     fail_upload_mapping;
static bool     fail_render_pass;
static bool     fail_submission;
static unsigned copy_pass_count;
static unsigned submit_count;
static unsigned map_count;
static unsigned fail_map_at;
static unsigned draw_call_count;
static Uint32 last_vertex_count;
static Uint32 last_first_vertex;

static void test_draw(SDL_GPURenderPass *pass, Uint32 vertex_count, Uint32 instance_count, Uint32 first_vertex, Uint32 first_instance)
{
	draw_call_count++;
	last_vertex_count = vertex_count;
	last_first_vertex = first_vertex;
	SDL_DrawGPUPrimitives(pass, vertex_count, instance_count, first_vertex, first_instance);
}

static bool test_acquire(SDL_GPUCommandBuffer *command, SDL_Window *window, SDL_GPUTexture **texture, Uint32 *width, Uint32 *height)
{
	if (acquire_mode == 1) {
		*texture = NULL;
		*width = *height = 0;
		return true;
	}
	if (acquire_mode == 2) {
		SDL_SetError("injected swapchain acquisition failure");
		return false;
	}
	return SDL_WaitAndAcquireGPUSwapchainTexture(command, window, texture, width, height);
}

static SDL_GPUBuffer *test_create_buffer(SDL_GPUDevice *device, const SDL_GPUBufferCreateInfo *info)
{
	if (fail_buffer_creation) {
		SDL_SetError("injected buffer creation failure");
		return NULL;
	}
	return SDL_CreateGPUBuffer(device, info);
}

static void *test_map_transfer(SDL_GPUDevice *device, SDL_GPUTransferBuffer *buffer, bool cycle)
{
	map_count++;
	if (fail_upload_mapping || (fail_map_at && map_count == fail_map_at)) {
		SDL_SetError("injected upload mapping failure");
		return NULL;
	}
	return SDL_MapGPUTransferBuffer(device, buffer, cycle);
}

static SDL_GPUCopyPass *test_begin_copy(SDL_GPUCommandBuffer *command)
{
	copy_pass_count++;
	return SDL_BeginGPUCopyPass(command);
}

static SDL_GPURenderPass *test_begin_pass(SDL_GPUCommandBuffer *command, const SDL_GPUColorTargetInfo *targets, Uint32 count, const SDL_GPUDepthStencilTargetInfo *depth)
{
	if (fail_render_pass) {
		SDL_SetError("injected render pass failure");
		return NULL;
	}
	return SDL_BeginGPURenderPass(command, targets, count, depth);
}

static bool test_submit(SDL_GPUCommandBuffer *command)
{
	submit_count++;
	bool result = SDL_SubmitGPUCommandBuffer(command);
	if (result && fail_submission) {
		SDL_SetError("injected submission failure");
		return false;
	}
	return result;
}

#define SDL_WaitAndAcquireGPUSwapchainTexture test_acquire
#define SDL_CreateGPUBuffer                   test_create_buffer
#define SDL_MapGPUTransferBuffer              test_map_transfer
#define SDL_BeginGPUCopyPass                  test_begin_copy
#define SDL_BeginGPURenderPass                test_begin_pass
#define SDL_SubmitGPUCommandBuffer            test_submit
#define SDL_DrawGPUPrimitives                 test_draw
#include "../../src/backends/gfx_backend_sdlgpu.c"
#undef SDL_WaitAndAcquireGPUSwapchainTexture
#undef SDL_CreateGPUBuffer
#undef SDL_MapGPUTransferBuffer
#undef SDL_BeginGPUCopyPass
#undef SDL_BeginGPURenderPass
#undef SDL_SubmitGPUCommandBuffer
#undef SDL_DrawGPUPrimitives
#include "gfx_test_fixture.h"

static gfx_backend_sdlgpu_t *make_backend(void)
{
	const char    *error   = NULL;
	gfx_backend_sdlgpu_t *backend = gfx_backend_sdlgpu_create(&error);
	if (!backend)
		fprintf(stderr, "GPU creation: %s\n", error);
	test_assert(backend);
	return backend;
}

static void check(gfx_execution_result_t result)
{
	if (result.code != GFX_OK) {
		fprintf(stderr, "execution failed: %d offset %u opcode %u: %s\n", result.code, result.offset, result.opcode, result.message ? result.message : "no detail");
	}
	test_assert(result.code == GFX_OK);
}

static gfx_execution_result_t execute_stream(gfx_backend_sdlgpu_t *backend, gfx_stream_t *stream)
{
	return gfx_backend_sdlgpu_execute(backend, stream->bytes.buf, stream->bytes.offset);
}

static gfx_execution_result_t execute_baseline_frame(gfx_backend_sdlgpu_t *backend, int clear, int draw_order)
{
	uint8_t input_bytes[512], output_bytes[512];
	gfx_tier1_stream_t input = {.stream = {.bytes = {.buf = input_bytes, .capacity = sizeof(input_bytes)}}};
	gfx_stream_t output = {.bytes = {.buf = output_bytes, .capacity = sizeof(output_bytes)}};
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t compiled;
	cmd_frame_t frame = {.window_id = WINDOW_ID};
	gfx_hl_pass_begin_t pass = {.color_target = SWAPCHAIN_ID, .clear_rgba = {clear == 2 ? 0.25f : (float)clear, clear == 2 ? 0.5f : 1, clear == 2 ? 0.75f : (float)clear, 1}};
	gfx_hl_draw_t draw = {.pipeline_id = PIPELINE_ID, .vertex_buffer_id = BUFFER_ID, .vertex_count = 3};
	gfx_cmd_header_t end = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	if (draw_order) {
		draw.first_vertex = draw_order > 0 ? 0 : 3;
		test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
		draw.first_vertex = draw_order > 0 ? 3 : 0;
		test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	}
	test_assert((end.opcode = GFX_OP_HL_PASS_END, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_tier1_stream_push(&input, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert(gfx_tier1_compile(input_bytes, input.stream.bytes.offset, &output, map, 16, &compiled).code == GFX_OK);
	return gfx_backend_sdlgpu_execute_compiled(backend, &compiled).execution;
}

static void check_gpu_buffer(sdl_backend_t *ctx, gfx_handle_t id, const uint32_t *expected, uint32_t size)
{
	SDL_GPUTransferBufferCreateInfo info     = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = size};
	SDL_GPUTransferBuffer          *transfer = SDL_CreateGPUTransferBuffer(ctx->device, &info);
	test_assert(transfer);
	SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(ctx->device);
	test_assert(command);
	SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(command);
	test_assert(pass);
	SDL_GPUBufferRegion           source = {.buffer = ctx->buffers[id].buffer, .size = size};
	SDL_GPUTransferBufferLocation dest   = {.transfer_buffer = transfer};
	SDL_DownloadFromGPUBuffer(pass, &source, &dest);
	SDL_EndGPUCopyPass(pass);
	SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
	test_assert(fence && SDL_WaitForGPUFences(ctx->device, true, &fence, 1));
	const void *data = SDL_MapGPUTransferBuffer(ctx->device, transfer, false);
	test_assert(data && memcmp(data, expected, size) == 0);
	SDL_UnmapGPUTransferBuffer(ctx->device, transfer);
	SDL_ReleaseGPUFence(ctx->device, fence);
	SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
}

void GfxGpu_test_upload_batching(void)
{
	union {
		uint64_t align;
		uint8_t  bytes[1025];
	} storage;
	gfx_stream_t        stream  = {.bytes = {.buf = storage.bytes + 1, .capacity = sizeof(storage.bytes) - 1}};
	gfx_backend_sdlgpu_t      *backend = make_backend();
	sdl_backend_t      *ctx     = (sdl_backend_t *)backend;
	cmd_buffer_create_t one     = {.buffer_id = 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_create_t two     = {.buffer_id = 2, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &one, sizeof(one), NULL, 0)) == GFX_OK);
	test_assert((two.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &two, sizeof(two), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	uint32_t            first[]    = {1, 2, 3, 4};
	uint32_t            second[]   = {5, 6, 7, 8};
	cmd_buffer_upload_t upload_one = {.buffer_id = 1, .data_size = sizeof(first)};
	cmd_buffer_upload_t upload_two = {.buffer_id = 2, .data_size = sizeof(second)};
	test_assert((upload_one.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_one, sizeof(upload_one), first, sizeof(first))) == GFX_OK);
	test_assert((upload_two.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_two, sizeof(upload_two), second, sizeof(second))) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(copy_pass_count == 1 && submit_count == 1 && !ctx->copy_pass && !ctx->upload_command);
	check_gpu_buffer(ctx, 1, first, sizeof(first));
	check_gpu_buffer(ctx, 2, second, sizeof(second));

	gfx_stream_reset(&stream);
	test_assert((upload_one.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_one, sizeof(upload_one), first, sizeof(first))) == GFX_OK);
	test_assert((upload_one.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_one, sizeof(upload_one), second, sizeof(second))) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(copy_pass_count == 2 && submit_count == 2);
	check_gpu_buffer(ctx, 1, second, sizeof(second));

	gfx_stream_reset(&stream);
	gfx_cmd_header_t nop = {0};
	test_assert((upload_one.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_one, sizeof(upload_one), first, sizeof(first))) == GFX_OK);
	test_assert((nop.opcode = GFX_OP_LL_NOP, gfx_stream_push(&stream, &nop, sizeof(nop), NULL, 0)) == GFX_OK);
	test_assert((upload_two.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_two, sizeof(upload_two), second, sizeof(second))) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(copy_pass_count == 2 && submit_count == 2);
	check_gpu_buffer(ctx, 1, first, sizeof(first));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_upload_batch_failures(void)
{
	uint8_t             bytes[512];
	gfx_stream_t        stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t      *backend = make_backend();
	sdl_backend_t      *ctx     = (sdl_backend_t *)backend;
	cmd_buffer_create_t one     = {.buffer_id = 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_create_t two     = {.buffer_id = 2, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &one, sizeof(one), NULL, 0)) == GFX_OK);
	test_assert((two.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &two, sizeof(two), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	uint32_t            data[]     = {10, 20, 30, 40};
	cmd_buffer_upload_t upload_one = {.buffer_id = 1, .data_size = sizeof(data)};
	cmd_buffer_upload_t upload_two = {.buffer_id = 2, .data_size = sizeof(data)};
	test_assert((upload_one.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_one, sizeof(upload_one), data, sizeof(data))) == GFX_OK);
	uint32_t offset = stream.bytes.offset;
	test_assert((upload_two.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_two, sizeof(upload_two), data, sizeof(data))) == GFX_OK);
	map_count       = 0;
	fail_map_at     = 2;
	copy_pass_count = submit_count = 0;
	gfx_execution_result_t result  = execute_stream(backend, &stream);
	fail_map_at                    = 0;
	test_assert(result.code == GFX_ERROR_BACKEND && result.offset == offset && result.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	test_assert(result.message && strstr(result.message, "injected upload"));
	test_assert(copy_pass_count == 1 && submit_count == 1 && !ctx->upload_command);
	check_gpu_buffer(ctx, 1, data, sizeof(data));
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &one, sizeof(one), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	test_assert((upload_one.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_one, sizeof(upload_one), data, sizeof(data))) == GFX_OK);
	fail_submission = true;
	result          = execute_stream(backend, &stream);
	fail_submission = false;
	test_assert(result.code == GFX_ERROR_BACKEND && result.offset == stream.bytes.offset && result.opcode == UINT16_MAX);
	test_assert(result.message && strstr(result.message, "injected submission"));
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	ctx     = (sdl_backend_t *)backend;
	gfx_stream_reset(&stream);
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &one, sizeof(one), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	test_assert((upload_one.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload_one, sizeof(upload_one), data, sizeof(data))) == GFX_OK);
	offset = stream.bytes.offset;
	test_assert((two.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &two, sizeof(two), NULL, 0)) == GFX_OK);
	fail_submission = true;
	result          = execute_stream(backend, &stream);
	fail_submission = false;
	test_assert(result.code == GFX_ERROR_BACKEND && result.offset == offset && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	test_assert(!find_buffer(ctx, 2) && !ctx->upload_command);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_demo(void)
{
	union {
		uint64_t align;
		uint8_t  bytes[16385];
	} storage;
	gfx_stream_t   stream  = {.bytes = {.buf = storage.bytes + 1, .capacity = sizeof(storage.bytes) - 1}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	for (int i = 0; i < 3; i++) {
		gfx_stream_reset(&stream);
		test_assert(record_frame(&stream) == GFX_OK);
		gfx_execution_result_t result = execute_stream(backend, &stream);
		check(result);
		test_assert(result.skipped_frames == 0);
	}
	gfx_stream_reset(&stream);
	cmd_window_resize_t resize = {.window_id = WINDOW_ID, .width = 640, .height = 480};
	test_assert((resize.header.opcode = GFX_OP_LL_WINDOW_RESIZE, gfx_stream_push(&stream, &resize, sizeof(resize), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	int          count   = 0;
	SDL_Window **windows = SDL_GetWindows(&count);
	test_assert(windows && count == 1);
	test_assert(SDL_SyncWindow(windows[0]));
	int width, height;
	test_assert(SDL_GetWindowSize(windows[0], &width, &height));
	test_assert(width == 640 && height == 480);
	gfx_stream_reset(&stream);
	test_assert(record_frame(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	test_assert(SDL_MinimizeWindow(windows[0]));
	test_assert(SDL_SyncWindow(windows[0]));
	gfx_stream_reset(&stream);
	test_assert(record_frame(&stream) == GFX_OK);
	gfx_execution_result_t minimized = execute_stream(backend, &stream);
	check(minimized);
	printf("minimized frame: %u skipped\n", minimized.skipped_frames);
	test_assert(SDL_RestoreWindow(windows[0]));
	test_assert(SDL_SyncWindow(windows[0]));
	SDL_free(windows);
	gfx_stream_reset(&stream);
	test_assert(record_frame(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	test_assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_tier1(void)
{
	uint8_t setup_bytes[16384], input_bytes[1024], output_bytes[1024];
	gfx_stream_t setup = {.bytes = {.buf = setup_bytes, .capacity = sizeof(setup_bytes)}};
	gfx_tier1_stream_t input = {.stream = {.bytes = {.buf = input_bytes, .capacity = sizeof(input_bytes)}}};
	gfx_stream_t output = {.bytes = {.buf = output_bytes, .capacity = sizeof(output_bytes)}};
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t compiled;
	gfx_backend_sdlgpu_t *backend = make_backend();
	acquire_mode = 0;
	test_assert(record_setup(&setup) == GFX_OK);
	check(execute_stream(backend, &setup));

	cmd_frame_t f = {.window_id = WINDOW_ID};
	gfx_hl_pass_begin_t pass = {.color_target = SWAPCHAIN_ID, .clear_rgba = {0.08f, 0.1f, 0.15f, 1}};
	gfx_hl_draw_t draw = {.pipeline_id = PIPELINE_ID, .vertex_buffer_id = BUFFER_ID, .vertex_count = 3};
	gfx_cmd_header_t end = {0};
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_PASS_END, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, gfx_tier1_stream_push(&input, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert(gfx_tier1_compile(input_bytes, input.stream.bytes.offset, &output, map, 16, &compiled).code == GFX_OK);
	draw_call_count = 0;
	submit_count = 0;
	gfx_compiled_execution_result_t result = gfx_backend_sdlgpu_execute_compiled(backend, &compiled);
	check(result.execution);
	test_assert(result.execution.skipped_frames == 0 && draw_call_count == 1 && submit_count == 1);
	test_assert(last_vertex_count == 3 && last_first_vertex == 0);

	map[2].input_offset++;
	result = gfx_backend_sdlgpu_execute_compiled(backend, &compiled);
	test_assert(result.execution.code == GFX_ERROR_INVALID_ARGUMENT && draw_call_count == 1 && submit_count == 1);
	test_assert(result.input_offset == UINT32_MAX && result.input_opcode == UINT16_MAX);
	map[2].input_offset--;

	gfx_tier1_stream_reset(&input);
	draw.vertex_buffer_id = 999;
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_tier1_stream_push(&input, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_BEGIN, gfx_tier1_stream_push(&input, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW, gfx_tier1_stream_push(&input, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_PASS_END, gfx_tier1_stream_push(&input, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((f.header.opcode = GFX_OP_LL_FRAME_END, gfx_tier1_stream_push(&input, &f, sizeof(f), NULL, 0)) == GFX_OK);
	test_assert(gfx_tier1_compile(input_bytes, input.stream.bytes.offset, &output, map, 16, &compiled).code == GFX_OK);
	result = gfx_backend_sdlgpu_execute_compiled(backend, &compiled);
	test_assert(result.execution.code == GFX_ERROR_INVALID_HANDLE && result.execution.opcode == GFX_OP_LL_BIND_VBUFFER);
	test_assert(result.input_opcode == GFX_OP_HL_DRAW && result.input_offset == map[3].input_offset);
#undef PUSH_TIER1
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_baseline(void)
{
	uint8_t bytes[16384];
	gfx_stream_t stream = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_baseline_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	const uint16_t required[] = {
		GFX_OP_LL_NOP, GFX_OP_LL_WINDOW_CREATE, GFX_OP_LL_WINDOW_DESTROY,
		GFX_OP_LL_FRAME_BEGIN, GFX_OP_LL_FRAME_END, GFX_OP_LL_BUFFER_CREATE,
		GFX_OP_LL_BUFFER_UPLOAD, GFX_OP_LL_BUFFER_DESTROY, GFX_OP_LL_SHADER_CREATE,
		GFX_OP_LL_SHADER_DESTROY, GFX_OP_LL_PIPELINE_CREATE, GFX_OP_LL_PIPELINE_DESTROY,
		GFX_OP_LL_PASS_BEGIN, GFX_OP_LL_PASS_END, GFX_OP_LL_BIND_PIPELINE,
		GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_DRAW
	};
	for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); i++)
		test_assert(supports(required[i]));
	SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(ctx->device, ctx->windows[WINDOW_ID].window);
	test_assert(format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM || format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);

	gfx_stream_reset(&stream);
	cmd_buffer_create_t minimum = {.buffer_id = 100, .size_bytes = 60, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_destroy_t destroy = {.buffer_id = 100};
	uint32_t tail = 0x12345678;
	cmd_buffer_upload_t upload = {.buffer_id = BUFFER_ID, .dst_offset = 4092, .data_size = sizeof(tail)};
	test_assert((minimum.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &minimum, sizeof(minimum), NULL, 0)) == GFX_OK);
	test_assert((destroy.header.opcode = GFX_OP_LL_BUFFER_DESTROY, gfx_stream_push(&stream, &destroy, sizeof(destroy), NULL, 0)) == GFX_OK);
	test_assert((upload.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload, sizeof(upload), &tail, sizeof(tail))) == GFX_OK);
	check(execute_stream(backend, &stream));

	unsigned before = draw_call_count;
	gfx_execution_result_t result = execute_baseline_frame(backend, 0, 0);
	check(result);
	test_assert(result.skipped_frames == 0 && draw_call_count == before);
	result = execute_baseline_frame(backend, 0, 1);
	check(result);
	test_assert(result.skipped_frames == 0 && draw_call_count == before + 2 && last_first_vertex == 3);
	result = execute_baseline_frame(backend, 0, -1);
	check(result);
	test_assert(result.skipped_frames == 0 && draw_call_count == before + 4 && last_first_vertex == 0);

	gfx_stream_reset(&stream);
	upload.dst_offset = 4096;
	test_assert((upload.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload, sizeof(upload), &tail, sizeof(tail))) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.offset == 0 && result.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	test_assert(record_baseline_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_frame_t frame = {.window_id = WINDOW_ID};
	cmd_pass_begin_t pass = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR, .clear_rgba = {0, 1, 0, 1}};
	cmd_bind_pipeline_t pipeline = {.pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t buffer = {.buffer_id = BUFFER_ID};
	cmd_draw_t draw = {.vertex_count = 3};
	gfx_cmd_header_t end = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_stream_push(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	test_assert((pipeline.header.opcode = GFX_OP_LL_BIND_PIPELINE, gfx_stream_push(&stream, &pipeline, sizeof(pipeline), NULL, 0)) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BIND_VBUFFER, gfx_stream_push(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, gfx_stream_push(&stream, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_stream_push(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_stream_push(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	uint32_t draw_offset = stream.bytes.offset;
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, gfx_stream_push(&stream, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_stream_push(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.offset == draw_offset && result.opcode == GFX_OP_LL_DRAW);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_baseline_image(void)
{
	if (!getenv("GFX_BASELINE_CAPTURE")) {
		printf("NOT RUN: baseline presentation image checks require the capture harness\n");
		return;
	}
	test_assert(strcmp(SDL_GetCurrentVideoDriver(), "x11") == 0);
	uint8_t bytes[16384];
	gfx_stream_t stream = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_baseline_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	SDL_Window *window = ctx->windows[WINDOW_ID].window;
	Sint64 xid = SDL_GetNumberProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
	test_assert(xid != 0 && SDL_SyncWindow(window));
	const struct {const char *name; int clear; int order;} cases[] = {
		{"green-clear", 0, 0}, {"white-clear", 1, 0}, {"encoded-clear", 2, 0},
		{"red-then-blue", 0, 1}, {"blue-then-red", 0, -1}
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		gfx_execution_result_t result = execute_baseline_frame(backend, cases[i].clear, cases[i].order);
		check(result);
		test_assert(result.skipped_frames == 0 && SDL_WaitForGPUIdle(ctx->device));
		printf("GFX_BASELINE_CAPTURE %s %lld\n", cases[i].name, (long long)xid);
		fflush(stdout);
		test_assert(getchar() == '\n');
	}
	gfx_stream_reset(&stream);
	test_assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_invalid_upload(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	uint32_t            data[2] = {1, 2};
	cmd_buffer_upload_t upload  = {.buffer_id = BUFFER_ID, .dst_offset = sizeof(vertices) - 4, .data_size = sizeof(data)};
	test_assert((upload.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload, sizeof(upload), data, sizeof(data))) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.offset == 0);
	test_assert(result.opcode == GFX_OP_LL_BUFFER_UPLOAD && result.message);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_acquire_outcomes(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	test_assert(record_frame(&stream) == GFX_OK);
	acquire_mode                  = 1;
	unsigned draws_before          = draw_call_count;
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_OK && result.skipped_frames == 1 && draw_call_count == draws_before);
	acquire_mode = 0;
	result       = execute_stream(backend, &stream);
	check(result);
	test_assert(result.skipped_frames == 0);
	acquire_mode = 2;
	result       = execute_stream(backend, &stream);
	acquire_mode = 0;
	test_assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_FRAME_BEGIN);
	test_assert(result.message && strstr(result.message, "injected swapchain"));
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_frame_t frame       = {.window_id = WINDOW_ID};
	cmd_pass_begin_t pass   = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_draw_t draw         = {.vertex_count = 3};
	gfx_cmd_header_t end    = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_stream_push(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	uint32_t draw_offset = stream.bytes.offset;
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, gfx_stream_push(&stream, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_stream_push(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	acquire_mode = 1;
	result = execute_stream(backend, &stream);
	acquire_mode = 0;
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.offset == draw_offset && result.opcode == GFX_OP_LL_DRAW);
	test_assert(result.skipped_frames == 0 && draw_call_count == draws_before + 1);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_injected_failures(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	fail_buffer_creation          = true;
	gfx_execution_result_t result = execute_stream(backend, &stream);
	fail_buffer_creation          = false;
	test_assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	test_assert(result.message && strstr(result.message, "injected buffer"));
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	test_assert(record_setup(&stream) == GFX_OK);
	fail_upload_mapping = true;
	result              = execute_stream(backend, &stream);
	fail_upload_mapping = false;
	test_assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	test_assert(result.message && strstr(result.message, "injected upload"));
	gfx_backend_sdlgpu_destroy(backend);

	for (int failure = 0; failure < 2; failure++) {
		backend = make_backend();
		gfx_stream_reset(&stream);
		test_assert(record_setup(&stream) == GFX_OK);
		check(execute_stream(backend, &stream));
		gfx_stream_reset(&stream);
		test_assert(record_frame(&stream) == GFX_OK);
		fail_render_pass = failure == 0;
		fail_submission  = failure == 1;
		result           = execute_stream(backend, &stream);
		fail_render_pass = false;
		fail_submission  = false;
		test_assert(result.code == GFX_ERROR_BACKEND);
		test_assert(result.opcode == (failure == 0 ? GFX_OP_LL_PASS_BEGIN : GFX_OP_LL_FRAME_END));
		test_assert(result.message && strstr(result.message, "injected"));
		gfx_backend_sdlgpu_destroy(backend);
	}
}

void GfxGpu_test_invalid_draw_and_duplicate_handle(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_buffer_create_t duplicate = {.buffer_id = BUFFER_ID, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	test_assert((duplicate.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &duplicate, sizeof(duplicate), NULL, 0)) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_frame_t         frame    = {.window_id = WINDOW_ID};
	cmd_pass_begin_t    pass     = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t pipeline = {.pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t  buffer   = {.buffer_id = BUFFER_ID};
	cmd_draw_t          draw     = {.first_vertex = 1, .vertex_count = 3};
	gfx_cmd_header_t    end      = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_stream_push(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	test_assert((pipeline.header.opcode = GFX_OP_LL_BIND_PIPELINE, gfx_stream_push(&stream, &pipeline, sizeof(pipeline), NULL, 0)) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BIND_VBUFFER, gfx_stream_push(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	uint32_t offset = stream.bytes.offset;
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, gfx_stream_push(&stream, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_stream_push(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.opcode == GFX_OP_LL_DRAW);
	test_assert(result.offset == offset);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_separate_handle_namespaces(void)
{
	uint8_t                 bytes[16384];
	gfx_stream_t            stream   = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t          *backend  = make_backend();
	const char              title[]  = "shared handles";
	cmd_window_create_t     window   = {.window_id = 1, .swapchain_tex_id = 1, .width = 320, .height = 240, .present_mode = GFX_PRESENT_VSYNC, .title_len = sizeof(title) - 1};
	cmd_buffer_create_t     buffer   = {.buffer_id = 1, .size_bytes = sizeof(vertices), .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t     upload   = {.buffer_id = 1, .data_size = sizeof(vertices)};
	cmd_pipeline_create_t   pipeline = {.pipeline_id = 1, .vs_id = 1, .fs_id = 2, .target_window_id = 1, .vertex_stride = sizeof(vertex_t), .attr_count = 2};
	const gfx_vertex_attr_t attrs[]  = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)}, {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	test_assert((window.header.opcode = GFX_OP_LL_WINDOW_CREATE, gfx_stream_push(&stream, &window, sizeof(window), title, sizeof(title) - 1)) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	test_assert((upload.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload, sizeof(upload), vertices, sizeof(vertices))) == GFX_OK);
	test_assert(shader(&stream, 1, GFX_STAGE_VERTEX, triangle_vertex_spv, triangle_vertex_spv_len) == GFX_OK);
	test_assert(shader(&stream, 2, GFX_STAGE_FRAGMENT, triangle_fragment_spv, triangle_fragment_spv_len) == GFX_OK);
	test_assert((pipeline.header.opcode = GFX_OP_LL_PIPELINE_CREATE, gfx_stream_push(&stream, &pipeline, sizeof(pipeline), attrs, sizeof(attrs))) == GFX_OK);
	check(execute_stream(backend, &stream));

	gfx_stream_reset(&stream);
	cmd_frame_t         frame         = {.window_id = 1};
	cmd_pass_begin_t    pass          = {.color_tex_id = 1, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t bind_pipeline = {.pipeline_id = 1};
	cmd_bind_vbuffer_t  bind_buffer   = {.buffer_id = 1};
	cmd_draw_t          draw          = {.vertex_count = 3};
	gfx_cmd_header_t    end           = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_stream_push(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	test_assert((bind_pipeline.header.opcode = GFX_OP_LL_BIND_PIPELINE, gfx_stream_push(&stream, &bind_pipeline, sizeof(bind_pipeline), NULL, 0)) == GFX_OK);
	test_assert((bind_buffer.header.opcode = GFX_OP_LL_BIND_VBUFFER, gfx_stream_push(&stream, &bind_buffer, sizeof(bind_buffer), NULL, 0)) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, gfx_stream_push(&stream, &draw, sizeof(draw), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_stream_push(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	test_assert(ctx->windows[1].acquired_swapchain == NULL);
	test_assert(ctx->textures[1].owner_window == 1 && ctx->textures[1].color_format != SDL_GPU_TEXTUREFORMAT_INVALID);
	test_assert(ctx->buffers[1].usage_flags == GFX_BUFFER_VERTEX);
	test_assert(ctx->shaders[1].format == SDL_GPU_SHADERFORMAT_SPIRV && ctx->shaders[1].sampler_count == 0);

	gfx_stream_reset(&stream);
	cmd_pipeline_destroy_t destroy_pipeline = {.pipeline_id = 1};
	cmd_buffer_destroy_t   destroy_buffer   = {.buffer_id = 1};
	cmd_shader_destroy_t   destroy_vs       = {.shader_id = 1};
	cmd_shader_destroy_t   destroy_fs       = {.shader_id = 2};
	cmd_window_destroy_t   destroy_window   = {.window_id = 1};
	test_assert((destroy_pipeline.header.opcode = GFX_OP_LL_PIPELINE_DESTROY, gfx_stream_push(&stream, &destroy_pipeline, sizeof(destroy_pipeline), NULL, 0)) == GFX_OK);
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, gfx_stream_push(&stream, &destroy_buffer, sizeof(destroy_buffer), NULL, 0)) == GFX_OK);
	test_assert((destroy_vs.header.opcode = GFX_OP_LL_SHADER_DESTROY, gfx_stream_push(&stream, &destroy_vs, sizeof(destroy_vs), NULL, 0)) == GFX_OK);
	test_assert((destroy_fs.header.opcode = GFX_OP_LL_SHADER_DESTROY, gfx_stream_push(&stream, &destroy_fs, sizeof(destroy_fs), NULL, 0)) == GFX_OK);
	test_assert((destroy_window.header.opcode = GFX_OP_LL_WINDOW_DESTROY, gfx_stream_push(&stream, &destroy_window, sizeof(destroy_window), NULL, 0)) == GFX_OK);
	test_assert((window.header.opcode = GFX_OP_LL_WINDOW_CREATE, gfx_stream_push(&stream, &window, sizeof(window), title, sizeof(title) - 1)) == GFX_OK);
	test_assert((destroy_window.header.opcode = GFX_OP_LL_WINDOW_DESTROY, gfx_stream_push(&stream, &destroy_window, sizeof(destroy_window), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	test_assert(!find_window(ctx, 1) && !find_texture(ctx, 1) && !find_buffer(ctx, 1));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_handle_boundaries(void)
{
	const gfx_handle_t invalid[] = {0, GFX_BACKEND_SDLGPU_MAX_HANDLES, UINT32_MAX};
	uint8_t            bytes[256];
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		gfx_backend_sdlgpu_t *backend = make_backend();
		sdl_backend_t *ctx     = (sdl_backend_t *)backend;
		for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
			test_assert(!find_window(ctx, invalid[i]) && !find_texture(ctx, invalid[i]));
			test_assert(!find_buffer(ctx, invalid[i]) && !find_shader(ctx, invalid[i]));
			test_assert(!find_pipeline(ctx, invalid[i]));
		}
		gfx_stream_t        stream = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
		cmd_buffer_create_t buffer = {.buffer_id = invalid[i], .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
		test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
		gfx_execution_result_t result = execute_stream(backend, &stream);
		test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_CREATE);
		gfx_backend_sdlgpu_destroy(backend);
	}
	gfx_backend_sdlgpu_t       *backend        = make_backend();
	gfx_stream_t         stream         = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	cmd_buffer_create_t  buffer         = {.buffer_id = GFX_BACKEND_SDLGPU_MAX_HANDLES - 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_destroy_t destroy_buffer = {.buffer_id = GFX_BACKEND_SDLGPU_MAX_HANDLES - 1};
	gfx_handle_t         saved_id       = buffer.buffer_id;
	const uint32_t       data[]         = {7, 11, 13, 17};
	cmd_buffer_upload_t  upload         = {.buffer_id = saved_id, .data_size = sizeof(data)};
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, gfx_stream_push(&stream, &destroy_buffer, sizeof(destroy_buffer), NULL, 0)) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, gfx_stream_push(&stream, &buffer, sizeof(buffer), NULL, 0)) == GFX_OK);
	test_assert((upload.header.opcode = GFX_OP_LL_BUFFER_UPLOAD, gfx_stream_push(&stream, &upload, sizeof(upload), data, sizeof(data))) == GFX_OK);
	check(execute_stream(backend, &stream));
	check_gpu_buffer((sdl_backend_t *)backend, saved_id, data, sizeof(data));
	gfx_stream_reset(&stream);
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, gfx_stream_push(&stream, &destroy_buffer, sizeof(destroy_buffer), NULL, 0)) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, gfx_stream_push(&stream, &destroy_buffer, sizeof(destroy_buffer), NULL, 0)) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_DESTROY);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_window_ownership(void)
{
	uint8_t             bytes[16384];
	gfx_stream_t        stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t      *backend = make_backend();
	const char          title[] = "collision";
	cmd_window_create_t first   = {.window_id = 1, .swapchain_tex_id = 1, .width = 320, .height = 240, .present_mode = GFX_PRESENT_VSYNC, .title_len = sizeof(title) - 1};
	cmd_window_create_t second  = first;
	second.window_id            = 2;
	test_assert((first.header.opcode = GFX_OP_LL_WINDOW_CREATE, gfx_stream_push(&stream, &first, sizeof(first), title, sizeof(title) - 1)) == GFX_OK);
	test_assert((second.header.opcode = GFX_OP_LL_WINDOW_CREATE, gfx_stream_push(&stream, &second, sizeof(second), title, sizeof(title) - 1)) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_WINDOW_CREATE);
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	test_assert(find_window(ctx, 1) && !find_window(ctx, 2));
	test_assert(find_texture(ctx, 1)->owner_window == 1);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_window_destroy_t destroy_window = {.window_id = WINDOW_ID};
	test_assert((destroy_window.header.opcode = GFX_OP_LL_WINDOW_DESTROY, gfx_stream_push(&stream, &destroy_window, sizeof(destroy_window), NULL, 0)) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.opcode == GFX_OP_LL_WINDOW_DESTROY);
	ctx = (sdl_backend_t *)backend;
	test_assert(find_window(ctx, WINDOW_ID)->pipeline_count == 1);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_preflight(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	gfx_execution_result_t result = gfx_backend_sdlgpu_execute(NULL, NULL, 0);
	test_assert(result.code == GFX_ERROR_INVALID_ARGUMENT && result.opcode == UINT16_MAX);
	result = gfx_backend_sdlgpu_execute(backend, NULL, 0);
	test_assert(result.code == GFX_OK && result.offset == 0 && result.opcode == UINT16_MAX);
	test_assert(record_setup(&stream) == GFX_OK);
	cmd_texture_destroy_t unsupported = {.tex_id = 100};
	uint32_t              offset      = stream.bytes.offset;
	test_assert((unsupported.header.opcode = GFX_OP_LL_TEXTURE_DESTROY, gfx_stream_push(&stream, &unsupported, sizeof(unsupported), NULL, 0)) == GFX_OK);
	result = gfx_backend_sdlgpu_execute(backend, bytes, stream.bytes.offset - 1);
	test_assert(result.code == GFX_ERROR_TRUNCATED_RECORD && result.offset == offset && result.opcode == GFX_OP_LL_TEXTURE_DESTROY);
	test_assert(!find_window(backend, WINDOW_ID));
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_OPCODE && result.offset == offset);
	test_assert(result.opcode == GFX_OP_LL_TEXTURE_DESTROY);
	test_assert(!find_window(backend, WINDOW_ID));
	gfx_stream_reset(&stream);
	cmd_buffer_destroy_t missing = {.buffer_id = 123};
	test_assert((missing.header.opcode = GFX_OP_LL_BUFFER_DESTROY, gfx_stream_push(&stream, &missing, sizeof(missing), NULL, 0)) == GFX_OK);
	offset = stream.bytes.offset;
	test_assert((unsupported.header.opcode = GFX_OP_LL_TEXTURE_DESTROY, gfx_stream_push(&stream, &unsupported, sizeof(unsupported), NULL, 0)) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_OPCODE && result.offset == offset && result.opcode == GFX_OP_LL_TEXTURE_DESTROY);
	test_assert(!backend->failed);
	gfx_stream_reset(&stream);
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	test_assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_frame_failure(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_frame_t         frame   = {.window_id = WINDOW_ID};
	cmd_pass_begin_t    pass    = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t missing = {.pipeline_id = 9999};
	gfx_cmd_header_t    end     = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, gfx_stream_push(&stream, &pass, sizeof(pass), NULL, 0)) == GFX_OK);
	uint32_t offset = stream.bytes.offset;
	test_assert((missing.header.opcode = GFX_OP_LL_BIND_PIPELINE, gfx_stream_push(&stream, &missing, sizeof(missing), NULL, 0)) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, gfx_stream_push(&stream, &end, sizeof(end), NULL, 0)) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, gfx_stream_push(&stream, &frame, sizeof(frame), NULL, 0)) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.offset == offset);
	test_assert(result.opcode == GFX_OP_LL_BIND_PIPELINE && result.message);
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	test_assert(ctx->windows[WINDOW_ID].acquired_swapchain == NULL);
	gfx_stream_reset(&stream);
	test_assert(record_frame(&stream) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_BACKEND && result.offset == 0);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_setup(void)
{
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		test_assert(false);
	}
}

void GfxGpu_teardown(void)
{
	SDL_Quit();
}
