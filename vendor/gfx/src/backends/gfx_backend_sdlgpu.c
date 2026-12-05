#include <gfx/gfx_backend_sdlgpu.h>
#include "../gfx_tier1_internal.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	SDL_Window     *window;
	SDL_GPUTexture *acquired_swapchain;
	gfx_handle_t    swapchain_id;
	uint32_t        width;
	uint32_t        height;
	uint32_t        pipeline_count;
} gpu_window_t;

typedef struct {
	SDL_GPUTexture      *texture;
	gfx_handle_t         owner_window;
	SDL_GPUTextureFormat color_format;
	SDL_GPUTextureFormat depth_format;
	uint32_t             width;
	uint32_t             height;
} gpu_texture_t;

typedef struct {
	SDL_GPUBuffer *buffer;
	uint32_t       size;
	uint32_t       usage_flags;
} gpu_buffer_t;

typedef struct {
	SDL_GPUShader      *shader;
	SDL_GPUShaderFormat format;
	gfx_shader_stage_t  stage;
	uint32_t            sampler_count;
	uint32_t            uniform_buffer_count;
	uint32_t            storage_texture_count;
	uint32_t            storage_buffer_count;
} gpu_shader_t;

typedef struct {
	SDL_GPUGraphicsPipeline *pipeline;
	gfx_handle_t             owner_window;
	uint32_t                 stride;
} gpu_pipeline_t;

typedef struct gfx_backend_sdlgpu {
	SDL_GPUDevice        *device;
	gpu_window_t          windows[GFX_BACKEND_SDLGPU_MAX_HANDLES];
	gpu_texture_t         textures[GFX_BACKEND_SDLGPU_MAX_HANDLES];
	gpu_buffer_t          buffers[GFX_BACKEND_SDLGPU_MAX_HANDLES];
	gpu_shader_t          shaders[GFX_BACKEND_SDLGPU_MAX_HANDLES];
	gpu_pipeline_t        pipelines[GFX_BACKEND_SDLGPU_MAX_HANDLES];
	SDL_GPUCommandBuffer *command;
	SDL_GPURenderPass    *pass;
	SDL_GPUCommandBuffer *upload_command;
	SDL_GPUCopyPass      *copy_pass;
	gfx_handle_t          frame_window;
	gfx_handle_t          bound_pipeline;
	gfx_handle_t          bound_buffer;
	uint32_t              buffer_offset;
	uint32_t              expected_stride;
	bool                  acquired;
	bool                  skipped;
	bool                  failed;
	bool                  managed;
	bool                  managed_invalid;
	uint64_t              managed_session_id;
	uint64_t              managed_epoch;
	uint64_t              managed_next_sequence;
	char                  error[512];
} sdl_backend_t;

static bool valid_handle(gfx_handle_t id)
{
	return id != GFX_NULL_HANDLE && id < GFX_BACKEND_SDLGPU_MAX_HANDLES;
}

static gpu_window_t *find_window(sdl_backend_t *ctx, gfx_handle_t id)
{
	return valid_handle(id) && ctx->windows[id].window ? &ctx->windows[id] : NULL;
}

static gpu_texture_t *find_texture(sdl_backend_t *ctx, gfx_handle_t id)
{
	return valid_handle(id) && (ctx->textures[id].texture || ctx->textures[id].owner_window) ? &ctx->textures[id] : NULL;
}

static gpu_buffer_t *find_buffer(sdl_backend_t *ctx, gfx_handle_t id)
{
	return valid_handle(id) && ctx->buffers[id].buffer ? &ctx->buffers[id] : NULL;
}

static gpu_shader_t *find_shader(sdl_backend_t *ctx, gfx_handle_t id)
{
	return valid_handle(id) && ctx->shaders[id].shader ? &ctx->shaders[id] : NULL;
}

static gpu_pipeline_t *find_pipeline(sdl_backend_t *ctx, gfx_handle_t id)
{
	return valid_handle(id) && ctx->pipelines[id].pipeline ? &ctx->pipelines[id] : NULL;
}

static void release_window(sdl_backend_t *ctx, gpu_window_t *window)
{
	memset(&ctx->textures[window->swapchain_id], 0, sizeof(gpu_texture_t));
	SDL_ReleaseWindowFromGPUDevice(ctx->device, window->window);
	SDL_DestroyWindow(window->window);
	memset(window, 0, sizeof(*window));
}

static void release_pipeline(sdl_backend_t *ctx, gpu_pipeline_t *pipeline)
{
	ctx->windows[pipeline->owner_window].pipeline_count--;
	SDL_ReleaseGPUGraphicsPipeline(ctx->device, pipeline->pipeline);
	memset(pipeline, 0, sizeof(*pipeline));
}

static gfx_result_t fail(sdl_backend_t *ctx, gfx_result_t code, const char *text)
{
	SDL_strlcpy(ctx->error, text, sizeof(ctx->error));
	return code;
}

static gfx_result_t sdl_error(sdl_backend_t *ctx)
{
	return fail(ctx, GFX_ERROR_BACKEND, SDL_GetError());
}

static gfx_result_t flush_uploads(sdl_backend_t *ctx)
{
	if (!ctx->upload_command)
		return GFX_OK;
	SDL_EndGPUCopyPass(ctx->copy_pass);
	ctx->copy_pass                = NULL;
	SDL_GPUCommandBuffer *command = ctx->upload_command;
	ctx->upload_command           = NULL;
	if (!SDL_SubmitGPUCommandBuffer(command))
		return sdl_error(ctx);
	return GFX_OK;
}

