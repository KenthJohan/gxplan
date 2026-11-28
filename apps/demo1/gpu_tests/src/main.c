#include <assert.h>
#include <stdio.h>
#include <SDL3/SDL.h>

static int      acquire_mode;
static bool     fail_buffer_creation;
static bool     fail_upload_mapping;
static bool     fail_render_pass;
static bool     fail_submission;
static unsigned copy_pass_count;
static unsigned submit_count;
static unsigned map_count;
static unsigned fail_map_at;

static bool test_acquire(SDL_GPUCommandBuffer *command, SDL_Window *window,
SDL_GPUTexture **texture, Uint32 *width, Uint32 *height)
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

static SDL_GPURenderPass *test_begin_pass(SDL_GPUCommandBuffer *command,
const SDL_GPUColorTargetInfo *targets, Uint32 count, const SDL_GPUDepthStencilTargetInfo *depth)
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

#include "../../src/gfx_bytebuf.c"
#include "../../src/gfx_validate.c"
#include "../../src/gfx_stream.c"
#include "../../src/gfx_backend.c"
#define SDL_WaitAndAcquireGPUSwapchainTexture test_acquire
#define SDL_CreateGPUBuffer                   test_create_buffer
#define SDL_MapGPUTransferBuffer              test_map_transfer
#define SDL_BeginGPUCopyPass                  test_begin_copy
#define SDL_BeginGPURenderPass                test_begin_pass
#define SDL_SubmitGPUCommandBuffer            test_submit
#include "../../src/gfx_sdl_gpu.c"
#undef SDL_WaitAndAcquireGPUSwapchainTexture
#undef SDL_CreateGPUBuffer
#undef SDL_MapGPUTransferBuffer
#undef SDL_BeginGPUCopyPass
#undef SDL_BeginGPURenderPass
#undef SDL_SubmitGPUCommandBuffer
#define main triangle_demo_main
#include "../../src/main.c"
#undef main

static gfx_backend_t *make_backend(void)
{
	const char    *error   = NULL;
	gfx_backend_t *backend = gfx_sdl_gpu_create(&error);
	if (!backend)
		fprintf(stderr, "GPU creation: %s\n", error);
	assert(backend);
	return backend;
}

static void check(gfx_execution_result_t result)
{
	if (result.code != GFX_OK) {
		fprintf(stderr, "execution failed: %d offset %u opcode %u: %s\n",
		result.code, result.offset, result.opcode, result.message ? result.message : "no detail");
	}
	assert(result.code == GFX_OK);
}

static gfx_execution_result_t execute_stream(gfx_backend_t *backend, gfx_stream_t *stream)
{
	return gfx_execute_stream(backend, stream->bytes.buf, stream->bytes.offset);
}

static void check_gpu_buffer(sdl_backend_t *ctx, gfx_handle_t id, const uint32_t *expected, uint32_t size)
{
	SDL_GPUTransferBufferCreateInfo info     = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = size};
	SDL_GPUTransferBuffer          *transfer = SDL_CreateGPUTransferBuffer(ctx->device, &info);
	assert(transfer);
	SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(ctx->device);
	assert(command);
	SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(command);
	assert(pass);
	SDL_GPUBufferRegion           source = {.buffer = ctx->buffers[id].buffer, .size = size};
	SDL_GPUTransferBufferLocation dest   = {.transfer_buffer = transfer};
	SDL_DownloadFromGPUBuffer(pass, &source, &dest);
	SDL_EndGPUCopyPass(pass);
	SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
	assert(fence && SDL_WaitForGPUFences(ctx->device, true, &fence, 1));
	const void *data = SDL_MapGPUTransferBuffer(ctx->device, transfer, false);
	assert(data && memcmp(data, expected, size) == 0);
	SDL_UnmapGPUTransferBuffer(ctx->device, transfer);
	SDL_ReleaseGPUFence(ctx->device, fence);
	SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
}

