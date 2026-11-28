#include "gfx_sdl_gpu.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef enum { WINDOW,
	SWAPCHAIN,
	BUFFER,
	SHADER,
	PIPELINE } resource_kind_t;

typedef struct resource {
	gfx_handle_t     id;
	resource_kind_t  kind;
	struct resource *next;
	union {
		SDL_Window              *window;
		SDL_GPUBuffer           *buffer;
		SDL_GPUShader           *shader;
		SDL_GPUGraphicsPipeline *pipeline;
	} object;
	gfx_handle_t owner;
	uint32_t     size;
	uint32_t     stride;
	uint8_t      stage;
} resource_t;

typedef struct {
	gfx_backend_t         base;
	SDL_GPUDevice        *device;
	resource_t           *resources;
	SDL_GPUCommandBuffer *command;
	SDL_GPURenderPass    *pass;
	SDL_GPUTexture       *swapchain;
	gfx_handle_t          frame_window;
	gfx_handle_t          bound_pipeline;
	gfx_handle_t          bound_buffer;
	uint32_t              buffer_offset;
	uint32_t              width;
	uint32_t              height;
	bool                  acquired;
	bool                  skipped;
	bool                  failed;
	char                  error[512];
} sdl_backend_t;

static resource_t *find(sdl_backend_t *ctx, gfx_handle_t id, resource_kind_t kind)
{
	for (resource_t *r = ctx->resources; r; r = r->next) {
		if (r->id == id && r->kind == kind)
			return r;
	}
	return NULL;
}

static bool available(sdl_backend_t *ctx, gfx_handle_t id)
{
	if (!id)
		return false;
	for (resource_t *r = ctx->resources; r; r = r->next) {
		if (r->id == id)
			return false;
	}
	return true;
}

static resource_t *add(sdl_backend_t *ctx, gfx_handle_t id, resource_kind_t kind)
{
	resource_t *r = SDL_calloc(1, sizeof(*r));
	if (r) {
		r->id          = id;
		r->kind        = kind;
		r->next        = ctx->resources;
		ctx->resources = r;
	}
	return r;
}

static void release(sdl_backend_t *ctx, resource_t *r)
{
	resource_t **p = &ctx->resources;
	while (*p != r)
		p = &(*p)->next;
	*p = r->next;
	switch (r->kind) {
	case WINDOW:
		SDL_ReleaseWindowFromGPUDevice(ctx->device, r->object.window);
		SDL_DestroyWindow(r->object.window);
		break;
	case BUFFER:
		SDL_ReleaseGPUBuffer(ctx->device, r->object.buffer);
		break;
	case SHADER:
		SDL_ReleaseGPUShader(ctx->device, r->object.shader);
		break;
	case PIPELINE:
		SDL_ReleaseGPUGraphicsPipeline(ctx->device, r->object.pipeline);
		break;
	case SWAPCHAIN:
		break;
	}
	SDL_free(r);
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

static int supports(gfx_backend_t *backend, uint16_t op)
{
	(void)backend;
	switch (op) {
	case GFX_OP_LL_NOP:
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

static gfx_result_t create_window(sdl_backend_t *ctx, const cmd_window_create_t *c, const uint8_t *payload)
{
	if (!available(ctx, c->window_id) || !available(ctx, c->swapchain_tex_id) ||
	    c->window_id == c->swapchain_tex_id)
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "window or swapchain handle already in use");
	if (!c->width || !c->height || c->present_mode != GFX_PRESENT_VSYNC ||
	    (c->window_flags & ~(GFX_WINDOW_RESIZABLE | GFX_WINDOW_HIGH_DPI)) ||
	    memchr(payload, 0, c->title_len))
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "unsupported window parameters");
	char *title = SDL_malloc((size_t)c->title_len + 1);
	if (!title)
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	memcpy(title, payload, c->title_len);
	title[c->title_len]   = 0;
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
	resource_t *w = add(ctx, c->window_id, WINDOW);
	if (!w) {
		SDL_ReleaseWindowFromGPUDevice(ctx->device, window);
		SDL_DestroyWindow(window);
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	}
	w->object.window = window;
	resource_t *s    = add(ctx, c->swapchain_tex_id, SWAPCHAIN);
	if (!s) {
		release(ctx, w);
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	}
	s->owner = c->window_id;
	return GFX_OK;
}

static gfx_result_t upload_buffer(sdl_backend_t *ctx, const cmd_buffer_upload_t *c, const uint8_t *payload)
{
	resource_t *r = find(ctx, c->buffer_id, BUFFER);
	if (!r)
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown buffer");
	if (!c->data_size || ((c->dst_offset | c->data_size) & 3u) ||
	    c->dst_offset > r->size || c->data_size > r->size - c->dst_offset)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid buffer upload range");
	SDL_GPUTransferBufferCreateInfo info     = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = c->data_size};
	SDL_GPUTransferBuffer          *transfer = SDL_CreateGPUTransferBuffer(ctx->device, &info);
	if (!transfer)
		return sdl_error(ctx);
	void *mapped = SDL_MapGPUTransferBuffer(ctx->device, transfer, false);
	if (!mapped) {
		gfx_result_t result = sdl_error(ctx);
		SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
		return result;
	}
	memcpy(mapped, payload, c->data_size);
	SDL_UnmapGPUTransferBuffer(ctx->device, transfer);
	SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(ctx->device);
	if (!command) {
		gfx_result_t result = sdl_error(ctx);
		SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
		return result;
	}
	SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(command);
	if (!pass) {
		gfx_result_t result = sdl_error(ctx);
		if (!SDL_CancelGPUCommandBuffer(command)) {
			SDL_LogError(SDL_LOG_CATEGORY_GPU, "cancel upload: %s", SDL_GetError());
		}
		SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
		return result;
	}
	SDL_GPUTransferBufferLocation source = {.transfer_buffer = transfer};
	SDL_GPUBufferRegion           dest   = {.buffer = r->object.buffer, .offset = c->dst_offset, .size = c->data_size};
	SDL_UploadToGPUBuffer(pass, &source, &dest, false);
	SDL_EndGPUCopyPass(pass);
	bool         submitted = SDL_SubmitGPUCommandBuffer(command);
	gfx_result_t result    = submitted ? GFX_OK : sdl_error(ctx);
	SDL_ReleaseGPUTransferBuffer(ctx->device, transfer);
	return result;
}