static int supports(uint16_t op)
{
	switch (op) {
	case GFX_OP_LL_NOP:
	case GFX_OP_LL_DATA:
	case GFX_OP_LL_WINDOW_CREATE:
	case GFX_OP_LL_WINDOW_RESIZE:
	case GFX_OP_LL_WINDOW_DESTROY:
	case GFX_OP_LL_FRAME_BEGIN:
	case GFX_OP_LL_FRAME_END:
	case GFX_OP_LL_BUFFER_CREATE:
	case GFX_OP_LL_BUFFER_UPLOAD:
	case GFX_OP_LL_BUFFER_DESTROY:
	case GFX_OP_LL_SHADER_CREATE:
	case GFX_OP_LL_SHADER_DESTROY:
	case GFX_OP_LL_PIPELINE_CREATE:
	case GFX_OP_LL_PIPELINE_DESTROY:
	case GFX_OP_LL_PASS_BEGIN:
	case GFX_OP_LL_PASS_END:
	case GFX_OP_LL_SET_VIEWPORT:
	case GFX_OP_LL_BIND_PIPELINE:
	case GFX_OP_LL_BIND_VBUFFER:
	case GFX_OP_LL_DRAW:
		return 1;
	default:
		return 0;
	}
}

static gfx_result_t create_window(sdl_backend_t *ctx, const cmd_window_create_t *c, gfx_data_entry_t data)
{
	if (!valid_handle(c->window_id) || !valid_handle(c->swapchain_tex_id) || find_window(ctx, c->window_id) || find_texture(ctx, c->swapchain_tex_id))
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid or occupied window or texture handle");
	if (!c->width || !c->height || c->present_mode != GFX_PRESENT_VSYNC || (c->window_flags & ~(GFX_WINDOW_RESIZABLE | GFX_WINDOW_HIGH_DPI)) || memchr(data.bytes, 0, data.size))
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "unsupported window parameters");
	char *title = SDL_malloc((size_t)data.size + 1);
	if (!title)
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	memcpy(title, data.bytes, data.size);
	title[data.size]   = 0;
	SDL_WindowFlags flags = 0;
	if (c->window_flags & GFX_WINDOW_RESIZABLE)
		flags |= SDL_WINDOW_RESIZABLE;
	if (c->window_flags & GFX_WINDOW_HIGH_DPI)
		flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
	SDL_Window *window = SDL_CreateWindow(title, c->width, c->height, flags);
	SDL_free(title);
	if (!window)
		return sdl_error(ctx);
	if (!SDL_ClaimWindowForGPUDevice(ctx->device, window)) {
		gfx_result_t result = sdl_error(ctx);
		SDL_DestroyWindow(window);
		return result;
	}
	ctx->windows[c->window_id]         = (gpu_window_t){.window = window, .swapchain_id = c->swapchain_tex_id};
	ctx->textures[c->swapchain_tex_id] = (gpu_texture_t){.owner_window = c->window_id, .color_format = SDL_GetGPUSwapchainTextureFormat(ctx->device, window)};
	return GFX_OK;
}

static gfx_result_t upload_buffer(sdl_backend_t *ctx, const cmd_buffer_upload_t *c, gfx_data_entry_t data)
{
	gpu_buffer_t *r = find_buffer(ctx, c->buffer_id);
	if (!r)
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown buffer");
	uint32_t upload_size = c->size_bytes ? c->size_bytes : data.size;
	if (!data.size || ((c->dst_offset | upload_size) & 3u) ||
	    upload_size < data.size || upload_size - data.size > 3u ||
	    c->dst_offset > r->size || upload_size > r->size - c->dst_offset)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid buffer upload range");
	SDL_GPUTransferBufferCreateInfo info     = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = upload_size};
	SDL_GPUTransferBuffer          *transfer = SDL_CreateGPUTransferBuffer(ctx->device, &info);
	if (!transfer)
		return sdl_error(ctx);
	void *mapped = SDL_MapGPUTransferBuffer(ctx->device, transfer, false);
	if (!mapped) {
		gfx_result_t result = sdl_error(ctx);
		SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
		return result;
	}
	memcpy(mapped, data.bytes, data.size);
	if (upload_size > data.size)
		memset((uint8_t *)mapped + data.size, 0, upload_size - data.size);
	SDL_UnmapGPUTransferBuffer(ctx->device, transfer);
	if (!ctx->upload_command) {
		ctx->upload_command = SDL_AcquireGPUCommandBuffer(ctx->device);
		if (!ctx->upload_command) {
			gfx_result_t result = sdl_error(ctx);
			SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
			return result;
		}
		ctx->copy_pass = SDL_BeginGPUCopyPass(ctx->upload_command);
		if (!ctx->copy_pass) {
			gfx_result_t result = sdl_error(ctx);
			if (!SDL_CancelGPUCommandBuffer(ctx->upload_command))
				SDL_LogError(SDL_LOG_CATEGORY_GPU, "cancel upload: %s", SDL_GetError());
			ctx->upload_command = NULL;
			SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
			return result;
		}
	}
	SDL_GPUTransferBufferLocation source = {.transfer_buffer = transfer};
	SDL_GPUBufferRegion           dest   = {.buffer = r->buffer, .offset = c->dst_offset, .size = upload_size};
	SDL_UploadToGPUBuffer(ctx->copy_pass, &source, &dest, false);
	/* SDL defers disposal until recorded GPU use has finished. */
	SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
	return GFX_OK;
}