static void test_upload_batching(void)
{
	union {
		uint64_t align;
		uint8_t  bytes[1025];
	} storage;
	gfx_stream_t        stream  = {.bytes = {.buf = storage.bytes + 1, .capacity = sizeof(storage.bytes) - 1}};
	gfx_backend_t      *backend = make_backend();
	sdl_backend_t      *ctx     = (sdl_backend_t *)backend;
	cmd_buffer_create_t one     = {.buffer_id = 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_create_t two     = {.buffer_id = 2, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, one, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, two, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	uint32_t            first[]    = {1, 2, 3, 4};
	uint32_t            second[]   = {5, 6, 7, 8};
	cmd_buffer_upload_t upload_one = {.buffer_id = 1, .data_size = sizeof(first)};
	cmd_buffer_upload_t upload_two = {.buffer_id = 2, .data_size = sizeof(second)};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_one, first, sizeof(first)) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_two, second, sizeof(second)) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	assert(copy_pass_count == 1 && submit_count == 1 && !ctx->copy_pass && !ctx->upload_command);
	check_gpu_buffer(ctx, 1, first, sizeof(first));
	check_gpu_buffer(ctx, 2, second, sizeof(second));

	gfx_stream_reset(&stream);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_one, first, sizeof(first)) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_one, second, sizeof(second)) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	assert(copy_pass_count == 2 && submit_count == 2);
	check_gpu_buffer(ctx, 1, second, sizeof(second));

	gfx_stream_reset(&stream);
	gfx_cmd_header_t nop = {0};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_one, first, sizeof(first)) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_NOP, nop, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_two, second, sizeof(second)) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	assert(copy_pass_count == 2 && submit_count == 2);
	check_gpu_buffer(ctx, 1, first, sizeof(first));
	gfx_backend_destroy(backend);
}

static void test_upload_batch_failures(void)
{
	uint8_t             bytes[512];
	gfx_stream_t        stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t      *backend = make_backend();
	sdl_backend_t      *ctx     = (sdl_backend_t *)backend;
	cmd_buffer_create_t one     = {.buffer_id = 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_create_t two     = {.buffer_id = 2, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, one, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, two, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	uint32_t            data[]     = {10, 20, 30, 40};
	cmd_buffer_upload_t upload_one = {.buffer_id = 1, .data_size = sizeof(data)};
	cmd_buffer_upload_t upload_two = {.buffer_id = 2, .data_size = sizeof(data)};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_one, data, sizeof(data)) == GFX_OK);
	uint32_t offset = stream.bytes.offset;
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_two, data, sizeof(data)) == GFX_OK);
	map_count       = 0;
	fail_map_at     = 2;
	copy_pass_count = submit_count = 0;
	gfx_execution_result_t result  = execute_stream(backend, &stream);
	fail_map_at                    = 0;
	assert(result.code == GFX_ERROR_BACKEND && result.offset == offset && result.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	assert(result.message && strstr(result.message, "injected upload"));
	assert(copy_pass_count == 1 && submit_count == 1 && !ctx->upload_command);
	check_gpu_buffer(ctx, 1, data, sizeof(data));
	gfx_backend_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, one, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_one, data, sizeof(data)) == GFX_OK);
	fail_submission = true;
	result          = execute_stream(backend, &stream);
	fail_submission = false;
	assert(result.code == GFX_ERROR_BACKEND && result.offset == stream.bytes.offset && result.opcode == UINT16_MAX);
	assert(result.message && strstr(result.message, "injected submission"));
	gfx_backend_destroy(backend);

	backend = make_backend();
	ctx     = (sdl_backend_t *)backend;
	gfx_stream_reset(&stream);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, one, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload_one, data, sizeof(data)) == GFX_OK);
	offset = stream.bytes.offset;
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, two, NULL, 0) == GFX_OK);
	fail_submission = true;
	result          = execute_stream(backend, &stream);
	fail_submission = false;
	assert(result.code == GFX_ERROR_BACKEND && result.offset == offset && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	assert(!find_buffer(ctx, 2) && !ctx->upload_command);
	gfx_backend_destroy(backend);
}

