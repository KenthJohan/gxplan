#include "gfx_test_data.h"
#include <bake_test.h>
#include <stdio.h>
#include <SDL3/SDL.h>
#include <gfx/gfx_tier1.h>
#include "gfx_test_tier1.h"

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
static Uint32 draw_history[16];
static SDL_Window *acquire_history[16];
static unsigned acquire_count;

static void test_draw(SDL_GPURenderPass *pass, Uint32 vertex_count, Uint32 instance_count, Uint32 first_vertex, Uint32 first_instance)
{
	if (draw_call_count < sizeof(draw_history) / sizeof(draw_history[0]))
		draw_history[draw_call_count] = first_vertex;
	draw_call_count++;
	last_vertex_count = vertex_count;
	last_first_vertex = first_vertex;
	SDL_DrawGPUPrimitives(pass, vertex_count, instance_count, first_vertex, first_instance);
}

static bool test_acquire(SDL_GPUCommandBuffer *command, SDL_Window *window, SDL_GPUTexture **texture, Uint32 *width, Uint32 *height)
{
	if (acquire_count < sizeof(acquire_history) / sizeof(acquire_history[0]))
		acquire_history[acquire_count] = window;
	acquire_count++;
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

static gfx_execution_result_t execute_stream(gfx_backend_sdlgpu_t *backend, gfx_bytebuf_t *stream)
{
	return gfx_backend_sdlgpu_execute(backend, stream->buf, stream->offset, TEST_DATA_TABLE);
}

static gfx_execution_result_t execute_baseline_frame(gfx_backend_sdlgpu_t *backend, int clear, int draw_order)
{
	uint8_t input_bytes[512], output_bytes[512];
	gfx_bytebuf_t input = {.buf = input_bytes, .capacity = sizeof(input_bytes)};
	gfx_bytebuf_t output = {.buf = output_bytes, .capacity = sizeof(output_bytes)};
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t compiled;
	gfx_hl_pass_define_t pass = {.pass_id = 1, .window_id = WINDOW_ID, .color_target = SWAPCHAIN_ID, .clear_rgba = {clear == 2 ? 0.25f : (float)clear, clear == 2 ? 0.5f : 1, clear == 2 ? 0.75f : (float)clear, 1}};
	gfx_hl_draw_packet_t draw = {.pass_id = 1, .pipeline_id = PIPELINE_ID, .vertex_buffer_id = BUFFER_ID, .vertex_count = 3};
	gfx_cmd_header_t end = {0};
	uint32_t passes[1], draws[2];
	gfx_tier1_workspace_t workspace = {.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 2};
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_DEFINE, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass)))) == GFX_OK);
	if (draw_order) {
		draw.first_vertex = draw_order > 0 ? 0 : 3;
		test_assert((draw.header.opcode = GFX_OP_HL_DRAW_PACKET, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&input, &draw, sizeof(draw)))) == GFX_OK);
		draw.first_vertex = draw_order > 0 ? 3 : 0;
		test_assert((draw.header.opcode = GFX_OP_HL_DRAW_PACKET, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&input, &draw, sizeof(draw)))) == GFX_OK);
	}
	test_assert((end.opcode = GFX_OP_HL_FRAME_SUBMIT_ALL, (end.byte_size = sizeof(end), gfx_bytebuf_append(&input, &end, sizeof(end)))) == GFX_OK);
	test_assert(gfx_test_tier1_compile(input_bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE, workspace).code == GFX_OK);
	return gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE).execution;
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
	gfx_bytebuf_t        stream  = {.buf = storage.bytes + 1, .capacity = sizeof(storage.bytes) - 1};
	gfx_backend_sdlgpu_t      *backend = make_backend();
	sdl_backend_t      *ctx     = (sdl_backend_t *)backend;
	cmd_buffer_create_t one     = {.buffer_id = 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_create_t two     = {.buffer_id = 2, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, (one.header.byte_size = sizeof(one), gfx_bytebuf_append(&stream, &one, sizeof(one)))) == GFX_OK);
	test_assert((two.header.opcode = GFX_OP_LL_BUFFER_CREATE, (two.header.byte_size = sizeof(two), gfx_bytebuf_append(&stream, &two, sizeof(two)))) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	uint32_t            first[]    = {1, 2, 3, 4};
	uint32_t            second[]   = {5, 6, 7, 8};
	cmd_buffer_upload_t upload_one = {.buffer_id = 1};
	cmd_buffer_upload_t upload_two = {.buffer_id = 2};
	test_assert(test_data_command_append(&stream, &upload_one, sizeof(upload_one), &upload_one.data_id, first, sizeof(first), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	test_assert(test_data_command_append(&stream, &upload_two, sizeof(upload_two), &upload_two.data_id, second, sizeof(second), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(copy_pass_count == 1 && submit_count == 1 && !ctx->copy_pass && !ctx->upload_command);
	check_gpu_buffer(ctx, 1, first, sizeof(first));
	check_gpu_buffer(ctx, 2, second, sizeof(second));

	stream.offset = 0;
	test_assert(test_data_append(&stream, first, sizeof(first), &upload_one.data_id) == GFX_OK);
	upload_two.data_id = upload_one.data_id;
	upload_one.header = (gfx_cmd_header_t){GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(upload_one)};
	upload_two.header = (gfx_cmd_header_t){GFX_OP_LL_BUFFER_UPLOAD, 0, sizeof(upload_two)};
	test_assert(gfx_bytebuf_append(&stream, &upload_one, sizeof(upload_one)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &upload_two, sizeof(upload_two)) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(copy_pass_count == 1 && submit_count == 1);
	check_gpu_buffer(ctx, 1, first, sizeof(first));
	check_gpu_buffer(ctx, 2, first, sizeof(first));

	stream.offset = 0;
	test_assert(test_data_command_append(&stream, &upload_one, sizeof(upload_one), &upload_one.data_id, first, sizeof(first), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	test_assert(test_data_command_append(&stream, &upload_one, sizeof(upload_one), &upload_one.data_id, second, sizeof(second), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(copy_pass_count == 1 && submit_count == 1);
	check_gpu_buffer(ctx, 1, second, sizeof(second));

	stream.offset = 0;
	gfx_cmd_header_t nop = {0};
	test_assert(test_data_command_append(&stream, &upload_one, sizeof(upload_one), &upload_one.data_id, first, sizeof(first), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	test_assert((nop.opcode = GFX_OP_LL_NOP, (nop.byte_size = sizeof(nop), gfx_bytebuf_append(&stream, &nop, sizeof(nop)))) == GFX_OK);
	test_assert(test_data_command_append(&stream, &upload_two, sizeof(upload_two), &upload_two.data_id, second, sizeof(second), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	copy_pass_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(copy_pass_count == 2 && submit_count == 2);
	check_gpu_buffer(ctx, 1, first, sizeof(first));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_upload_batch_failures(void)
{
	uint8_t             bytes[512];
	gfx_bytebuf_t        stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t      *backend = make_backend();
	sdl_backend_t      *ctx     = (sdl_backend_t *)backend;
	cmd_buffer_create_t one     = {.buffer_id = 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_create_t two     = {.buffer_id = 2, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, (one.header.byte_size = sizeof(one), gfx_bytebuf_append(&stream, &one, sizeof(one)))) == GFX_OK);
	test_assert((two.header.opcode = GFX_OP_LL_BUFFER_CREATE, (two.header.byte_size = sizeof(two), gfx_bytebuf_append(&stream, &two, sizeof(two)))) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	uint32_t            data[]     = {10, 20, 30, 40};
	cmd_buffer_upload_t upload_one = {.buffer_id = 1};
	cmd_buffer_upload_t upload_two = {.buffer_id = 2};
	test_assert(test_data_command_append(&stream, &upload_one, sizeof(upload_one), &upload_one.data_id, data, sizeof(data), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	test_assert(test_data_command_append(&stream, &upload_two, sizeof(upload_two), &upload_two.data_id, data, sizeof(data), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	uint32_t offset = stream.offset - sizeof(upload_two);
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
	stream.offset = 0;
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, (one.header.byte_size = sizeof(one), gfx_bytebuf_append(&stream, &one, sizeof(one)))) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	test_assert(test_data_command_append(&stream, &upload_one, sizeof(upload_one), &upload_one.data_id, data, sizeof(data), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	fail_submission = true;
	result          = execute_stream(backend, &stream);
	fail_submission = false;
	test_assert(result.code == GFX_ERROR_BACKEND && result.offset == stream.offset && result.opcode == UINT16_MAX);
	test_assert(result.message && strstr(result.message, "injected submission"));
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	ctx     = (sdl_backend_t *)backend;
	stream.offset = 0;
	test_assert((one.header.opcode = GFX_OP_LL_BUFFER_CREATE, (one.header.byte_size = sizeof(one), gfx_bytebuf_append(&stream, &one, sizeof(one)))) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	test_assert(test_data_command_append(&stream, &upload_one, sizeof(upload_one), &upload_one.data_id, data, sizeof(data), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	offset = stream.offset;
	test_assert((two.header.opcode = GFX_OP_LL_BUFFER_CREATE, (two.header.byte_size = sizeof(two), gfx_bytebuf_append(&stream, &two, sizeof(two)))) == GFX_OK);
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
	gfx_bytebuf_t   stream  = {.buf = storage.bytes + 1, .capacity = sizeof(storage.bytes) - 1};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	for (int i = 0; i < 3; i++) {
		stream.offset = 0;
		test_assert(record_frame(&stream) == GFX_OK);
		gfx_execution_result_t result = execute_stream(backend, &stream);
		check(result);
		test_assert(result.skipped_frames == 0);
	}
	stream.offset = 0;
	cmd_window_resize_t resize = {.window_id = WINDOW_ID, .width = 640, .height = 480};
	test_assert((resize.header.opcode = GFX_OP_LL_WINDOW_RESIZE, (resize.header.byte_size = sizeof(resize), gfx_bytebuf_append(&stream, &resize, sizeof(resize)))) == GFX_OK);
	check(execute_stream(backend, &stream));
	int          count   = 0;
	SDL_Window **windows = SDL_GetWindows(&count);
	test_assert(windows && count == 1);
	test_assert(SDL_SyncWindow(windows[0]));
	int width, height;
	test_assert(SDL_GetWindowSize(windows[0], &width, &height));
	test_assert(width == 640 && height == 480);
	stream.offset = 0;
	test_assert(record_frame(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	test_assert(SDL_MinimizeWindow(windows[0]));
	test_assert(SDL_SyncWindow(windows[0]));
	stream.offset = 0;
	test_assert(record_frame(&stream) == GFX_OK);
	gfx_execution_result_t minimized = execute_stream(backend, &stream);
	check(minimized);
	printf("minimized frame: %u skipped\n", minimized.skipped_frames);
	test_assert(SDL_RestoreWindow(windows[0]));
	test_assert(SDL_SyncWindow(windows[0]));
	SDL_free(windows);
	stream.offset = 0;
	test_assert(record_frame(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	test_assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_tier1(void)
{
	uint8_t setup_bytes[16384], input_bytes[1024], output_bytes[1024];
	gfx_bytebuf_t setup = {.buf = setup_bytes, .capacity = sizeof(setup_bytes)};
	gfx_bytebuf_t input = {.buf = input_bytes, .capacity = sizeof(input_bytes)};
	gfx_bytebuf_t output = {.buf = output_bytes, .capacity = sizeof(output_bytes)};
	gfx_source_map_entry_t map[16];
	gfx_compiled_stream_t compiled;
	gfx_backend_sdlgpu_t *backend = make_backend();
	acquire_mode = 0;
	test_assert(record_setup(&setup) == GFX_OK);
	check(execute_stream(backend, &setup));

	gfx_hl_pass_define_t pass = {.pass_id = 1, .window_id = WINDOW_ID, .color_target = SWAPCHAIN_ID, .clear_rgba = {0.08f, 0.1f, 0.15f, 1}};
	gfx_hl_draw_packet_t draw = {.pass_id = 1, .pipeline_id = PIPELINE_ID, .vertex_buffer_id = BUFFER_ID, .vertex_count = 3};
	gfx_cmd_header_t end = {0};
	uint32_t passes[1], draws[1];
	gfx_tier1_workspace_t workspace = {.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 1};
	uint32_t in_pass_offset = input.offset, in_pass_id;
	const uint32_t in_pass_data = 0x12345678;
	test_assert(test_data_append(&input, &in_pass_data, sizeof(in_pass_data), &in_pass_id) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_DEFINE, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass)))) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW_PACKET, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&input, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_FRAME_SUBMIT_ALL, (end.byte_size = sizeof(end), gfx_bytebuf_append(&input, &end, sizeof(end)))) == GFX_OK);
	test_assert(gfx_test_tier1_compile(input_bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE, workspace).code == GFX_OK);
	draw_call_count = 0;
	submit_count = 0;
	gfx_data_entry_t entries[16] = {{0}};
	gfx_data_table_t table = {entries, 16};
	gfx_compiled_execution_result_t insufficient = gfx_backend_sdlgpu_execute_compiled(
		backend, &compiled, (gfx_data_table_t){entries, 1});
	test_assert(insufficient.execution.code == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(draw_call_count == 0 && submit_count == 0);
	gfx_compiled_execution_result_t result = gfx_backend_sdlgpu_execute_compiled(backend, &compiled, table);
	check(result.execution);
	test_assert(result.execution.skipped_frames == 0 && draw_call_count == 1 && submit_count == 1);
	test_assert(last_vertex_count == 3 && last_first_vertex == 0);
	test_assert(entries[in_pass_id].defined && entries[in_pass_id].size == sizeof(in_pass_data));
	test_assert(map[0].input_offset == in_pass_offset && map[0].input_opcode == GFX_OP_LL_DATA);
	test_assert(entries[in_pass_id].bytes == (const uint8_t *)&in_pass_data);
	test_assert(memcmp(entries[in_pass_id].bytes, &in_pass_data, sizeof(in_pass_data)) == 0);

	map[2].input_offset++;
	result = gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE);
	test_assert(result.execution.code == GFX_ERROR_INVALID_ARGUMENT && draw_call_count == 1 && submit_count == 1);
	test_assert(result.input_offset == UINT32_MAX && result.input_opcode == UINT16_MAX);
	map[2].input_offset--;

	input.offset = 0;
	draw.vertex_buffer_id = 999;
	test_assert((pass.header.opcode = GFX_OP_HL_PASS_DEFINE, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&input, &pass, sizeof(pass)))) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_HL_DRAW_PACKET, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&input, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_HL_FRAME_SUBMIT_ALL, (end.byte_size = sizeof(end), gfx_bytebuf_append(&input, &end, sizeof(end)))) == GFX_OK);
	test_assert(gfx_test_tier1_compile(input_bytes, input.offset, &output, map, 16, &compiled, TEST_DATA_TABLE, workspace).code == GFX_OK);
	result = gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE);
	test_assert(result.execution.code == GFX_ERROR_INVALID_HANDLE && result.execution.opcode == GFX_OP_LL_BIND_VBUFFER);
	test_assert(result.input_opcode == GFX_OP_HL_DRAW_PACKET && result.input_offset == map[3].input_offset);
#undef PUSH_TIER1
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_transient(void)
{
	uint8_t setup_bytes[16384], input_bytes[1024], output_bytes[2048];
	gfx_bytebuf_t setup = {setup_bytes, 0, sizeof(setup_bytes)};
	gfx_bytebuf_t input = {input_bytes, 0, sizeof(input_bytes)};
	gfx_bytebuf_t output = {output_bytes, 0, sizeof(output_bytes)};
	gfx_source_map_entry_t map[32];
	gfx_compiled_stream_t compiled;
	uint32_t passes[1], draws[2];
	gfx_tier1_workspace_t work = {
		.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 2
	};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_baseline_setup(&setup) == GFX_OK);
	check(execute_stream(backend, &setup));
	gfx_hl_pass_define_t pass = {
		.header = {GFX_OP_HL_PASS_DEFINE, 0, sizeof(pass)}, .pass_id = 1,
		.window_id = WINDOW_ID, .color_target = SWAPCHAIN_ID, .clear_rgba = {0, 0, 0, 1}
	};
	gfx_hl_draw_packet_t draw = {
		.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)}, .pass_id = 1,
		.pipeline_id = PIPELINE_ID, .vertex_data_id = 1, .vertex_count = 3
	};
	gfx_cmd_header_t submit = {GFX_OP_HL_FRAME_SUBMIT_ALL, 0, sizeof(submit)};
	uint8_t odd_vertices[3 * sizeof(vertex_t) + 1];
	memcpy(odd_vertices, baseline_vertices + 3, 3 * sizeof(vertex_t));
	odd_vertices[sizeof(odd_vertices) - 1] = 0x7f;
	test_assert(gfx_cmd_push(&input, &pass) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = 3 * sizeof(vertex_t), .bytes = baseline_vertices}) == GFX_OK);
	uint32_t draw_offset = input.offset;
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 2, .size = sizeof(odd_vertices), .bytes = odd_vertices}) == GFX_OK);
	draw.vertex_data_id = 2;
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &submit) == GFX_OK);
	test_assert(gfx_test_tier1_compile(input.buf, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	draw_call_count = map_count = 0;
	check(gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE).execution);
	test_assert(draw_call_count == 2 && map_count == 1);
	test_assert(draw_history[0] == 0 && draw_history[1] == 0);
	test_assert(backend->buffers[2047].buffer != NULL);
	draw.vertex_data_id = 1;
	draw.pipeline_id = 999;
	memcpy(input.buf + draw_offset, &draw, sizeof(draw));
	gfx_backend_sdlgpu_destroy(backend);
	backend = make_backend();
	check(execute_stream(backend, &setup));
	test_assert(gfx_test_tier1_compile(input.buf, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	gfx_compiled_execution_result_t failure = gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE);
	test_assert(failure.execution.code == GFX_ERROR_INVALID_HANDLE && failure.execution.opcode == GFX_OP_LL_BIND_PIPELINE);
	test_assert(failure.input_offset == draw_offset && failure.input_opcode == GFX_OP_HL_DRAW_PACKET);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	check(execute_stream(backend, &setup));
	memcpy(input.buf + draw_offset, &draw, sizeof(draw));
	test_assert(gfx_test_tier1_compile(input.buf, input.offset, &output, map, 32, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	fail_upload_mapping = true;
	failure = gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE);
	fail_upload_mapping = false;
	test_assert(failure.execution.code == GFX_ERROR_BACKEND && failure.execution.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	test_assert(failure.input_offset == draw_offset && failure.input_opcode == GFX_OP_HL_DRAW_PACKET);
	test_assert(backend->buffers[2047].buffer);
	gfx_backend_sdlgpu_destroy(backend);
}

static void compile_managed_ok(
	gfx_bytebuf_t *input, gfx_bytebuf_t *output, gfx_source_map_entry_t *map,
	uint32_t map_capacity, gfx_compiled_stream_t *compiled,
	gfx_data_table_t table, gfx_tier1_workspace_t workspace,
	gfx_tier1_compiler_t *compiler)
{
	(void)map;
	(void)map_capacity;
	(void)table;
	(void)workspace;
	test_assert(gfx_tier1_compile(compiler, input, output) == GFX_OK);
	test_assert(gfx_tier1_compiler_get_compiled(compiler, output, compiled) == GFX_OK);
}

void GfxGpu_test_managed_fifo(void)
{
	uint8_t input_bytes[32], output_one_bytes[64], output_two_bytes[64];
	gfx_bytebuf_t input = {.buf = input_bytes, .capacity = sizeof(input_bytes)};
	gfx_bytebuf_t output_one = {.buf = output_one_bytes, .capacity = sizeof(output_one_bytes)};
	gfx_bytebuf_t output_two = {.buf = output_two_bytes, .capacity = sizeof(output_two_bytes)};
	gfx_cmd_header_t nop = {GFX_OP_LL_NOP, 0, sizeof(nop)};
	gfx_cmd_header_t submit = {GFX_OP_HL_FRAME_SUBMIT_ALL, 0, sizeof(submit)};
	test_assert(gfx_cmd_push(&input, &nop) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &submit) == GFX_OK);
	gfx_source_map_entry_t map_one[4], map_two[4];
	gfx_compiled_stream_t first, second;
	gfx_tier1_pipeline_state_t pipelines[8], staging[8];
	gfx_layout_id_t layouts[8];
	gfx_tier1_compiler_t compiler;
	gfx_tier1_workspace_t workspace = {0};
	gfx_managed_session_t session;
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 8, layouts, 8, 7, 51, 1) == GFX_OK);
	test_assert(gfx_backend_sdlgpu_managed_session_init(&session, backend, &compiler) == GFX_OK);
	test_assert(gfx_backend_sdlgpu_execute(backend, NULL, 0, (gfx_data_table_t){0}).code == GFX_ERROR_INVALID_ORDER);
	compile_managed_ok(&input, &output_one, map_one, 4, &first, (gfx_data_table_t){0}, workspace, &compiler);
	compile_managed_ok(&input, &output_two, map_two, 4, &second, (gfx_data_table_t){0}, workspace, &compiler);
	gfx_compiled_execution_result_t execution = gfx_backend_sdlgpu_managed_execute(&session, &second, (gfx_data_table_t){0});
	test_assert(execution.execution.code == GFX_ERROR_INVALID_ORDER);
	test_assert(!session.active && compiler.invalid && compiler.pending_submissions == 0);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 8, layouts, 8, 7, 52, 1) == GFX_OK);
	test_assert(gfx_backend_sdlgpu_managed_session_init(&session, backend, &compiler) == GFX_OK);
	compile_managed_ok(&input, &output_one, map_one, 4, &first, (gfx_data_table_t){0}, workspace, &compiler);
	compile_managed_ok(&input, &output_two, map_two, 4, &second, (gfx_data_table_t){0}, workspace, &compiler);
	test_assert(first.map_count == 1 && second.map_count == 1 && first.map != second.map);
	execution = gfx_backend_sdlgpu_managed_execute(&session, &first, (gfx_data_table_t){0});
	test_assert(execution.execution.code == GFX_OK && compiler.pending_submissions == 1);
	gfx_compiled_stream_t remaining;
	test_assert(gfx_tier1_compiler_get_compiled(&compiler, &output_one, &remaining) == GFX_ERROR_INVALID_HANDLE);
	test_assert(gfx_tier1_compiler_get_compiled(&compiler, &output_two, &remaining) == GFX_OK);
	test_assert(remaining.sequence == 2 && remaining.map[0].input_opcode == GFX_OP_LL_NOP);
	execution = gfx_backend_sdlgpu_managed_execute(&session, &second, (gfx_data_table_t){0});
	test_assert(execution.execution.code == GFX_OK && compiler.pending_submissions == 0);
	execution = gfx_backend_sdlgpu_managed_execute(&session, &first, (gfx_data_table_t){0});
	test_assert(execution.execution.code == GFX_ERROR_INVALID_ORDER);
	test_assert(!session.active && compiler.invalid);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 8, layouts, 8, 7, 53, 1) == GFX_OK);
	test_assert(gfx_backend_sdlgpu_managed_session_init(&session, backend, &compiler) == GFX_OK);
	compile_managed_ok(&input, &output_one, map_one, 4, &first, (gfx_data_table_t){0}, workspace, &compiler);
	test_assert(gfx_backend_sdlgpu_managed_cancel(&session) == GFX_OK);
	test_assert(!session.active && compiler.invalid && compiler.pending_submissions == 0);
	test_assert(gfx_backend_sdlgpu_managed_session_close(&session) == GFX_ERROR_INVALID_ORDER);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 8, layouts, 8, 7, 54, 1) == GFX_OK);
	test_assert(gfx_backend_sdlgpu_managed_session_init(&session, backend, &compiler) == GFX_OK);
	compile_managed_ok(&input, &output_one, map_one, 4, &first, (gfx_data_table_t){0}, workspace, &compiler);
	execution = gfx_backend_sdlgpu_managed_execute(&session, NULL, (gfx_data_table_t){0});
	test_assert(execution.execution.code == GFX_ERROR_INVALID_ARGUMENT);
	test_assert(!session.active && compiler.invalid && compiler.pending_submissions == 0);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
	gfx_backend_sdlgpu_destroy(backend);
}

static void push_managed_transient_frame(gfx_bytebuf_t *input, const void *vertices, uint32_t size)
{
	gfx_hl_pass_define_t pass = {
		.header = {GFX_OP_HL_PASS_DEFINE, 0, sizeof(pass)}, .pass_id = 1,
		.window_id = WINDOW_ID, .color_target = SWAPCHAIN_ID, .clear_rgba = {0, 0, 0, 1}
	};
	gfx_hl_draw_packet_t draw = {
		.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)}, .pass_id = 1,
		.pipeline_id = PIPELINE_ID, .vertex_count = 3
	};
	gfx_cmd_header_t submit = {GFX_OP_HL_FRAME_SUBMIT_ALL, 0, sizeof(submit)};
	uint32_t data_id;
	input->offset = 0;
	test_assert(gfx_cmd_push(input, &pass) == GFX_OK);
	test_assert(test_data_append(input, vertices, size, &data_id) == GFX_OK);
	draw.vertex_data_id = data_id;
	test_assert(gfx_cmd_push(input, &draw) == GFX_OK);
	test_assert(gfx_cmd_push(input, &submit) == GFX_OK);
}

void GfxGpu_test_managed_scratch(void)
{
	uint8_t setup_bytes[16384], input_bytes[1024], output_bytes[16384];
	gfx_bytebuf_t setup = {.buf = setup_bytes, .capacity = sizeof(setup_bytes)};
	gfx_bytebuf_t input = {.buf = input_bytes, .capacity = sizeof(input_bytes)};
	gfx_bytebuf_t output = {.buf = output_bytes, .capacity = sizeof(output_bytes)};
	gfx_source_map_entry_t map[128];
	gfx_compiled_stream_t compiled;
	gfx_tier1_pipeline_state_t pipelines[32], staging[32];
	gfx_layout_id_t layouts[4096];
	gfx_tier1_compiler_t compiler;
	uint32_t pass_offsets[1], draw_offsets[1];
	gfx_tier1_workspace_t workspace = {
		.passes = pass_offsets, .pass_capacity = 1,
		.draws = draw_offsets, .draw_capacity = 1
	};
	gfx_managed_session_t session;
	gfx_backend_sdlgpu_t *backend = make_backend();
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 32, layouts, 4096, 31, 61, 1) == GFX_OK);
	test_assert(gfx_backend_sdlgpu_managed_session_init(&session, backend, &compiler) == GFX_OK);

	test_assert(record_baseline_setup(&setup) == GFX_OK);
	compile_managed_ok(&setup, &output, map, 128, &compiled, TEST_DATA_TABLE, workspace, &compiler);
	check(gfx_backend_sdlgpu_managed_execute(&session, &compiled, TEST_DATA_TABLE).execution);

	push_managed_transient_frame(&input, baseline_vertices, sizeof(baseline_vertices));
	compile_managed_ok(&input, &output, map, 128, &compiled, TEST_DATA_TABLE, workspace, &compiler);
	check(gfx_backend_sdlgpu_managed_execute(&session, &compiled, TEST_DATA_TABLE).execution);
	test_assert(compiler.scratch_capacity == sizeof(baseline_vertices));
	test_assert(ctx->buffers[31].buffer && ctx->buffers[31].size == sizeof(baseline_vertices));

	uint8_t larger_vertices[sizeof(baseline_vertices) + 3 * sizeof(vertex_t)];
	memcpy(larger_vertices, baseline_vertices, sizeof(baseline_vertices));
	memset(larger_vertices + sizeof(baseline_vertices), 0, sizeof(larger_vertices) - sizeof(baseline_vertices));
	push_managed_transient_frame(&input, larger_vertices, sizeof(larger_vertices));
	compile_managed_ok(&input, &output, map, 128, &compiled, TEST_DATA_TABLE, workspace, &compiler);
	check(gfx_backend_sdlgpu_managed_execute(&session, &compiled, TEST_DATA_TABLE).execution);
	SDL_GPUBuffer *grown_buffer = ctx->buffers[31].buffer;
	test_assert(compiler.scratch_capacity == sizeof(larger_vertices));
	test_assert(grown_buffer && ctx->buffers[31].size == sizeof(larger_vertices));

	push_managed_transient_frame(&input, baseline_vertices, sizeof(baseline_vertices));
	compile_managed_ok(&input, &output, map, 128, &compiled, TEST_DATA_TABLE, workspace, &compiler);
	check(gfx_backend_sdlgpu_managed_execute(&session, &compiled, TEST_DATA_TABLE).execution);
	test_assert(compiler.scratch_capacity == sizeof(larger_vertices));
	test_assert(ctx->buffers[31].buffer == grown_buffer && ctx->buffers[31].size == sizeof(larger_vertices));

	setup.offset = 0;
	test_assert(record_teardown(&setup) == GFX_OK);
	compile_managed_ok(&setup, &output, map, 128, &compiled, TEST_DATA_TABLE, workspace, &compiler);
	check(gfx_backend_sdlgpu_managed_execute(&session, &compiled, TEST_DATA_TABLE).execution);
	test_assert(gfx_backend_sdlgpu_managed_session_close(&session) == GFX_OK);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	ctx = (sdl_backend_t *)backend;
	test_assert(gfx_tier1_compiler_init(&compiler, pipelines, staging, 32, layouts, 4096, 31, 62, 1) == GFX_OK);
	test_assert(gfx_backend_sdlgpu_managed_session_init(&session, backend, &compiler) == GFX_OK);
	setup.offset = 0;
	fail_buffer_creation = false;
	test_assert(record_baseline_setup(&setup) == GFX_OK);
	compile_managed_ok(&setup, &output, map, 128, &compiled, TEST_DATA_TABLE, workspace, &compiler);
	check(gfx_backend_sdlgpu_managed_execute(&session, &compiled, TEST_DATA_TABLE).execution);
	push_managed_transient_frame(&input, baseline_vertices, sizeof(baseline_vertices));
	compile_managed_ok(&input, &output, map, 128, &compiled, TEST_DATA_TABLE, workspace, &compiler);
	fail_buffer_creation = true;
	gfx_compiled_execution_result_t failure = gfx_backend_sdlgpu_managed_execute(&session, &compiled, TEST_DATA_TABLE);
	fail_buffer_creation = false;
	test_assert(failure.execution.code == GFX_ERROR_BACKEND);
	test_assert(!session.active && compiler.invalid && compiler.pending_submissions == 0);
	test_assert(!ctx->buffers[31].buffer);
	test_assert(gfx_tier1_compiler_destroy(&compiler) == GFX_OK);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_tier1_multiple_windows(void)
{
	uint8_t bytes[16384], output_bytes[2048];
	gfx_bytebuf_t stream = {bytes, 0, sizeof(bytes)}, output = {output_bytes, 0, sizeof(output_bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_baseline_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	const char title[] = "second window";
	const gfx_vertex_attr_t attrs[] = {
		{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)},
		{.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}
	};
	cmd_window_create_t window = {.window_id = 9, .swapchain_tex_id = 10, .width = 64, .height = 64, .present_mode = GFX_PRESENT_VSYNC};
	cmd_pipeline_create_t pipeline = {.pipeline_id = 11, .vs_id = VS_ID, .fs_id = FS_ID, .target_window_id = 9, .vertex_stride = sizeof(vertex_t), .attr_count = 2, .topology = GFX_TOPOLOGY_TRIANGLES, .cull_mode = GFX_CULL_NONE, .depth_test = GFX_DEPTH_OFF, .blend_mode = GFX_BLEND_OPAQUE};
	test_assert(test_data_command_append(&stream, &window, sizeof(window), &window.title_data_id, title, sizeof(title) - 1, GFX_OP_LL_WINDOW_CREATE) == GFX_OK);
	test_assert(test_data_command_append(&stream, &pipeline, sizeof(pipeline), &pipeline.attrs_data_id, attrs, sizeof(attrs), GFX_OP_LL_PIPELINE_CREATE) == GFX_OK);
	check(execute_stream(backend, &stream));

	stream.offset = 0;
	gfx_hl_pass_define_t pass1 = {.header = {GFX_OP_HL_PASS_DEFINE, 0, sizeof(pass1)}, .pass_id = 1, .window_id = WINDOW_ID, .color_target = SWAPCHAIN_ID, .clear_rgba = {0, 0, 0, 1}};
	gfx_hl_pass_define_t pass2 = {.header = {GFX_OP_HL_PASS_DEFINE, 0, sizeof(pass2)}, .pass_id = 2, .window_id = 9, .color_target = 10, .clear_rgba = {0, 0, 0, 1}};
	gfx_hl_draw_packet_t draw = {.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)}, .pass_id = 1, .pipeline_id = PIPELINE_ID, .vertex_buffer_id = BUFFER_ID, .vertex_count = 3};
	gfx_cmd_header_t end = {GFX_OP_HL_FRAME_SUBMIT_ALL, 0, sizeof(end)};
	test_assert(gfx_bytebuf_append(&stream, &pass1, sizeof(pass1)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &draw, sizeof(draw)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &pass2, sizeof(pass2)) == GFX_OK);
	draw.pass_id = 2;
	draw.pipeline_id = 11;
	draw.first_vertex = 3;
	test_assert(gfx_bytebuf_append(&stream, &draw, sizeof(draw)) == GFX_OK);
	draw.pass_id = 1;
	draw.pipeline_id = PIPELINE_ID;
	test_assert(gfx_bytebuf_append(&stream, &draw, sizeof(draw)) == GFX_OK);
	test_assert(gfx_bytebuf_append(&stream, &end, sizeof(end)) == GFX_OK);
	uint32_t passes[2], draws[3];
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 2, .draws = draws, .draw_capacity = 3};
	gfx_source_map_entry_t map[24];
	gfx_compiled_stream_t compiled;
	test_assert(gfx_test_tier1_compile(bytes, stream.offset, &output, map, 24, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	acquire_mode = 0;
	acquire_count = draw_call_count = submit_count = 0;
	gfx_compiled_execution_result_t result = gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE);
	check(result.execution);
	test_assert(result.execution.skipped_frames == 0);
	test_assert(acquire_count == 2 && submit_count == 2 && draw_call_count == 3);
	test_assert(acquire_history[0] == backend->windows[WINDOW_ID].window && acquire_history[1] == backend->windows[9].window);
	test_assert(draw_history[0] == 0 && draw_history[1] == 3 && draw_history[2] == 3);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_baseline(void)
{
	uint8_t bytes[16384];
	gfx_bytebuf_t stream = {.buf = bytes, .capacity = sizeof(bytes)};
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

	stream.offset = 0;
	cmd_buffer_create_t minimum = {.buffer_id = 100, .size_bytes = 60, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_destroy_t destroy = {.buffer_id = 100};
	uint32_t tail = 0x12345678;
	cmd_buffer_upload_t upload = {.buffer_id = BUFFER_ID, .dst_offset = 4092};
	test_assert((minimum.header.opcode = GFX_OP_LL_BUFFER_CREATE, (minimum.header.byte_size = sizeof(minimum), gfx_bytebuf_append(&stream, &minimum, sizeof(minimum)))) == GFX_OK);
	test_assert((destroy.header.opcode = GFX_OP_LL_BUFFER_DESTROY, (destroy.header.byte_size = sizeof(destroy), gfx_bytebuf_append(&stream, &destroy, sizeof(destroy)))) == GFX_OK);
	test_assert(test_data_command_append(&stream, &upload, sizeof(upload), &upload.data_id, &tail, sizeof(tail), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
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

	stream.offset = 0;
	upload.dst_offset = 4096;
	test_assert(test_data_command_append(&stream, &upload, sizeof(upload), &upload.data_id, &tail, sizeof(tail), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.offset == stream.offset - sizeof(upload) && result.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	stream.offset = 0;
	test_assert(record_baseline_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	cmd_frame_t frame = {.window_id = WINDOW_ID};
	cmd_pass_begin_t pass = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR, .clear_rgba = {0, 1, 0, 1}};
	cmd_bind_pipeline_t pipeline = {.pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t buffer = {.buffer_id = BUFFER_ID};
	cmd_draw_t draw = {.vertex_count = 3};
	gfx_cmd_header_t end = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	test_assert((pipeline.header.opcode = GFX_OP_LL_BIND_PIPELINE, (pipeline.header.byte_size = sizeof(pipeline), gfx_bytebuf_append(&stream, &pipeline, sizeof(pipeline)))) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BIND_VBUFFER, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&stream, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	uint32_t draw_offset = stream.offset;
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&stream, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.offset == draw_offset && result.opcode == GFX_OP_LL_DRAW);
	gfx_backend_sdlgpu_destroy(backend);
}

static gfx_execution_result_t execute_transient_image(gfx_backend_sdlgpu_t *backend, int order)
{
	uint8_t input_bytes[1024], output_bytes[2048];
	gfx_bytebuf_t input = {input_bytes, 0, sizeof(input_bytes)}, output = {output_bytes, 0, sizeof(output_bytes)};
	uint32_t passes[1], draws[2];
	gfx_tier1_workspace_t work = {
		.passes = passes, .pass_capacity = 1, .draws = draws, .draw_capacity = 2
	};
	gfx_source_map_entry_t map[24];
	gfx_compiled_stream_t compiled;
	gfx_hl_pass_define_t pass = {
		.header = {GFX_OP_HL_PASS_DEFINE, 0, sizeof(pass)}, .pass_id = 1,
		.window_id = WINDOW_ID, .color_target = SWAPCHAIN_ID, .clear_rgba = {0, 1, 0, 1}
	};
	gfx_hl_draw_packet_t draw = {
		.header = {GFX_OP_HL_DRAW_PACKET, 0, sizeof(draw)}, .pass_id = 1, .pipeline_id = PIPELINE_ID,
		.vertex_count = 3, .vertex_data_id = order > 0 ? 1 : 2
	};
	gfx_cmd_header_t submit = {GFX_OP_HL_FRAME_SUBMIT_ALL, 0, sizeof(submit)};
	test_assert(gfx_cmd_push(&input, &pass) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 1, .size = 3 * sizeof(vertex_t), .bytes = baseline_vertices}) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = 2, .size = 3 * sizeof(vertex_t), .bytes = baseline_vertices + 3}) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	draw.vertex_data_id = order > 0 ? 2 : 1;
	test_assert(gfx_cmd_push(&input, &draw) == GFX_OK);
	test_assert(gfx_cmd_push(&input, &submit) == GFX_OK);
	test_assert(gfx_test_tier1_compile(input.buf, input.offset, &output, map, 24, &compiled, TEST_DATA_TABLE, work).code == GFX_OK);
	return gfx_backend_sdlgpu_execute_compiled(backend, &compiled, TEST_DATA_TABLE).execution;
}

void GfxGpu_test_baseline_image(void)
{
	if (!getenv("GFX_BASELINE_CAPTURE")) {
		printf("NOT RUN: baseline presentation image checks require the capture harness\n");
		return;
	}
	test_assert(strcmp(SDL_GetCurrentVideoDriver(), "x11") == 0);
	uint8_t bytes[16384];
	gfx_bytebuf_t stream = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_baseline_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	SDL_Window *window = ctx->windows[WINDOW_ID].window;
	Sint64 xid = SDL_GetNumberProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
	test_assert(xid != 0 && SDL_SyncWindow(window));
	const struct {const char *name; int clear; int order; bool transient;} cases[] = {
		{"green-clear", 0, 0, false}, {"white-clear", 1, 0, false}, {"encoded-clear", 2, 0, false},
		{"red-then-blue", 0, 1, false}, {"blue-then-red", 0, -1, false},
		{"transient-red-then-blue", 0, 1, true}, {"transient-blue-then-red", 0, -1, true}
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		gfx_execution_result_t result = cases[i].transient
			? execute_transient_image(backend, cases[i].order)
			: execute_baseline_frame(backend, cases[i].clear, cases[i].order);
		check(result);
		test_assert(result.skipped_frames == 0 && SDL_WaitForGPUIdle(ctx->device));
		printf("GFX_BASELINE_CAPTURE %s %lld\n", cases[i].name, (long long)xid);
		fflush(stdout);
		test_assert(getchar() == '\n');
	}
	stream.offset = 0;
	test_assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_invalid_upload(void)
{
	uint8_t        bytes[16384];
	gfx_bytebuf_t   stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	uint32_t            data[2] = {1, 2};
	cmd_buffer_upload_t upload  = {.buffer_id = BUFFER_ID, .dst_offset = sizeof(vertices) - 4};
	test_assert(test_data_command_append(&stream, &upload, sizeof(upload), &upload.data_id, data, sizeof(data), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.offset == stream.offset - sizeof(upload));
	test_assert(result.opcode == GFX_OP_LL_BUFFER_UPLOAD && result.message);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_acquire_outcomes(void)
{
	uint8_t        bytes[16384];
	gfx_bytebuf_t   stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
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
	stream.offset = 0;
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	cmd_frame_t frame       = {.window_id = WINDOW_ID};
	cmd_pass_begin_t pass   = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_draw_t draw         = {.vertex_count = 3};
	gfx_cmd_header_t end    = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	uint32_t draw_offset = stream.offset;
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&stream, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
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
	gfx_bytebuf_t   stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	fail_buffer_creation          = true;
	gfx_execution_result_t result = execute_stream(backend, &stream);
	fail_buffer_creation          = false;
	test_assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	test_assert(result.message && strstr(result.message, "injected buffer"));
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	stream.offset = 0;
	test_assert(record_setup(&stream) == GFX_OK);
	fail_upload_mapping = true;
	result              = execute_stream(backend, &stream);
	fail_upload_mapping = false;
	test_assert(result.code == GFX_ERROR_BACKEND && result.opcode == GFX_OP_LL_BUFFER_UPLOAD);
	test_assert(result.message && strstr(result.message, "injected upload"));
	gfx_backend_sdlgpu_destroy(backend);

	for (int failure = 0; failure < 2; failure++) {
		backend = make_backend();
		stream.offset = 0;
		test_assert(record_setup(&stream) == GFX_OK);
		check(execute_stream(backend, &stream));
		stream.offset = 0;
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
	gfx_bytebuf_t   stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	cmd_buffer_create_t duplicate = {.buffer_id = BUFFER_ID, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	test_assert((duplicate.header.opcode = GFX_OP_LL_BUFFER_CREATE, (duplicate.header.byte_size = sizeof(duplicate), gfx_bytebuf_append(&stream, &duplicate, sizeof(duplicate)))) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_CREATE);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	stream.offset = 0;
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	cmd_frame_t         frame    = {.window_id = WINDOW_ID};
	cmd_pass_begin_t    pass     = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t pipeline = {.pipeline_id = PIPELINE_ID};
	cmd_bind_vbuffer_t  buffer   = {.buffer_id = BUFFER_ID};
	cmd_draw_t          draw     = {.first_vertex = 1, .vertex_count = 3};
	gfx_cmd_header_t    end      = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	test_assert((pipeline.header.opcode = GFX_OP_LL_BIND_PIPELINE, (pipeline.header.byte_size = sizeof(pipeline), gfx_bytebuf_append(&stream, &pipeline, sizeof(pipeline)))) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BIND_VBUFFER, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
	uint32_t offset = stream.offset;
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&stream, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_VALUE && result.opcode == GFX_OP_LL_DRAW);
	test_assert(result.offset == offset);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_separate_handle_namespaces(void)
{
	uint8_t                 bytes[16384];
	gfx_bytebuf_t            stream   = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t          *backend  = make_backend();
	const char              title[]  = "shared handles";
	cmd_window_create_t     window   = {.window_id = 1, .swapchain_tex_id = 1, .width = 320, .height = 240, .present_mode = GFX_PRESENT_VSYNC};
	cmd_buffer_create_t     buffer   = {.buffer_id = 1, .size_bytes = sizeof(vertices), .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_upload_t     upload   = {.buffer_id = 1};
	cmd_pipeline_create_t   pipeline = {.pipeline_id = 1, .vs_id = 1, .fs_id = 2, .target_window_id = 1, .vertex_stride = sizeof(vertex_t), .attr_count = 2};
	const gfx_vertex_attr_t attrs[]  = {{.location = 0, .format = GFX_ATTR_FLOAT2, .offset = offsetof(vertex_t, position)}, {.location = 1, .format = GFX_ATTR_FLOAT3, .offset = offsetof(vertex_t, color)}};
	test_assert(test_data_command_append(&stream, &window, sizeof(window), &window.title_data_id, title, sizeof(title) - 1, GFX_OP_LL_WINDOW_CREATE) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
	test_assert(test_data_command_append(&stream, &upload, sizeof(upload), &upload.data_id, vertices, sizeof(vertices), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	test_assert(shader(&stream, 1, GFX_STAGE_VERTEX, triangle_vertex_spv, triangle_vertex_spv_len) == GFX_OK);
	test_assert(shader(&stream, 2, GFX_STAGE_FRAGMENT, triangle_fragment_spv, triangle_fragment_spv_len) == GFX_OK);
	test_assert(test_data_command_append(&stream, &pipeline, sizeof(pipeline), &pipeline.attrs_data_id, attrs, sizeof(attrs), GFX_OP_LL_PIPELINE_CREATE) == GFX_OK);
	check(execute_stream(backend, &stream));

	stream.offset = 0;
	cmd_frame_t         frame         = {.window_id = 1};
	cmd_pass_begin_t    pass          = {.color_tex_id = 1, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t bind_pipeline = {.pipeline_id = 1};
	cmd_bind_vbuffer_t  bind_buffer   = {.buffer_id = 1};
	cmd_draw_t          draw          = {.vertex_count = 3};
	gfx_cmd_header_t    end           = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	test_assert((bind_pipeline.header.opcode = GFX_OP_LL_BIND_PIPELINE, (bind_pipeline.header.byte_size = sizeof(bind_pipeline), gfx_bytebuf_append(&stream, &bind_pipeline, sizeof(bind_pipeline)))) == GFX_OK);
	test_assert((bind_buffer.header.opcode = GFX_OP_LL_BIND_VBUFFER, (bind_buffer.header.byte_size = sizeof(bind_buffer), gfx_bytebuf_append(&stream, &bind_buffer, sizeof(bind_buffer)))) == GFX_OK);
	uint32_t in_pass_id;
	test_assert(test_data_append(&stream, "data", 4, &in_pass_id) == GFX_OK);
	test_assert((draw.header.opcode = GFX_OP_LL_DRAW, (draw.header.byte_size = sizeof(draw), gfx_bytebuf_append(&stream, &draw, sizeof(draw)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	draw_call_count = submit_count = 0;
	check(execute_stream(backend, &stream));
	test_assert(in_pass_id != 0 && draw_call_count == 1 && submit_count == 1);
	test_assert(last_vertex_count == 3 && last_first_vertex == 0);
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	test_assert(ctx->windows[1].acquired_swapchain == NULL);
	test_assert(ctx->textures[1].owner_window == 1 && ctx->textures[1].color_format != SDL_GPU_TEXTUREFORMAT_INVALID);
	test_assert(ctx->buffers[1].usage_flags == GFX_BUFFER_VERTEX);
	test_assert(ctx->shaders[1].format == SDL_GPU_SHADERFORMAT_SPIRV && ctx->shaders[1].sampler_count == 0);

	stream.offset = 0;
	cmd_pipeline_destroy_t destroy_pipeline = {.pipeline_id = 1};
	cmd_buffer_destroy_t   destroy_buffer   = {.buffer_id = 1};
	cmd_shader_destroy_t   destroy_vs       = {.shader_id = 1};
	cmd_shader_destroy_t   destroy_fs       = {.shader_id = 2};
	cmd_window_destroy_t   destroy_window   = {.window_id = 1};
	test_assert((destroy_pipeline.header.opcode = GFX_OP_LL_PIPELINE_DESTROY, (destroy_pipeline.header.byte_size = sizeof(destroy_pipeline), gfx_bytebuf_append(&stream, &destroy_pipeline, sizeof(destroy_pipeline)))) == GFX_OK);
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, (destroy_buffer.header.byte_size = sizeof(destroy_buffer), gfx_bytebuf_append(&stream, &destroy_buffer, sizeof(destroy_buffer)))) == GFX_OK);
	test_assert((destroy_vs.header.opcode = GFX_OP_LL_SHADER_DESTROY, (destroy_vs.header.byte_size = sizeof(destroy_vs), gfx_bytebuf_append(&stream, &destroy_vs, sizeof(destroy_vs)))) == GFX_OK);
	test_assert((destroy_fs.header.opcode = GFX_OP_LL_SHADER_DESTROY, (destroy_fs.header.byte_size = sizeof(destroy_fs), gfx_bytebuf_append(&stream, &destroy_fs, sizeof(destroy_fs)))) == GFX_OK);
	test_assert((destroy_window.header.opcode = GFX_OP_LL_WINDOW_DESTROY, (destroy_window.header.byte_size = sizeof(destroy_window), gfx_bytebuf_append(&stream, &destroy_window, sizeof(destroy_window)))) == GFX_OK);
	test_assert(test_data_command_append(&stream, &window, sizeof(window), &window.title_data_id, title, sizeof(title) - 1, GFX_OP_LL_WINDOW_CREATE) == GFX_OK);
	test_assert((destroy_window.header.opcode = GFX_OP_LL_WINDOW_DESTROY, (destroy_window.header.byte_size = sizeof(destroy_window), gfx_bytebuf_append(&stream, &destroy_window, sizeof(destroy_window)))) == GFX_OK);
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
		gfx_bytebuf_t        stream = {.buf = bytes, .capacity = sizeof(bytes)};
		cmd_buffer_create_t buffer = {.buffer_id = invalid[i], .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
		test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
		gfx_execution_result_t result = execute_stream(backend, &stream);
		test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_CREATE);
		gfx_backend_sdlgpu_destroy(backend);
	}
	gfx_backend_sdlgpu_t       *backend        = make_backend();
	gfx_bytebuf_t         stream         = {.buf = bytes, .capacity = sizeof(bytes)};
	cmd_buffer_create_t  buffer         = {.buffer_id = GFX_BACKEND_SDLGPU_MAX_HANDLES - 1, .size_bytes = 16, .usage_flags = GFX_BUFFER_VERTEX};
	cmd_buffer_destroy_t destroy_buffer = {.buffer_id = GFX_BACKEND_SDLGPU_MAX_HANDLES - 1};
	gfx_handle_t         saved_id       = buffer.buffer_id;
	const uint32_t       data[]         = {7, 11, 13, 17};
	cmd_buffer_upload_t  upload         = {.buffer_id = saved_id};
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, (destroy_buffer.header.byte_size = sizeof(destroy_buffer), gfx_bytebuf_append(&stream, &destroy_buffer, sizeof(destroy_buffer)))) == GFX_OK);
	test_assert((buffer.header.opcode = GFX_OP_LL_BUFFER_CREATE, (buffer.header.byte_size = sizeof(buffer), gfx_bytebuf_append(&stream, &buffer, sizeof(buffer)))) == GFX_OK);
	test_assert(test_data_command_append(&stream, &upload, sizeof(upload), &upload.data_id, data, sizeof(data), GFX_OP_LL_BUFFER_UPLOAD) == GFX_OK);
	check(execute_stream(backend, &stream));
	check_gpu_buffer((sdl_backend_t *)backend, saved_id, data, sizeof(data));
	stream.offset = 0;
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, (destroy_buffer.header.byte_size = sizeof(destroy_buffer), gfx_bytebuf_append(&stream, &destroy_buffer, sizeof(destroy_buffer)))) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	test_assert((destroy_buffer.header.opcode = GFX_OP_LL_BUFFER_DESTROY, (destroy_buffer.header.byte_size = sizeof(destroy_buffer), gfx_bytebuf_append(&stream, &destroy_buffer, sizeof(destroy_buffer)))) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_BUFFER_DESTROY);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_window_ownership(void)
{
	uint8_t             bytes[16384];
	gfx_bytebuf_t        stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t      *backend = make_backend();
	const char          title[] = "collision";
	cmd_window_create_t first   = {.window_id = 1, .swapchain_tex_id = 1, .width = 320, .height = 240, .present_mode = GFX_PRESENT_VSYNC};
	cmd_window_create_t second  = first;
	second.window_id            = 2;
	test_assert(test_data_command_append(&stream, &first, sizeof(first), &first.title_data_id, title, sizeof(title) - 1, GFX_OP_LL_WINDOW_CREATE) == GFX_OK);
	test_assert(test_data_command_append(&stream, &second, sizeof(second), &second.title_data_id, title, sizeof(title) - 1, GFX_OP_LL_WINDOW_CREATE) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.opcode == GFX_OP_LL_WINDOW_CREATE);
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	test_assert(find_window(ctx, 1) && !find_window(ctx, 2));
	test_assert(find_texture(ctx, 1)->owner_window == 1);
	gfx_backend_sdlgpu_destroy(backend);

	backend = make_backend();
	stream.offset = 0;
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	cmd_window_destroy_t destroy_window = {.window_id = WINDOW_ID};
	test_assert((destroy_window.header.opcode = GFX_OP_LL_WINDOW_DESTROY, (destroy_window.header.byte_size = sizeof(destroy_window), gfx_bytebuf_append(&stream, &destroy_window, sizeof(destroy_window)))) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.opcode == GFX_OP_LL_WINDOW_DESTROY);
	ctx = (sdl_backend_t *)backend;
	test_assert(find_window(ctx, WINDOW_ID)->pipeline_count == 1);
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_preflight(void)
{
	uint8_t        bytes[16384];
	gfx_bytebuf_t   stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	gfx_execution_result_t result = gfx_backend_sdlgpu_execute(NULL, NULL, 0, TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_INVALID_ARGUMENT && result.opcode == UINT16_MAX);
	result = gfx_backend_sdlgpu_execute(backend, NULL, 0, TEST_DATA_TABLE);
	test_assert(result.code == GFX_OK && result.offset == 0 && result.opcode == UINT16_MAX);
	uint8_t small_bytes[sizeof(cmd_window_create_t) + ((sizeof("gfx SDL3 GPU tests") - 1 + 3) & ~3u)];
	gfx_bytebuf_t small = {.buf = small_bytes, .capacity = sizeof(small_bytes)};
	test_assert(record_setup(&small) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(gfx_validate_stream(small.buf, small.offset, TEST_DATA_TABLE).code == GFX_OK);
	test_assert(!find_window(backend, WINDOW_ID));
	cmd_frame_t premature_end = {.header = {.opcode = GFX_OP_LL_FRAME_END}, .window_id = WINDOW_ID};
	test_assert((premature_end.header.byte_size = sizeof(premature_end), gfx_bytebuf_append(&stream, &premature_end, sizeof(premature_end))) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_ORDER && result.offset == 0 && result.opcode == GFX_OP_LL_FRAME_END);
	test_assert(!find_window(backend, WINDOW_ID));
	stream.offset = 0;
	test_assert(record_setup(&stream) == GFX_OK);
	cmd_texture_destroy_t unsupported = {.tex_id = 100};
	uint32_t              offset      = stream.offset;
	test_assert((unsupported.header.opcode = GFX_OP_LL_TEXTURE_DESTROY, (unsupported.header.byte_size = sizeof(unsupported), gfx_bytebuf_append(&stream, &unsupported, sizeof(unsupported)))) == GFX_OK);
	result = gfx_backend_sdlgpu_execute(backend, bytes, stream.offset - 1, TEST_DATA_TABLE);
	test_assert(result.code == GFX_ERROR_TRUNCATED_RECORD && result.offset == offset && result.opcode == GFX_OP_LL_TEXTURE_DESTROY);
	test_assert(!find_window(backend, WINDOW_ID));
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_OPCODE && result.offset == offset);
	test_assert(result.opcode == GFX_OP_LL_TEXTURE_DESTROY);
	test_assert(!find_window(backend, WINDOW_ID));
	stream.offset = 0;
	cmd_buffer_destroy_t missing = {.buffer_id = 123};
	test_assert((missing.header.opcode = GFX_OP_LL_BUFFER_DESTROY, (missing.header.byte_size = sizeof(missing), gfx_bytebuf_append(&stream, &missing, sizeof(missing)))) == GFX_OK);
	offset = stream.offset;
	test_assert((unsupported.header.opcode = GFX_OP_LL_TEXTURE_DESTROY, (unsupported.header.byte_size = sizeof(unsupported), gfx_bytebuf_append(&stream, &unsupported, sizeof(unsupported)))) == GFX_OK);
	result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_UNSUPPORTED_OPCODE && result.offset == offset && result.opcode == GFX_OP_LL_TEXTURE_DESTROY);
	test_assert(!backend->failed);
	stream.offset = 0;
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	test_assert(record_teardown(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	gfx_backend_sdlgpu_destroy(backend);
}

void GfxGpu_test_frame_failure(void)
{
	uint8_t        bytes[16384];
	gfx_bytebuf_t   stream  = {.buf = bytes, .capacity = sizeof(bytes)};
	gfx_backend_sdlgpu_t *backend = make_backend();
	test_assert(record_setup(&stream) == GFX_OK);
	check(execute_stream(backend, &stream));
	stream.offset = 0;
	cmd_frame_t         frame   = {.window_id = WINDOW_ID};
	cmd_pass_begin_t    pass    = {.color_tex_id = SWAPCHAIN_ID, .clear_flags = GFX_CLEAR_COLOR};
	cmd_bind_pipeline_t missing = {.pipeline_id = 9999};
	gfx_cmd_header_t    end     = {0};
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_BEGIN, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	test_assert((pass.header.opcode = GFX_OP_LL_PASS_BEGIN, (pass.header.byte_size = sizeof(pass), gfx_bytebuf_append(&stream, &pass, sizeof(pass)))) == GFX_OK);
	uint32_t offset = stream.offset;
	test_assert((missing.header.opcode = GFX_OP_LL_BIND_PIPELINE, (missing.header.byte_size = sizeof(missing), gfx_bytebuf_append(&stream, &missing, sizeof(missing)))) == GFX_OK);
	test_assert((end.opcode = GFX_OP_LL_PASS_END, (end.byte_size = sizeof(end), gfx_bytebuf_append(&stream, &end, sizeof(end)))) == GFX_OK);
	test_assert((frame.header.opcode = GFX_OP_LL_FRAME_END, (frame.header.byte_size = sizeof(frame), gfx_bytebuf_append(&stream, &frame, sizeof(frame)))) == GFX_OK);
	gfx_execution_result_t result = execute_stream(backend, &stream);
	test_assert(result.code == GFX_ERROR_INVALID_HANDLE && result.offset == offset);
	test_assert(result.opcode == GFX_OP_LL_BIND_PIPELINE && result.message);
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	test_assert(ctx->windows[WINDOW_ID].acquired_swapchain == NULL);
	stream.offset = 0;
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