static gfx_result_t create_shader(sdl_backend_t *ctx, const cmd_shader_create_t *c, const uint8_t *payload)
{
	if (!available(ctx, c->shader_id))
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "shader handle already in use");
	if (c->format != GFX_SHADER_SPIRV || c->code_size < 20 || (c->code_size & 3u) ||
	    !c->entrypoint_len || memchr(payload + c->code_size, 0, c->entrypoint_len) ||
	    (c->stage != GFX_STAGE_VERTEX && c->stage != GFX_STAGE_FRAGMENT) ||
	    c->sampler_count || c->storage_texture_count || c->storage_buffer_count || c->uniform_buffer_count)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "unsupported shader parameters");
	uint32_t magic;
	memcpy(&magic, payload, sizeof(magic));
	if (magic != 0x07230203u)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid SPIR-V magic");
	char    *entry = SDL_malloc((size_t)c->entrypoint_len + 1);
	uint8_t *code  = SDL_malloc(c->code_size);
	if (!entry || !code) {
		SDL_free(entry);
		SDL_free(code);
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	}
	memcpy(code, payload, c->code_size);
	memcpy(entry, payload + c->code_size, c->entrypoint_len);
	entry[c->entrypoint_len]     = 0;
	SDL_GPUShaderCreateInfo info = {
	.code = code, .code_size = c->code_size, .entrypoint = entry, .format = SDL_GPU_SHADERFORMAT_SPIRV, .stage = c->stage == GFX_STAGE_VERTEX ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT};
	SDL_GPUShader *shader = SDL_CreateGPUShader(ctx->device, &info);
	SDL_free(code);
	SDL_free(entry);
	if (!shader)
		return sdl_error(ctx);
	resource_t *r = add(ctx, c->shader_id, SHADER);
	if (!r) {
		SDL_ReleaseGPUShader(ctx->device, shader);
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	}
	r->object.shader = shader;
	r->stage         = c->stage;
	return GFX_OK;
}