static gfx_result_t upload_buffer_batch(sdl_backend_t *ctx, const uint8_t *stream, uint32_t start, uint32_t end,
                                        gfx_data_table_t table, uint32_t *error_offset)
{
	uint32_t total = 0;
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream + start, end - start);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		cmd_buffer_upload_t upload;
		memcpy(&upload, cmd.bytes, sizeof(upload));
		gpu_buffer_t *buffer = find_buffer(ctx, upload.buffer_id);
		gfx_data_entry_t data = table.entries[upload.data_id];
		uint32_t upload_size = upload.size_bytes ? upload.size_bytes : data.size;
		if (!buffer) {
			*error_offset = start + cmd.offset;
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown buffer");
		}
		if (!data.size || ((upload.dst_offset | upload_size) & 3u) ||
		    upload_size < data.size || upload_size - data.size > 3u ||
		    upload.dst_offset > buffer->size || upload_size > buffer->size - upload.dst_offset) {
			*error_offset = start + cmd.offset;
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid buffer upload range");
		}
		if (upload_size > UINT32_MAX - total) {
			*error_offset = start + cmd.offset;
			return fail(ctx, GFX_ERROR_SIZE_OVERFLOW, "buffer upload batch is too large");
		}
		total += upload_size;
	}
	if (iter.result.code != GFX_OK)
		return fail(ctx, iter.result.code, "invalid upload batch");

	SDL_GPUTransferBufferCreateInfo info = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = total};
	SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(ctx->device, &info);
	if (!transfer)
		return sdl_error(ctx);
	void *mapped = SDL_MapGPUTransferBuffer(ctx->device, transfer, false);
	if (!mapped) {
		gfx_result_t result = sdl_error(ctx);
		SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
		return result;
	}

	uint32_t transfer_offset = 0;
	iter = gfx_cmd_iter(stream + start, end - start);
	while (gfx_cmd_next(&iter, &cmd)) {
		cmd_buffer_upload_t upload;
		memcpy(&upload, cmd.bytes, sizeof(upload));
		gfx_data_entry_t data = table.entries[upload.data_id];
		uint32_t upload_size = upload.size_bytes ? upload.size_bytes : data.size;
		memcpy((uint8_t *)mapped + transfer_offset, data.bytes, data.size);
		if (upload_size > data.size)
			memset((uint8_t *)mapped + transfer_offset + data.size, 0, upload_size - data.size);
		transfer_offset += upload_size;
	}
	SDL_UnmapGPUTransferBuffer(ctx->device, transfer);
	if (!ctx->upload_command) {
		ctx->upload_command = SDL_AcquireGPUCommandBuffer(ctx->device);
		if (!ctx->upload_command) {
			gfx_result_t result = sdl_error(ctx);
			SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
			return result;
		}
		ctx->copy_pass = SDL_BeginGPUCopyPass(ctx->upload_command);
		if (!ctx->copy_pass) {
			gfx_result_t result = sdl_error(ctx);
			if (!SDL_CancelGPUCommandBuffer(ctx->upload_command))
				SDL_LogError(SDL_LOG_CATEGORY_GPU, "cancel upload: %s", SDL_GetError());
			ctx->upload_command = NULL;
			SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
			return result;
		}
	}

	transfer_offset = 0;
	iter = gfx_cmd_iter(stream + start, end - start);
	while (gfx_cmd_next(&iter, &cmd)) {
		cmd_buffer_upload_t upload;
		memcpy(&upload, cmd.bytes, sizeof(upload));
		gfx_data_entry_t data = table.entries[upload.data_id];
		uint32_t upload_size = upload.size_bytes ? upload.size_bytes : data.size;
		gpu_buffer_t *buffer = find_buffer(ctx, upload.buffer_id);
		SDL_GPUTransferBufferLocation source = {.transfer_buffer = transfer, .offset = transfer_offset};
		SDL_GPUBufferRegion dest = {.buffer = buffer->buffer, .offset = upload.dst_offset, .size = upload_size};
		SDL_UploadToGPUBuffer(ctx->copy_pass, &source, &dest, false);
		transfer_offset += upload_size;
	}
	SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
	return GFX_OK;
}

static gfx_result_t create_shader(sdl_backend_t *ctx, const cmd_shader_create_t *c, gfx_data_entry_t code_data, gfx_data_entry_t entry_data)
{
	if (!valid_handle(c->shader_id) || find_shader(ctx, c->shader_id))
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid or occupied shader handle");
	if (c->format != GFX_SHADER_SPIRV || code_data.size < 20 || (code_data.size & 3u) || !entry_data.size || memchr(entry_data.bytes, 0, entry_data.size) || (c->stage != GFX_STAGE_VERTEX && c->stage != GFX_STAGE_FRAGMENT) || c->sampler_count || c->storage_texture_count || c->storage_buffer_count || c->uniform_buffer_count)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "unsupported shader parameters");
	uint32_t magic;
	memcpy(&magic, code_data.bytes, sizeof(magic));
	if (magic != 0x07230203u)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid SPIR-V magic");
	char    *entry = SDL_malloc((size_t)entry_data.size + 1);
	uint8_t *code  = SDL_malloc(code_data.size);
	if (!entry || !code) {
		SDL_free(entry);
		SDL_free(code);
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	}
	memcpy(code, code_data.bytes, code_data.size);
	memcpy(entry, entry_data.bytes, entry_data.size);
	entry[entry_data.size]       = 0;
	SDL_GPUShaderCreateInfo info   = {.code = code, .code_size = code_data.size, .entrypoint = entry, .format = SDL_GPU_SHADERFORMAT_SPIRV, .stage = c->stage == GFX_STAGE_VERTEX ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT, .num_samplers = c->sampler_count, .num_uniform_buffers = c->uniform_buffer_count, .num_storage_textures = c->storage_texture_count, .num_storage_buffers = c->storage_buffer_count};
	SDL_GPUShader          *shader = SDL_CreateGPUShader(ctx->device, &info);
	SDL_free(code);
	SDL_free(entry);
	if (!shader)
		return sdl_error(ctx);
	ctx->shaders[c->shader_id] = (gpu_shader_t){.shader = shader, .format = info.format, .stage = c->stage, .sampler_count = c->sampler_count, .uniform_buffer_count = c->uniform_buffer_count, .storage_texture_count = c->storage_texture_count, .storage_buffer_count = c->storage_buffer_count};
	return GFX_OK;
}