static void test_demo(void)
{
	union {
		uint64_t align;
		uint8_t  bytes[16385];
	} storage;
	gfx_stream_t   stream  = {.bytes = {.buf = storage.bytes + 1, .capacity = sizeof(storage.bytes) - 1}};
	gfx_backend_t *backend = make_backend();
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	for (int i = 0; i < 3; i++) {
		gfx_stream_reset(&stream);
		assert(record_frame(&stream) == GFX_OK);
		gfx_execution_result_t result = execute_stream(backend, &stream);
		check(result);
		assert(result.skipped_frames == 0);
	}
	gfx_stream_reset(&stream);
	cmd_window_resize_t resize = {.window_id = WINDOW_ID, .width = 640, .height = 480};
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_RESIZE, resize, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	int          count   = 0;
	SDL_Window **windows = SDL_GetWindows(&count);
	assert(windows && count == 1);
	assert(SDL_SyncWindow(windows[0]));
	int width, height;
	assert(SDL_GetWindowSize(windows[0], &width, &height));
	assert(width == 640 && height == 480);
	gfx_stream_reset(&stream);
	assert(record_frame(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	assert(SDL_MinimizeWindow(windows[0]));
	assert(SDL_SyncWindow(windows[0]));
	gfx_stream_reset(&stream);
	assert(record_frame(&stream) == GFX_OK);
	gfx_execution_result_t minimized = execute_stream(backend, &stream);
	check(minimized);
	printf("minimized frame: %u skipped\n", minimized.skipped_frames);
	assert(SDL_RestoreWindow(windows[0]));
	assert(SDL_SyncWindow(windows[0]));
	SDL_free(windows);
	gfx_stream_reset(&stream);
	assert(record_frame(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_destroy(backend);
}

static void test_invalid_upload(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t *backend = make_backend();
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	uint32_t            data[2] = {1, 2};
	cmd_buffer_upload_t upload  = {.buffer_id = BUFFER_ID, .dst_offset = sizeof(vertices) - 4, .data_size = sizeof(data)};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload, data, sizeof(data)) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.offset == 0);
	assert(result.opcode == GFX_OP_LL_BUFFER_UPLOAD && result.message);
	gfx_backend_destroy(backend);
}

static void test_acquire_outcomes(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t *backend = make_backend();
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	assert(record_frame(&stream) == GFX_OK);
	acquire_mode                  = 1;
	gfx_execution_result_t result = execute_stream(backend, &stream);
	assert(result.code == GFX_OK && result.skipped_frames == 1);
	acquire_mode = 0;
	result       = execute_stream(backend, &stream);
	check(result);
	assert(result.skipped_frames == 0);
	acquire_mode = 2;
	result       = execute_stream(backend, &stream);
	acquire_mode = 0;
	assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_FRAME_BEGIN);
	assert(result.message && strstr(result.message, "injected swapchain"));
	gfx_backend_destroy(backend);
}

static void test_injected_failures(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t *backend = make_backend();
	assert(record_setup(&stream) == GFX_OK);
	fail_buffer_creation          = true;
	gfx_execution_result_t result = execute_stream(backend, &stream);
	fail_buffer_creation          = false;
	assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	assert(result.message && strstr(result.message, "injected buffer"));
	gfx_backend_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	assert(record_setup(&stream) == GFX_OK);
	fail_upload_mapping = true;
	result              = execute_stream(backend, &stream);
	fail_upload_mapping = false;
	assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	assert(result.message && strstr(result.message, "injected upload"));
	gfx_backend_destroy(backend);

	for (int failure = 0; failure < 2; failure++) {
		backend = make_backend();
		gfx_stream_reset(&stream);
		assert(record_setup(&stream) == GFX_OK);
		check(execute_stream(backend, &stream));
		gfx_stream_reset(&stream);
		assert(record_frame(&stream) == GFX_OK);
		fail_render_pass = failure == 0;
		fail_submission  = failure == 1;
		result           = execute_stream(backend, &stream);
		fail_render_pass = false;
		fail_submission  = false;
		assert(result.code == GFX_ERROR_BACKEND);
		assert(result.opcode == (failure == 0 ? GFX_OP_LL_PASS_BEGIN : GFX_OP_LL_FRAME_END));
		assert(result.message && strstr(result.message, "injected"));
		gfx_backend_destroy(backend);
	}
}

static void test_invalid_draw_and_duplicate_handle(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t *backend = make_backend();
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_buffer_create_t duplicate = {.buffer_id = BUFFER_ID, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, duplicate, NULL, 0) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	gfx_backend_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_frame_t         frame    = {.window_id = WINDOW_ID};
	cmd_pass_begin_t    pass     = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t pipeline = {.pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t  buffer   = {.buffer_id = BUFFER_ID};
	cmd_draw_t          draw     = {.first_vertex = 1, .vertex_count = 3};
	gfx_cmd_header_t    end      = {0};
	assert(PUSH(&stream, GFX_OP_LL_FRAME_BEGIN, frame, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_PASS_BEGIN, pass, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BIND_PIPELINE, pipeline, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BIND_VBUFFER, buffer, NULL, 0) == GFX_OK);
	uint32_t offset = stream.bytes.offset;
	assert(PUSH(&stream, GFX_OP_LL_DRAW, draw, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_PASS_END, end, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_FRAME_END, frame, NULL, 0) == GFX_OK);
	result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.opcode == GFX_OP_LL_DRAW);
	assert(result.offset == offset);
	gfx_backend_destroy(backend);
}

static void test_separate_handle_namespaces(void)
{
	uint8_t                 bytes[16384];
	gfx_stream_t            stream   = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t          *backend  = make_backend();
	const char              title[]  = "shared handles";
	cmd_window_create_t     window   = {.window_id = 1, .swapchain_tex_id = 1, .width = 320, .height = 240, .present_mode = GFX_PRESENT_VSYNC, .title_len = sizeof(title) - 1};
	cmd_buffer_create_t     buffer   = {.buffer_id = 1, .size_bytes = sizeof(vertices), .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t     upload   = {.buffer_id = 1, .data_size = sizeof(vertices)};
	cmd_pipeline_create_t   pipeline = {.pipeline_id = 1, .vs_id = 1, .fs_id = 2, .target_window_id = 1, .vertex_stride = sizeof(vertex_t), .attr_count = 2};
	const gfx_vertex_attr_t attrs[]  = {
    {.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)},
    {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_CREATE, window, title, sizeof(title) - 1) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, buffer, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_UPLOAD, upload, vertices, sizeof(vertices)) == GFX_OK);
	assert(shader(&stream, 1, GFX_STAGE_VERTEX, triangle_vertex_spv, triangle_vertex_spv_len) == GFX_OK);
	assert(shader(&stream, 2, GFX_STAGE_FRAGMENT, triangle_fragment_spv, triangle_fragment_spv_len) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_PIPELINE_CREATE, pipeline, attrs, sizeof(attrs)) == GFX_OK);
	check(execute_stream(backend, &stream));

	gfx_stream_reset(&stream);
	cmd_frame_t         frame         = {.window_id = 1};
	cmd_pass_begin_t    pass          = {.color_tex_id = 1, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t bind_pipeline = {.pipeline_id = 1};
	cmd_bind_vbuffer_t  bind_buffer   = {.buffer_id = 1};
	cmd_draw_t          draw          = {.vertex_count = 3};
	gfx_cmd_header_t    end           = {0};
	assert(PUSH(&stream, GFX_OP_LL_FRAME_BEGIN, frame, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_PASS_BEGIN, pass, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BIND_PIPELINE, bind_pipeline, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BIND_VBUFFER, bind_buffer, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_DRAW, draw, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_PASS_END, end, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_FRAME_END, frame, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	assert(ctx->windows[1].acquired_swapchain == NULL);
	assert(ctx->textures[1].owner_window == 1 && ctx->textures[1].color_format != SDL_GPU_TEXTUREFORMAT_INVALID);
	assert(ctx->buffers[1].usage_flags == GFX_BUFFER_VERTEX);
	assert(ctx->shaders[1].format == SDL_GPU_SHADERFORMAT_SPIRV && ctx->shaders[1].sampler_count == 0);

	gfx_stream_reset(&stream);
	cmd_pipeline_destroy_t destroy_pipeline = {.pipeline_id = 1};
	cmd_buffer_destroy_t   destroy_buffer   = {.buffer_id = 1};
	cmd_shader_destroy_t   destroy_vs       = {.shader_id = 1};
	cmd_shader_destroy_t   destroy_fs       = {.shader_id = 2};
	cmd_window_destroy_t   destroy_window   = {.window_id = 1};
	assert(PUSH(&stream, GFX_OP_LL_PIPELINE_DESTROY, destroy_pipeline, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_DESTROY, destroy_buffer, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_SHADER_DESTROY, destroy_vs, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_SHADER_DESTROY, destroy_fs, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_DESTROY, destroy_window, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_CREATE, window, title, sizeof(title) - 1) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_DESTROY, destroy_window, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	assert(!find_window(ctx, 1) && !find_texture(ctx, 1) && !find_buffer(ctx, 1));
	gfx_backend_destroy(backend);
}

static void test_handle_boundaries(void)
{
	const gfx_handle_t invalid[] = {0, GFX_SDL_GPU_MAX_HANDLES, UINT32_MAX};
	uint8_t            bytes[256];
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		gfx_backend_t *backend = make_backend();
		sdl_backend_t *ctx     = (sdl_backend_t *)backend;
		for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
			assert(!find_window(ctx, invalid[i]) && !find_texture(ctx, invalid[i]));
			assert(!find_buffer(ctx, invalid[i]) && !find_shader(ctx, invalid[i]));
			assert(!find_pipeline(ctx, invalid[i]));
		}
		gfx_stream_t        stream = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
		cmd_buffer_create_t buffer = {.buffer_id = invalid[i], .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
		assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, buffer, NULL, 0) == GFX_OK);
		gfx_execution_result_t result = execute_stream(backend, &stream);
		assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_CREATE);
		gfx_backend_destroy(backend);
	}
	gfx_backend_t       *backend        = make_backend();
	gfx_stream_t         stream         = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	cmd_buffer_create_t  buffer         = {.buffer_id = GFX_SDL_GPU_MAX_HANDLES - 1,
	         .size_bytes                              = 16,
	         .usage_flags                             = GFX_BUFFER_VERTEX};
	cmd_buffer_destroy_t destroy_buffer = {.buffer_id = GFX_SDL_GPU_MAX_HANDLES - 1};
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, buffer, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_DESTROY, destroy_buffer, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_CREATE, buffer, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_DESTROY, destroy_buffer, NULL, 0) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	assert(PUSH(&stream, GFX_OP_LL_BUFFER_DESTROY, destroy_buffer, NULL, 0) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_DESTROY);
	gfx_backend_destroy(backend);
}