static gfx_result_t create_pipeline(sdl_backend_t *ctx, const cmd_pipeline_create_t *c, const uint8_t *payload)
{
	if (!available(ctx, c->pipeline_id))
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "pipeline handle already in use");
	resource_t *vs     = find(ctx, c->vs_id, SHADER);
	resource_t *fs     = find(ctx, c->fs_id, SHADER);
	resource_t *window = find(ctx, c->target_window_id, WINDOW);
	if (!vs || !fs || !window || vs->stage != GFX_STAGE_VERTEX || fs->stage != GFX_STAGE_FRAGMENT)
		return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid pipeline shader or window");
	if (!c->attr_count || c->attr_count > 16 || !c->vertex_stride || (c->vertex_stride & 3u) ||
	    c->topology != GFX_TOPOLOGY_TRIANGLES || c->cull_mode != GFX_CULL_NONE ||
	    c->depth_test != GFX_DEPTH_OFF || c->blend_mode != GFX_BLEND_OPAQUE)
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
		if (attr.location >= 16 || (attr.offset & 3u) || attr.offset > c->vertex_stride ||
		    size > (uint32_t)c->vertex_stride - attr.offset)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "attribute exceeds vertex stride");
		for (uint32_t j = 0; j < i; j++)
			if (attrs[j].location == attr.location)
				return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "duplicate attribute location");
		attrs[i] = (SDL_GPUVertexAttribute){.location = attr.location, .buffer_slot = 0, .format = format, .offset = attr.offset};
	}
	SDL_GPUVertexBufferDescription    vertex = {.slot = 0, .pitch = c->vertex_stride, .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX};
	SDL_GPUColorTargetDescription     target = {.format = SDL_GetGPUSwapchainTextureFormat(ctx->device, window->object.window)};
	SDL_GPUGraphicsPipelineCreateInfo info   = {
	  .vertex_shader = vs->object.shader, .fragment_shader = fs->object.shader, .vertex_input_state = {.vertex_buffer_descriptions = &vertex, .num_vertex_buffers = 1, .vertex_attributes = attrs, .num_vertex_attributes = c->attr_count}, .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST, .rasterizer_state = {.fill_mode = SDL_GPU_FILLMODE_FILL, .cull_mode = SDL_GPU_CULLMODE_NONE, .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE, .enable_depth_clip = true}, .multisample_state = {.sample_count = SDL_GPU_SAMPLECOUNT_1}, .target_info = {.color_target_descriptions = &target, .num_color_targets = 1}};
	SDL_GPUGraphicsPipeline *pipeline = SDL_CreateGPUGraphicsPipeline(ctx->device, &info);
	if (!pipeline)
		return sdl_error(ctx);
	resource_t *r = add(ctx, c->pipeline_id, PIPELINE);
	if (!r) {
		SDL_ReleaseGPUGraphicsPipeline(ctx->device, pipeline);
		return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
	}
	r->object.pipeline = pipeline;
	r->owner           = c->target_window_id;
	r->stride          = c->vertex_stride;
	return GFX_OK;
}

static gfx_result_t execute_record(sdl_backend_t *ctx, uint16_t op, const uint8_t *record)
{
	gfx_cmd_header_t header;
	memcpy(&header, record, sizeof(header));
	if (header.flags)
		return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "command flags are not supported");
	if (ctx->frame_window && op >= GFX_OP_LL_WINDOW_CREATE && op <= GFX_OP_LL_PIPELINE_DESTROY &&
	    op != GFX_OP_LL_FRAME_BEGIN && op != GFX_OP_LL_FRAME_END)
		return fail(ctx, GFX_ERROR_INVALID_ORDER, "resource operations are not supported inside frames");