static gfx_result_t create_pipeline(sdl_backend_t *ctx, const cmd_pipeline_create_t *c, const uint8_t *payload)
{
	if (!valid_handle(c->pipeline_id) || find_pipeline(ctx, c->pipeline_id))
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid or occupied pipeline handle");
	gpu_shader_t *vs     = find_shader(ctx, c->vs_id);
	gpu_shader_t *fs     = find_shader(ctx, c->fs_id);
	gpu_window_t *window = find_window(ctx, c->target_window_id);
	if (!vs || !fs || !window || vs->stage != GFX_STAGE_VERTEX || fs->stage != GFX_STAGE_FRAGMENT)
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid pipeline shader or window");
	if (!c->attr_count || c->attr_count > 16 || !c->vertex_stride || (c->vertex_stride & 3u) || c->topology != GFX_TOPOLOGY_TRIANGLES || c->cull_mode != GFX_CULL_NONE || c->depth_test != GFX_DEPTH_OFF || c->blend_mode != GFX_BLEND_OPAQUE)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "unsupported pipeline state");
	SDL_GPUVertexAttribute attrs[16];
	for (uint32_t i = 0; i < c->attr_count; i++) {
		gfx_vertex_attr_t attr;
		memcpy(&attr, payload + i * sizeof(attr), sizeof(attr));
		SDL_GPUVertexElementFormat format;
		uint32_t                   size;
		switch (attr.format) {
		case GFX_ATTR_FLOAT:
			format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
			size   = 4;
			break;
		case GFX_ATTR_FLOAT2:
			format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
			size   = 8;
			break;
		case GFX_ATTR_FLOAT3:
			format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
			size   = 12;
			break;
		case GFX_ATTR_FLOAT4:
			format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
			size   = 16;
			break;
		default:
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "unsupported vertex format");
		}
		if (attr.location >= 16 || (attr.offset & 3u) || attr.offset > c->vertex_stride || size > (uint32_t)c->vertex_stride - attr.offset)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "attribute exceeds vertex stride");
		for (uint32_t j = 0; j < i; j++)
			if (attrs[j].location == attr.location)
				return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "duplicate attribute location");
		attrs[i] = (SDL_GPUVertexAttribute){.location = attr.location, .buffer_slot = 0, .format = format, .offset = attr.offset};
	}
	SDL_GPUVertexBufferDescription vertex            = {.slot = 0, .pitch = c->vertex_stride, .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX};
	SDL_GPUColorTargetDescription  target            = {.format = SDL_GetGPUSwapchainTextureFormat(ctx->device, window->window)};
	ctx->textures[window->swapchain_id].color_format = target.format;
	SDL_GPUGraphicsPipelineCreateInfo info           = {.vertex_shader = vs->shader, .fragment_shader = fs->shader, .vertex_input_state = {.vertex_buffer_descriptions = &vertex, .num_vertex_buffers = 1, .vertex_attributes = attrs, .num_vertex_attributes = c->attr_count}, .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST, .rasterizer_state = {.fill_mode = SDL_GPU_FILLMODE_FILL, .cull_mode = SDL_GPU_CULLMODE_NONE, .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE, .enable_depth_clip = true}, .multisample_state = {.sample_count = SDL_GPU_SAMPLECOUNT_1}, .target_info = {.color_target_descriptions = &target, .num_color_targets = 1}};
	SDL_GPUGraphicsPipeline          *pipeline       = SDL_CreateGPUGraphicsPipeline(ctx->device, &info);
	if (!pipeline)
		return sdl_error(ctx);
	ctx->pipelines[c->pipeline_id] = (gpu_pipeline_t){.pipeline = pipeline, .owner_window = c->target_window_id, .stride = c->vertex_stride};
	window->pipeline_count++;
	return GFX_OK;
}

static gfx_result_t execute_record(sdl_backend_t *ctx, uint16_t op, const uint8_t *record, gfx_data_table_t table)
{
	gfx_cmd_header_t header;
	memcpy(&header, record, sizeof(header));
	if (header.flags)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "command flags are not supported");
	if (ctx->frame_window && op >= GFX_OP_LL_WINDOW_CREATE && op <= GFX_OP_LL_PIPELINE_DESTROY && op != GFX_OP_LL_FRAME_BEGIN && op != GFX_OP_LL_FRAME_END && op != GFX_OP_LL_DATA)
		return fail(ctx, GFX_ERROR_INVALID_ORDER, "resource operations are not supported inside frames");