static void test_window_ownership(void)
{
	uint8_t             bytes[16384];
	gfx_stream_t        stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t      *backend = make_backend();
	const char          title[] = "collision";
	cmd_window_create_t first   = {.window_id = 1, .swapchain_tex_id = 1, .width = 320, .height = 240, .present_mode = GFX_PRESENT_VSYNC, .title_len = sizeof(title) - 1};
	cmd_window_create_t second  = first;
	second.window_id            = 2;
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_CREATE, first, title, sizeof(title) - 1) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_CREATE, second, title, sizeof(title) - 1) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_WINDOW_CREATE);
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	assert(find_window(ctx, 1) && !find_window(ctx, 2));
	assert(find_texture(ctx, 1)->owner_window == 1);
	gfx_backend_destroy(backend);

	backend = make_backend();
	gfx_stream_reset(&stream);
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_window_destroy_t destroy_window = {.window_id = WINDOW_ID};
	assert(PUSH(&stream, GFX_OP_LL_WINDOW_DESTROY, destroy_window, NULL, 0) == GFX_OK);
	result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_INVALID_ORDER && result.opcode == GFX_OP_LL_WINDOW_DESTROY);
	ctx = (sdl_backend_t *)backend;
	assert(find_window(ctx, WINDOW_ID)->pipeline_count == 1);
	gfx_backend_destroy(backend);
}