#define READ(type) \
	type c;        \
	memcpy(&c, record, sizeof(c))
	switch (op) {
	case GFX_OP_LL_NOP:
		return GFX_OK;
	case GFX_OP_LL_WINDOW_CREATE: {
		READ(cmd_window_create_t);
		return create_window(ctx, &c, record + sizeof(c));
	}
	case GFX_OP_LL_WINDOW_RESIZE: {
		READ(cmd_window_resize_t);
		resource_t *r = find(ctx, c.window_id, WINDOW);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown window");
		if (!c.width || !c.height)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid window size");
		if (!SDL_SetWindowSize(r->object.window, c.width, c.height))
			return sdl_error(ctx);
		return GFX_OK;
	}
	case GFX_OP_LL_WINDOW_DESTROY: {
		READ(cmd_window_destroy_t);
		resource_t *w = find(ctx, c.window_id, WINDOW);
		if (!w)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown window");
		for (resource_t *r = ctx->resources; r; r = r->next)
			if (r->kind == PIPELINE && r->owner == c.window_id)
				return fail(ctx, GFX_ERROR_INVALID_ORDER, "destroy window pipelines first");
		if (!SDL_WaitForGPUIdle(ctx->device))
			return sdl_error(ctx);
		resource_t *r = ctx->resources;
		while (r) {
			resource_t *next = r->next;
			if (r->kind == SWAPCHAIN && r->owner == c.window_id)
				release(ctx, r);
			r = next;
		}
		release(ctx, w);
		return GFX_OK;
	}
	case GFX_OP_LL_BUFFER_CREATE: {
		READ(cmd_buffer_create_t);
		if (!available(ctx, c.buffer_id))
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "buffer handle already in use");
		if (!c.size_bytes || c.usage_flags != GFX_BUFFER_VERTEX)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "only vertex buffers are supported");
		SDL_GPUBufferCreateInfo info   = {.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = c.size_bytes};
		SDL_GPUBuffer          *buffer = SDL_CreateGPUBuffer(ctx->device, &info);
		if (!buffer)
			return sdl_error(ctx);
		resource_t *r = add(ctx, c.buffer_id, BUFFER);
		if (!r) {
			SDL_ReleaseGPUBuffer(ctx->device, buffer);
			return fail(ctx, GFX_ERROR_BACKEND, "out of memory");
		}
		r->object.buffer = buffer;
		r->size          = c.size_bytes;
		return GFX_OK;
	}
	case GFX_OP_LL_BUFFER_UPLOAD: {
		READ(cmd_buffer_upload_t);
		return upload_buffer(ctx, &c, record + sizeof(c));
	}
	case GFX_OP_LL_SHADER_CREATE: {
		READ(cmd_shader_create_t);
		return create_shader(ctx, &c, record + sizeof(c));
	}
	case GFX_OP_LL_PIPELINE_CREATE: {
		READ(cmd_pipeline_create_t);
		return create_pipeline(ctx, &c, record + sizeof(c));
	}
	case GFX_OP_LL_BUFFER_DESTROY:
	case GFX_OP_LL_SHADER_DESTROY:
	case GFX_OP_LL_PIPELINE_DESTROY: {
		gfx_handle_t id;
		memcpy(&id, record + sizeof(gfx_cmd_header_t), sizeof(id));
		resource_kind_t kind = op == GFX_OP_LL_BUFFER_DESTROY ? BUFFER : op == GFX_OP_LL_SHADER_DESTROY ? SHADER :
		                                                                                                  PIPELINE;
		resource_t     *r    = find(ctx, id, kind);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown resource");
		release(ctx, r);
		return GFX_OK;
	}
	case GFX_OP_LL_FRAME_BEGIN: {
		READ(cmd_frame_t);
		resource_t *w = find(ctx, c.window_id, WINDOW);
		if (!w)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown frame window");
		ctx->frame_window = c.window_id;
		ctx->command      = SDL_AcquireGPUCommandBuffer(ctx->device);
		if (!ctx->command)
			return sdl_error(ctx);
		if (!SDL_WaitAndAcquireGPUSwapchainTexture(ctx->command, w->object.window,
		    &ctx->swapchain, &ctx->width, &ctx->height))
			return sdl_error(ctx);
		ctx->acquired = ctx->swapchain != NULL;
		ctx->skipped  = !ctx->acquired;
		return GFX_OK;
	}
	case GFX_OP_LL_FRAME_END: {
		if (!SDL_SubmitGPUCommandBuffer(ctx->command)) {
			ctx->command = NULL;
			return sdl_error(ctx);
		}
		ctx->command      = NULL;
		ctx->frame_window = 0;
		ctx->swapchain    = NULL;
		ctx->acquired     = false;
		ctx->skipped      = false;
		return GFX_OK;
	}
	case GFX_OP_LL_PASS_BEGIN: {
		READ(cmd_pass_begin_t);
		resource_t *s = find(ctx, c.color_tex_id, SWAPCHAIN);
		if (!s || s->owner != ctx->frame_window)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "pass target is not the frame swapchain");
		if (c.depth_tex_id || c.clear_flags != GFX_CLEAR_COLOR ||
		    !isfinite(c.clear_rgba[0]) || !isfinite(c.clear_rgba[1]) ||
		    !isfinite(c.clear_rgba[2]) || !isfinite(c.clear_rgba[3]))
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "only color-cleared swapchain passes are supported");
		ctx->bound_pipeline = 0;
		ctx->bound_buffer   = 0;
		if (ctx->skipped)
			return GFX_OK;
		SDL_GPUColorTargetInfo target = {.texture = ctx->swapchain,
		.clear_color                              = {c.clear_rgba[0], c.clear_rgba[1], c.clear_rgba[2], c.clear_rgba[3]},
		.load_op                                  = SDL_GPU_LOADOP_CLEAR,
		.store_op                                 = SDL_GPU_STOREOP_STORE};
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
		if (!isfinite(c.x) || !isfinite(c.y) || !isfinite(c.width) || !isfinite(c.height) ||
		    !isfinite(c.min_depth) || !isfinite(c.max_depth) || c.width <= 0 || c.height <= 0 ||
		    c.min_depth < 0 || c.max_depth > 1 || c.min_depth > c.max_depth)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid viewport");
		if (!ctx->skipped) {
			SDL_GPUViewport v = {c.x, c.y, c.width, c.height, c.min_depth, c.max_depth};
			SDL_SetGPUViewport(ctx->pass, &v);
		}
		return GFX_OK;
	}
	case GFX_OP_LL_BIND_PIPELINE: {
		READ(cmd_bind_pipeline_t);
		resource_t *r = find(ctx, c.pipeline_id, PIPELINE);
		if (!r || r->owner != ctx->frame_window)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "invalid pipeline for window");
		ctx->bound_pipeline = c.pipeline_id;
		if (!ctx->skipped)
			SDL_BindGPUGraphicsPipeline(ctx->pass, r->object.pipeline);
		return GFX_OK;
	}
	case GFX_OP_LL_BIND_VBUFFER: {
		READ(cmd_bind_vbuffer_t);
		resource_t *r = find(ctx, c.buffer_id, BUFFER);
		if (!r)
			return fail(ctx, GFX_ERROR_INVALID_HANDLE, "unknown vertex buffer");
		if (c.slot || (c.offset_bytes & 3u) || c.offset_bytes >= r->size)
			return fail(ctx, GFX_ERROR_UNSUPPORTED_VALUE, "invalid vertex buffer binding");
		ctx->bound_buffer  = c.buffer_id;
		ctx->buffer_offset = c.offset_bytes;
		if (!ctx->skipped) {
			SDL_GPUBufferBinding binding = {.buffer = r->object.buffer, .offset = c.offset_bytes};
			SDL_BindGPUVertexBuffers(ctx->pass, 0, &binding, 1);
		}
		return GFX_OK;
	}
	case GFX_OP_LL_DRAW: {
		READ(cmd_draw_t);
		resource_t *p = find(ctx, ctx->bound_pipeline, PIPELINE);
		resource_t *b = find(ctx, ctx->bound_buffer, BUFFER);
		if (!p || !b)
			return fail(ctx, GFX_ERROR_INVALID_ORDER, "draw requires a pipeline and vertex buffer");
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

static gfx_result_t execute(gfx_backend_t *backend, uint16_t op, const void *record,
uint32_t size, uint32_t *skipped_frames, const char **message)
{
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	(void)size;
	if (ctx->failed) {
		*message = "backend is unusable after an execution failure";
		return GFX_ERROR_BACKEND;
	}
	bool         skipped = ctx->skipped;
	gfx_result_t result  = execute_record(ctx, op, record);
	if (result == GFX_OK && op == GFX_OP_LL_FRAME_END && skipped)
		(*skipped_frames)++;
	if (result != GFX_OK) {
		ctx->failed = true;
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
		*message = ctx->error;
	}
	return result;
}

static void destroy(gfx_backend_t *backend)
{
	sdl_backend_t *ctx = (sdl_backend_t *)backend;
	if (!SDL_WaitForGPUIdle(ctx->device))
		SDL_LogError(SDL_LOG_CATEGORY_GPU, "GPU wait failed: %s", SDL_GetError());
	while (ctx->resources)
		release(ctx, ctx->resources);
	SDL_DestroyGPUDevice(ctx->device);
	SDL_free(ctx);
}

gfx_backend_t *gfx_sdl_gpu_create(const char **error)
{
	static const gfx_backend_ops_t ops = {supports, execute, destroy};
	sdl_backend_t                 *ctx = SDL_calloc(1, sizeof(*ctx));
	if (!ctx) {
		if (error)
			*error = "out of memory";
		return NULL;
	}
	ctx->base.ops = &ops;
	ctx->device   = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
	if (!ctx->device) {
		if (error)
			*error = SDL_GetError();
		SDL_free(ctx);
		return NULL;
	}
	return &ctx->base;
}