#define READ(type)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                    \
	type c;                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           \
	memcpy(&c, record, sizeof(c))
	switch (op) {
	case GFX_OP_LL_NOP:
		return GFX_OK;
	case GFX_OP_LL_DATA:
		return GFX_OK;
	case GFX_OP_LL_WINDOW_CREATE: {
		READ(cmd_window_create_t);
		return create_window(ctx, &c, table.entries[c.title_data_id]);
	}
	case GFX_OP_LL_WINDOW_RESIZE: {
		READ(cmd_window_resize_t);
		gpu_window_t *r = find_window(ctx, c.window_id);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown window");
		if (!c.width || !c.height)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid window size");
		if (!SDL_SetWindowSize(r->window, c.width, c.height))
			return sdl_error(ctx);
		return GFX_OK;
	}
	case GFX_OP_LL_WINDOW_DESTROY: {
		READ(cmd_window_destroy_t);
		gpu_window_t *w = find_window(ctx, c.window_id);
		if (!w)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown window");
		if (w->pipeline_count)
			return fail(ctx, GFX_ERROR_INVALID_ORDER, "destroy window pipelines first");
		if (!SDL_WaitForGPUIdle(ctx->device))
			return sdl_error(ctx);
		release_window(ctx, w);
		return GFX_OK;
	}
	case GFX_OP_LL_BUFFER_CREATE: {
		READ(cmd_buffer_create_t);
		if (!valid_handle(c.buffer_id) || find_buffer(ctx, c.buffer_id))
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid or occupied buffer handle");
		if (!c.size_bytes || c.usage_flags != GFX_BUFFER_VERTEX)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "only vertex buffers are supported");
		SDL_GPUBufferCreateInfo info   = {.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = c.size_bytes};
		SDL_GPUBuffer          *buffer = SDL_CreateGPUBuffer(ctx->device, &info);
		if (!buffer)
			return sdl_error(ctx);
		ctx->buffers[c.buffer_id] = (gpu_buffer_t){.buffer = buffer, .size = c.size_bytes, .usage_flags = c.usage_flags};
		return GFX_OK;
	}
	case GFX_OP_LL_BUFFER_UPLOAD: {
		READ(cmd_buffer_upload_t);
		return upload_buffer(ctx, &c, table.entries[c.data_id]);
	}
	case GFX_OP_LL_SHADER_CREATE: {
		READ(cmd_shader_create_t);
		return create_shader(ctx, &c, table.entries[c.code_data_id], table.entries[c.entrypoint_data_id]);
	}
	case GFX_OP_LL_PIPELINE_CREATE: {
		READ(cmd_pipeline_create_t);
		return create_pipeline(ctx, &c, table.entries[c.attrs_data_id].bytes);
	}
	case GFX_OP_LL_BUFFER_DESTROY: {
		READ(cmd_buffer_destroy_t);
		gpu_buffer_t *r = find_buffer(ctx, c.buffer_id);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown buffer");
		SDL_ReleaseGPUBuffer(ctx->device, r->buffer);
		memset(r, 0, sizeof(*r));
		return GFX_OK;
	}
	case GFX_OP_LL_SHADER_DESTROY: {
		READ(cmd_shader_destroy_t);
		gpu_shader_t *r = find_shader(ctx, c.shader_id);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown shader");
		SDL_ReleaseGPUShader(ctx->device, r->shader);
		memset(r, 0, sizeof(*r));
		return GFX_OK;
	}
	case GFX_OP_LL_PIPELINE_DESTROY: {
		READ(cmd_pipeline_destroy_t);
		gpu_pipeline_t *r = find_pipeline(ctx, c.pipeline_id);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown pipeline");
		release_pipeline(ctx, r);
		return GFX_OK;
	}
	case GFX_OP_LL_FRAME_BEGIN: {
		READ(cmd_frame_t);
		gpu_window_t *w = find_window(ctx, c.window_id);
		if (!w)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown frame window");
		ctx->frame_window = c.window_id;
		ctx->command      = SDL_AcquireGPUCommandBuffer(ctx->device);
		if (!ctx->command)
			return sdl_error(ctx);
		if (!SDL_WaitAndAcquireGPUSwapchainTexture(ctx->command, w->window, &w->acquired_swapchain, &w->width, &w->height))
			return sdl_error(ctx);
		gpu_texture_t *texture = &ctx->textures[w->swapchain_id];
		texture->width         = w->width;
		texture->height        = w->height;
		ctx->acquired          = w->acquired_swapchain != NULL;
		ctx->skipped           = !ctx->acquired;
		return GFX_OK;
	}
	case GFX_OP_LL_FRAME_END: {
		gpu_window_t *w = &ctx->windows[ctx->frame_window];
		if (!SDL_SubmitGPUCommandBuffer(ctx->command)) {
			ctx->command          = NULL;
			w->acquired_swapchain = NULL;
			return sdl_error(ctx);
		}
		ctx->command          = NULL;
		ctx->frame_window     = 0;
		w->acquired_swapchain = NULL;
		ctx->acquired         = false;
		ctx->skipped          = false;
		return GFX_OK;
	}
	case GFX_OP_LL_PASS_BEGIN: {
		READ(cmd_pass_begin_t);
		gpu_texture_t *s = find_texture(ctx, c.color_tex_id);
		if (!s || s->owner_window != ctx->frame_window)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "pass target is not the frame swapchain");
		if (c.depth_tex_id || c.clear_flags != GFX_CLEAR_COLOR || !isfinite(c.clear_rgba[0]) || !isfinite(c.clear_rgba[1]) || !isfinite(c.clear_rgba[2]) || !isfinite(c.clear_rgba[3]))
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "only color-cleared swapchain passes are supported");
		ctx->bound_pipeline = 0;
		ctx->bound_buffer   = 0;
		ctx->expected_stride = 0;
		if (ctx->skipped)
			return GFX_OK;
		SDL_GPUColorTargetInfo target = {.texture = ctx->windows[ctx->frame_window].acquired_swapchain, .clear_color = {c.clear_rgba[0], c.clear_rgba[1], c.clear_rgba[2], c.clear_rgba[3]}, .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE};
		ctx->pass                     = SDL_BeginGPURenderPass(ctx->command, &target, 1, NULL);
		if (!ctx->pass)
			return sdl_error(ctx);
		return GFX_OK;
	}
	case GFX_OP_LL_PASS_END:
		if (!ctx->skipped) {
			SDL_EndGPURenderPass(ctx->pass);
			ctx->pass = NULL;
		}
		return GFX_OK;
	case GFX_OP_LL_SET_VIEWPORT: {
		READ(cmd_set_viewport_t);
		if (!isfinite(c.x) || !isfinite(c.y) || !isfinite(c.width) || !isfinite(c.height) || !isfinite(c.min_depth) || !isfinite(c.max_depth) || c.width <= 0 || c.height <= 0 || c.min_depth < 0 || c.max_depth > 1 || c.min_depth > c.max_depth)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid viewport");
		if (!ctx->skipped) {
			SDL_GPUViewport v = {c.x, c.y, c.width, c.height, c.min_depth, c.max_depth};
			SDL_SetGPUViewport(ctx->pass, &v);
		}
		return GFX_OK;
	}
	case GFX_OP_LL_BIND_PIPELINE: {
		READ(cmd_bind_pipeline_t);
		gpu_pipeline_t *r = find_pipeline(ctx, c.pipeline_id);
		if (!r || r->owner_window != ctx->frame_window)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid pipeline for window");
		ctx->bound_pipeline = c.pipeline_id;
		if (!ctx->skipped)
			SDL_BindGPUGraphicsPipeline(ctx->pass, r->pipeline);
		return GFX_OK;
	}
	case GFX_OP_LL_BIND_VBUFFER: {
		READ(cmd_bind_vbuffer_t);
		gpu_buffer_t *r = find_buffer(ctx, c.buffer_id);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown vertex buffer");
		if (c.slot || (c.offset_bytes & 3u) || c.offset_bytes >= r->size)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid vertex buffer binding");
		ctx->bound_buffer  = c.buffer_id;
		ctx->buffer_offset = c.offset_bytes;
		ctx->expected_stride = c.expected_stride;
		if (!ctx->skipped) {
			SDL_GPUBufferBinding binding = {.buffer = r->buffer, .offset = c.offset_bytes};
			SDL_BindGPUVertexBuffers(ctx->pass, 0, &binding, 1);
		}
		return GFX_OK;
	}
	case GFX_OP_LL_DRAW: {
		READ(cmd_draw_t);
		gpu_pipeline_t *p = find_pipeline(ctx, ctx->bound_pipeline);
		gpu_buffer_t   *b = find_buffer(ctx, ctx->bound_buffer);
		if (!p || !b)
			return fail(ctx, GFX_ERROR_INVALID_ORDER, "draw requires a pipeline and vertex buffer");
		if (ctx->expected_stride && ctx->expected_stride != p->stride)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "vertex stride does not match pipeline");
		if (((uint64_t)c.first_vertex + c.vertex_count) * p->stride > b->size - ctx->buffer_offset)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "draw exceeds vertex buffer");
		if (!ctx->skipped)
			SDL_DrawGPUPrimitives(ctx->pass, c.vertex_count, 1, c.first_vertex, 0);
		return GFX_OK;
	}
	default:
		return fail(ctx, GFX_ERROR_UNSUPPORTED_OPCODE, "unsupported opcode");
	}