static void test_preflight(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t *backend = make_backend();
	assert(record_setup(&stream) == GFX_OK);
	cmd_texture_destroy_t unsupported = {.tex_id = 100};
	uint32_t              offset      = stream.bytes.offset;
	assert(PUSH(&stream, GFX_OP_LL_TEXTURE_DESTROY, unsupported, NULL, 0) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_UNSUPPORTED_OPCODE && result.offset == offset);
	assert(result.opcode == GFX_OP_LL_TEXTURE_DESTROY);
	gfx_stream_reset(&stream);
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_destroy(backend);
}

static void test_frame_failure(void)
{
	uint8_t        bytes[16384];
	gfx_stream_t   stream  = {.bytes = {.buf = bytes, .capacity = sizeof(bytes)}};
	gfx_backend_t *backend = make_backend();
	assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_stream_reset(&stream);
	cmd_frame_t         frame   = {.window_id = WINDOW_ID};
	cmd_pass_begin_t    pass    = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t missing = {.pipeline_id = 9999};
	gfx_cmd_header_t    end     = {0};
	assert(PUSH(&stream, GFX_OP_LL_FRAME_BEGIN, frame, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_PASS_BEGIN, pass, NULL, 0) == GFX_OK);
	uint32_t offset = stream.bytes.offset;
	assert(PUSH(&stream, GFX_OP_LL_BIND_PIPELINE, missing, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_PASS_END, end, NULL, 0) == GFX_OK);
	assert(PUSH(&stream, GFX_OP_LL_FRAME_END, frame, NULL, 0) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_INVALID_HANDLE && result.offset == offset);
	assert(result.opcode == GFX_OP_LL_BIND_PIPELINE && result.message);
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	assert(ctx->windows[WINDOW_ID].acquired_swapchain == NULL);
	gfx_stream_reset(&stream);
	assert(record_frame(&stream) == GFX_OK);
	result = execute_stream(backend, &stream);
	assert(result.code == GFX_ERROR_BACKEND && result.offset == 0);
	gfx_backend_destroy(backend);
}

int main(void)
{
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	test_demo();
	test_upload_batching();
	test_upload_batch_failures();
	test_preflight();
	test_frame_failure();
	test_invalid_upload();
	test_acquire_outcomes();
	test_injected_failures();
	test_invalid_draw_and_duplicate_handle();
	test_separate_handle_namespaces();
	test_handle_boundaries();
	test_window_ownership();
	SDL_Quit();
	puts("SDL GPU integration tests passed");
	return 0;
}