#undef READ
}

static gfx_result_t execute(sdl_backend_t *ctx, uint16_t op, const void *record, uint32_t *skipped_frames, const char **message, gfx_data_table_t table)
{
	if (ctx->failed) {
		*message = "backend is unusable after an execution failure";
		return GFX_ERROR_BACKEND;
	}
	bool         skipped = ctx->skipped;
	gfx_result_t result  = (op == GFX_OP_LL_BUFFER_UPLOAD || op == GFX_OP_LL_DATA) ? GFX_OK : flush_uploads(ctx);
	if (result == GFX_OK)
		result = execute_record(ctx, op, record, table);
	if (result == GFX_OK && op == GFX_OP_LL_FRAME_END && skipped)
		(*skipped_frames)++;
	if (result != GFX_OK) {
		ctx->failed = true;
		if (ctx->upload_command) {
			char original_error[sizeof(ctx->error)];
			SDL_strlcpy(original_error, ctx->error, sizeof(original_error));
			if (flush_uploads(ctx) != GFX_OK)
				SDL_LogError(SDL_LOG_CATEGORY_GPU, "upload flush after error failed: %s", ctx->error);
			SDL_strlcpy(ctx->error, original_error, sizeof(ctx->error));
		}
		if (ctx->pass) {
			SDL_EndGPURenderPass(ctx->pass);
			ctx->pass = NULL;
		}
		if (ctx->command) {
			bool ok = ctx->acquired ? SDL_SubmitGPUCommandBuffer(ctx->command) : SDL_CancelGPUCommandBuffer(ctx->command);
			if (!ok)
				SDL_LogError(SDL_LOG_CATEGORY_GPU, "frame cleanup failed: %s", SDL_GetError());
			ctx->command = NULL;
		}
		if (ctx->frame_window)
			ctx->windows[ctx->frame_window].acquired_swapchain = NULL;
		*message = ctx->error;
	}
	return result;
}

static gfx_result_t end_stream(sdl_backend_t *ctx, const char **message)
{
	if (ctx->failed) {
		*message = "backend is unusable after an execution failure";
		return GFX_ERROR_BACKEND;
	}
	gfx_result_t result = flush_uploads(ctx);
	if (result != GFX_OK) {
		ctx->failed = true;
		*message    = ctx->error;
	}
	return result;
}

static gfx_execution_result_t execute_validated(gfx_backend_sdlgpu_t *backend, const void *stream, uint32_t size, gfx_data_table_t table)
{
	gfx_execution_result_t result = {.code = GFX_OK, .opcode = UINT16_MAX};
	gfx_cmd_iter_t iter = gfx_cmd_iter(stream, size);
	gfx_cmd_view_t cmd;
	const uint8_t *bytes = stream;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (!supports(cmd.header.opcode)) {
			result.code = GFX_ERROR_UNSUPPORTED_OPCODE;
			result.offset = cmd.offset;
			result.opcode = cmd.header.opcode;
			return result;
		}
	}
	iter = gfx_cmd_iter(stream, size);
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_LL_BUFFER_UPLOAD) {
			uint32_t start = cmd.offset, end = iter.offset;
			gfx_cmd_iter_t batch = gfx_cmd_iter(bytes + start, size - start);
			gfx_cmd_view_t upload;
			while (gfx_cmd_next(&batch, &upload)) {
				if (upload.header.opcode != GFX_OP_LL_BUFFER_UPLOAD)
					break;
				end = start + batch.offset;
			}
			uint32_t error_offset = start;
			result.code = upload_buffer_batch((sdl_backend_t *)backend, bytes, start, end, table, &error_offset);
			if (result.code != GFX_OK) {
				sdl_backend_t *ctx = (sdl_backend_t *)backend;
				result.offset = error_offset;
				result.opcode = GFX_OP_LL_BUFFER_UPLOAD;
				ctx->failed = true;
				if (ctx->upload_command) {
					char original_error[sizeof(ctx->error)];
					SDL_strlcpy(original_error, ctx->error, sizeof(original_error));
					if (flush_uploads(ctx) != GFX_OK)
						SDL_LogError(SDL_LOG_CATEGORY_GPU, "upload flush after error failed: %s", ctx->error);
					SDL_strlcpy(ctx->error, original_error, sizeof(ctx->error));
				}
				if (ctx->pass) {
					SDL_EndGPURenderPass(ctx->pass);
					ctx->pass = NULL;
				}
				if (ctx->command) {
					bool ok = ctx->acquired ? SDL_SubmitGPUCommandBuffer(ctx->command) : SDL_CancelGPUCommandBuffer(ctx->command);
					if (!ok)
						SDL_LogError(SDL_LOG_CATEGORY_GPU, "frame cleanup failed: %s", SDL_GetError());
					ctx->command = NULL;
				}
				if (ctx->frame_window)
					ctx->windows[ctx->frame_window].acquired_swapchain = NULL;
				result.message = ctx->error;
				return result;
			}
			while (iter.offset < end)
				gfx_cmd_next(&iter, &cmd);
			continue;
		}
		result.code = execute(backend, cmd.header.opcode, cmd.bytes, &result.skipped_frames, &result.message, table);
		if (result.code != GFX_OK) {
			result.offset = cmd.offset;
			result.opcode = cmd.header.opcode;
			return result;
		}
	}
	result.offset = size;
	result.code = end_stream(backend, &result.message);
	return result;
}

gfx_execution_result_t gfx_backend_sdlgpu_execute(gfx_backend_sdlgpu_t *backend, const void *stream, uint32_t size, gfx_data_table_t table)
{
	gfx_execution_result_t result = {.code = GFX_OK, .opcode = UINT16_MAX};
	if (!backend) {
		result.code = GFX_ERROR_INVALID_ARGUMENT;
		return result;
	}
	if (((sdl_backend_t *)backend)->managed) {
		result.code = GFX_ERROR_INVALID_ORDER;
		return result;
	}
	gfx_validation_result_t validation = gfx_validate_stream(stream, size, table);
	if (validation.code != GFX_OK) {
		result.code = validation.code;
		result.offset = validation.offset;
		result.opcode = validation.opcode;
		return result;
	}
	return execute_validated(backend, stream, size, table);
}

gfx_compiled_execution_result_t gfx_backend_sdlgpu_execute_compiled(gfx_backend_sdlgpu_t *backend, const gfx_compiled_stream_t *compiled, gfx_data_table_t table)
{
	gfx_validation_result_t validation = gfx_compiled_validate(compiled, table);
	if (validation.code != GFX_OK) {
		gfx_compiled_execution_result_t result = {
			.execution = {.code = validation.code, .offset = validation.offset, .opcode = validation.opcode},
			.input_offset = UINT32_MAX, .input_opcode = UINT16_MAX
		};
		return result;
	}
	if (!backend) {
		gfx_compiled_execution_result_t result = {
			.execution = {.code = GFX_ERROR_INVALID_ARGUMENT, .opcode = UINT16_MAX},
			.input_offset = UINT32_MAX, .input_opcode = UINT16_MAX
		};
		return result;
	}
	if (((sdl_backend_t *)backend)->managed) {
		gfx_compiled_execution_result_t result = {
			.execution = {.code = GFX_ERROR_INVALID_ORDER, .opcode = UINT16_MAX},
			.input_offset = UINT32_MAX, .input_opcode = UINT16_MAX
		};
		return result;
	}
	return gfx_compiled_map_result(compiled, execute_validated(backend, compiled->bytes, compiled->size, table));
}

static bool backend_is_empty(const sdl_backend_t *ctx)
{
	if (ctx->command || ctx->pass || ctx->upload_command || ctx->copy_pass || ctx->frame_window ||
	    ctx->failed || ctx->acquired || ctx->skipped)
		return false;
	for (uint32_t i = 1; i < GFX_BACKEND_SDLGPU_MAX_HANDLES; i++)
		if (ctx->windows[i].window || ctx->textures[i].texture || ctx->textures[i].owner_window ||
		    ctx->buffers[i].buffer || ctx->shaders[i].shader || ctx->pipelines[i].pipeline)
			return false;
	return true;
}

static void managed_invalidate(gfx_managed_session_t *session)
{
	if (!session || !session->backend || !session->compiler)
		return;
	sdl_backend_t *ctx = (sdl_backend_t *)session->backend;
	ctx->managed_invalid = true;
	session->compiler->invalid = true;
	gfx_tier1_discard_submissions(session->compiler);
	session->active = false;
}

gfx_result_t gfx_backend_sdlgpu_managed_session_init(gfx_managed_session_t *session, gfx_backend_sdlgpu_t *backend, gfx_tier1_compiler_t *compiler)
{
	if (!session || !backend || !compiler || !compiler->initialized || compiler->invalid ||
	    compiler->pending_submissions || compiler->next_sequence != 1)
		return GFX_ERROR_INVALID_ARGUMENT;
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	if (ctx->managed || !backend_is_empty(ctx))
		return GFX_ERROR_INVALID_ORDER;
	for (uint32_t i = 1; i < compiler->pipeline_capacity; i++)
		if (compiler->pipelines[i].alive)
			return GFX_ERROR_INVALID_ORDER;
	if (compiler->scratch_capacity)
		return GFX_ERROR_INVALID_ORDER;
	if (compiler->managed || !valid_handle(compiler->scratch_buffer_id))
		return GFX_ERROR_INVALID_ARGUMENT;
	ctx->managed = true;
	ctx->managed_invalid = false;
	ctx->managed_session_id = compiler->session_id;
	ctx->managed_epoch = compiler->epoch;
	ctx->managed_next_sequence = 1;
	compiler->managed = true;
	*session = (gfx_managed_session_t){
		.backend = backend, .compiler = compiler, .next_sequence = 1, .active = true
	};
	return GFX_OK;
}

gfx_compiled_execution_result_t gfx_backend_sdlgpu_managed_execute(gfx_managed_session_t *session, const gfx_compiled_stream_t *compiled, gfx_data_table_t table)
{
	gfx_compiled_execution_result_t result = {
		.execution = {.code = GFX_ERROR_INVALID_ARGUMENT, .opcode = UINT16_MAX},
		.input_offset = UINT32_MAX, .input_opcode = UINT16_MAX
	};
	if (!session || !session->backend || !session->compiler || !session->active)
		return result;
	if (!compiled) {
		managed_invalidate(session);
		return result;
	}
	sdl_backend_t *ctx = (sdl_backend_t *)session->backend;
	if (!ctx->managed || ctx->managed_invalid || session->compiler->invalid ||
	    compiled->session_id != ctx->managed_session_id || compiled->epoch != ctx->managed_epoch ||
	    compiled->sequence != session->next_sequence || compiled->sequence != ctx->managed_next_sequence ||
	    !session->compiler->pending_submissions || !session->compiler->submissions ||
	    compiled->bytes != session->compiler->submissions->compiled.bytes ||
	    compiled->seal != session->compiler->submissions->compiled.seal) {
		result.execution.code = GFX_ERROR_INVALID_ORDER;
		managed_invalidate(session);
		return result;
	}
	gfx_validation_result_t validation = gfx_compiled_validate(compiled, table);
	if (validation.code != GFX_OK) {
		result.execution.code = validation.code;
		result.execution.offset = validation.offset;
		result.execution.opcode = validation.opcode;
		managed_invalidate(session);
		return result;
	}
	result = gfx_compiled_map_result(compiled, execute_validated(session->backend, compiled->bytes, compiled->size, table));
	if (result.execution.code != GFX_OK) {
		managed_invalidate(session);
		return result;
	}
	session->next_sequence++;
	ctx->managed_next_sequence++;
	gfx_tier1_retire_submission(session->compiler);
	return result;
}

gfx_result_t gfx_backend_sdlgpu_managed_cancel(gfx_managed_session_t *session)
{
	if (!session || !session->active || !session->backend || !session->compiler)
		return GFX_ERROR_INVALID_ARGUMENT;
	managed_invalidate(session);
	return GFX_OK;
}

gfx_result_t gfx_backend_sdlgpu_managed_session_close(gfx_managed_session_t *session)
{
	if (!session || !session->backend || !session->compiler)
		return GFX_ERROR_INVALID_ARGUMENT;
	if (!session->active)
		return GFX_ERROR_INVALID_ORDER;
	sdl_backend_t *ctx = (sdl_backend_t *)session->backend;
	gfx_tier1_compiler_t *compiler = session->compiler;
	if (!ctx->managed || ctx->managed_invalid || compiler->invalid)
		return GFX_ERROR_INVALID_ORDER;
	if (compiler->pending_submissions) {
		managed_invalidate(session);
		return GFX_ERROR_INVALID_ORDER;
	}
	if (compiler->scratch_capacity) {
		cmd_buffer_destroy_t destroy = {
			.header = {.opcode = GFX_OP_LL_BUFFER_DESTROY, .byte_size = sizeof(destroy)},
			.buffer_id = compiler->scratch_buffer_id
		};
		gfx_execution_result_t execution = execute_validated(session->backend, &destroy, sizeof(destroy), (gfx_data_table_t){0});
		if (execution.code != GFX_OK) {
			managed_invalidate(session);
			return execution.code;
		}
		compiler->scratch_capacity = 0;
	}
	if (!backend_is_empty(ctx)) {
		managed_invalidate(session);
		return GFX_ERROR_INVALID_ORDER;
	}
	ctx->managed = false;
	compiler->managed = false;
	session->active = false;
	return GFX_OK;
}

void gfx_backend_sdlgpu_destroy(gfx_backend_sdlgpu_t *backend)
{
	if (!backend)
		return;
	sdl_backend_t *ctx = backend;
	if (!SDL_WaitForGPUIdle(ctx->device))
		SDL_LogError(SDL_LOG_CATEGORY_GPU, "GPU wait failed: %s", SDL_GetError());
	for (uint32_t i = 1; i < GFX_BACKEND_SDLGPU_MAX_HANDLES; i++) {
		if (ctx->pipelines[i].pipeline)
			release_pipeline(ctx, &ctx->pipelines[i]);
		if (ctx->shaders[i].shader)
			SDL_ReleaseGPUShader(ctx->device, ctx->shaders[i].shader);
		if (ctx->buffers[i].buffer)
			SDL_ReleaseGPUBuffer(ctx->device, ctx->buffers[i].buffer);
		if (ctx->textures[i].texture)
			SDL_ReleaseGPUTexture(ctx->device, ctx->textures[i].texture);
	}
	for (uint32_t i = 1; i < GFX_BACKEND_SDLGPU_MAX_HANDLES; i++)
		if (ctx->windows[i].window)
			release_window(ctx, &ctx->windows[i]);
	SDL_DestroyGPUDevice(ctx->device);
	SDL_free(ctx);
}

gfx_backend_sdlgpu_t *gfx_backend_sdlgpu_create(const char **error)
{
	sdl_backend_t *ctx = SDL_calloc(1, sizeof(*ctx));
	if (!ctx) {
		if (error)
			*error = "out of memory";
		return NULL;
	}
	ctx->device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
	if (!ctx->device) {
		if (error)
			*error = SDL_GetError();
		SDL_free(ctx);
		return NULL;
	}
	return ctx;
}
