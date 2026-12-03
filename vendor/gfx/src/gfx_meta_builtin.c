#include <gfx/gfx_meta.h>

#include <stddef.h>

#define COUNT(a) ((uint32_t)(sizeof(a) / sizeof((a)[0])))
#define EV(n, v) {n, (uint32_t)(v)}

static const gfx_meta_enum_value_t window_flags_v[] = {
	EV("none", GFX_WINDOW_NONE), EV("resizable", GFX_WINDOW_RESIZABLE), EV("borderless", GFX_WINDOW_BORDERLESS),
	EV("fullscreen", GFX_WINDOW_FULLSCREEN), EV("high_dpi", GFX_WINDOW_HIGH_DPI)};
static const gfx_meta_enum_value_t present_mode_v[] = {
	EV("immediate", GFX_PRESENT_IMMEDIATE), EV("vsync", GFX_PRESENT_VSYNC), EV("mailbox", GFX_PRESENT_MAILBOX)};
static const gfx_meta_enum_value_t buffer_usage_v[] = {
	EV("vertex", GFX_BUFFER_VERTEX), EV("index", GFX_BUFFER_INDEX), EV("uniform", GFX_BUFFER_UNIFORM),
	EV("dynamic", GFX_BUFFER_DYNAMIC)};
static const gfx_meta_enum_value_t texture_format_v[] = {
	EV("rgba8_unorm", GFX_FORMAT_RGBA8_UNORM), EV("rgba8_srgb", GFX_FORMAT_RGBA8_SRGB),
	EV("r8_unorm", GFX_FORMAT_R8_UNORM), EV("rgba16_float", GFX_FORMAT_RGBA16_FLOAT),
	EV("depth24_stencil8", GFX_FORMAT_DEPTH24_STENCIL8), EV("depth32_float", GFX_FORMAT_DEPTH32_FLOAT)};
static const gfx_meta_enum_value_t texture_usage_v[] = {
	EV("sampled", GFX_TEXTURE_SAMPLED), EV("render_target", GFX_TEXTURE_RENDER_TARGET)};
static const gfx_meta_enum_value_t shader_stage_v[] = {
	EV("vertex", GFX_STAGE_VERTEX), EV("fragment", GFX_STAGE_FRAGMENT)};
static const gfx_meta_enum_value_t shader_format_v[] = {EV("spirv", GFX_SHADER_SPIRV)};
static const gfx_meta_enum_value_t attr_format_v[] = {
	EV("float", GFX_ATTR_FLOAT), EV("float2", GFX_ATTR_FLOAT2), EV("float3", GFX_ATTR_FLOAT3),
	EV("float4", GFX_ATTR_FLOAT4), EV("ubyte4_norm", GFX_ATTR_UBYTE4_NORM), EV("short2_norm", GFX_ATTR_SHORT2_NORM)};
static const gfx_meta_enum_value_t topology_v[] = {
	EV("triangles", GFX_TOPOLOGY_TRIANGLES), EV("triangle_strip", GFX_TOPOLOGY_TRIANGLE_STRIP),
	EV("lines", GFX_TOPOLOGY_LINES), EV("line_strip", GFX_TOPOLOGY_LINE_STRIP), EV("points", GFX_TOPOLOGY_POINTS)};
static const gfx_meta_enum_value_t cull_mode_v[] = {
	EV("none", GFX_CULL_NONE), EV("front", GFX_CULL_FRONT), EV("back", GFX_CULL_BACK)};
static const gfx_meta_enum_value_t depth_mode_v[] = {
	EV("off", GFX_DEPTH_OFF), EV("less", GFX_DEPTH_LESS), EV("lequal", GFX_DEPTH_LEQUAL),
	EV("read_only", GFX_DEPTH_READ_ONLY)};
static const gfx_meta_enum_value_t blend_mode_v[] = {
	EV("opaque", GFX_BLEND_OPAQUE), EV("alpha", GFX_BLEND_ALPHA), EV("premul_alpha", GFX_BLEND_PREMUL_ALPHA),
	EV("additive", GFX_BLEND_ADDITIVE)};
static const gfx_meta_enum_value_t clear_flags_v[] = {
	EV("none", GFX_CLEAR_NONE), EV("color", GFX_CLEAR_COLOR), EV("depth", GFX_CLEAR_DEPTH)};
static const gfx_meta_enum_value_t index_type_v[] = {EV("u16", GFX_INDEX_U16), EV("u32", GFX_INDEX_U32)};
static const gfx_meta_enum_value_t sampler_flags_v[] = {
	EV("nearest", GFX_SAMPLER_NEAREST), EV("clamp", GFX_SAMPLER_CLAMP), EV("linear", GFX_SAMPLER_LINEAR),
	EV("repeat", GFX_SAMPLER_REPEAT)};
static const gfx_meta_enum_value_t draw_layer_v[] = {
	EV("ordered", GFX_DRAW_ORDERED), EV("opaque", GFX_DRAW_OPAQUE), EV("transparent", GFX_DRAW_TRANSPARENT)};

#define EN(n, size, flags) {#n, n##_v, COUNT(n##_v), size, flags}
static const gfx_meta_enum_t enums[] = {
	EN(window_flags, 1, true), EN(present_mode, 1, false), EN(buffer_usage, 4, true),
	EN(texture_format, 1, false), EN(texture_usage, 1, true), EN(shader_stage, 1, false),
	EN(shader_format, 1, false), EN(attr_format, 1, false), EN(topology, 1, false),
	EN(cull_mode, 1, false), EN(depth_mode, 1, false), EN(blend_mode, 1, false),
	EN(clear_flags, 1, true), EN(index_type, 1, false), EN(sampler_flags, 1, true),
	EN(draw_layer, 4, false)};

#define HDR {"header", "header", 0, 0, NULL}
#define PAD(T, m, n) {"_pad", "pad", offsetof(T, m), n, NULL}
#define F(T, m, ty) {#m, ty, offsetof(T, m), 0, NULL}
#define FA(T, m, ty, n) {#m, ty, offsetof(T, m), n, NULL}
#define FH(T, m, ns) {#m, "handle", offsetof(T, m), 0, ns}
#define FD(T, m, elem) {#m, "data", offsetof(T, m), 0, elem}

#define FIELDS(id) static const gfx_meta_field_t id##_f[] =

FIELDS(header_only) {HDR};
FIELDS(vertex_attr) {
	F(gfx_vertex_attr_t, location, "u8"), F(gfx_vertex_attr_t, format, "attr_format"),
	F(gfx_vertex_attr_t, offset, "u16")};
FIELDS(window_create) {
	HDR, FH(cmd_window_create_t, window_id, "window"), FH(cmd_window_create_t, swapchain_tex_id, "texture"),
	F(cmd_window_create_t, width, "u16"), F(cmd_window_create_t, height, "u16"),
	F(cmd_window_create_t, present_mode, "present_mode"), F(cmd_window_create_t, window_flags, "window_flags"),
	PAD(cmd_window_create_t, _pad, 2), FD(cmd_window_create_t, title_data_id, NULL)};
FIELDS(window_resize) {
	HDR, FH(cmd_window_resize_t, window_id, "window"), F(cmd_window_resize_t, width, "u16"),
	F(cmd_window_resize_t, height, "u16")};
FIELDS(window_destroy) {HDR, FH(cmd_window_destroy_t, window_id, "window")};
FIELDS(frame) {HDR, FH(cmd_frame_t, window_id, "window")};
FIELDS(buffer_create) {
	HDR, FH(cmd_buffer_create_t, buffer_id, "buffer"), F(cmd_buffer_create_t, size_bytes, "u32"),
	F(cmd_buffer_create_t, usage_flags, "buffer_usage")};
FIELDS(buffer_upload) {
	HDR, FH(cmd_buffer_upload_t, buffer_id, "buffer"), F(cmd_buffer_upload_t, dst_offset, "u32"),
	FD(cmd_buffer_upload_t, data_id, NULL)};
FIELDS(buffer_destroy) {HDR, FH(cmd_buffer_destroy_t, buffer_id, "buffer")};
FIELDS(texture_create) {
	HDR, FH(cmd_texture_create_t, tex_id, "texture"), F(cmd_texture_create_t, width, "u16"),
	F(cmd_texture_create_t, height, "u16"), F(cmd_texture_create_t, format, "texture_format"),
	F(cmd_texture_create_t, usage_flags, "texture_usage"), PAD(cmd_texture_create_t, _pad, 2)};
FIELDS(texture_upload) {
	HDR, FH(cmd_texture_upload_t, tex_id, "texture"), F(cmd_texture_upload_t, x, "u16"),
	F(cmd_texture_upload_t, y, "u16"), F(cmd_texture_upload_t, width, "u16"), F(cmd_texture_upload_t, height, "u16"),
	FD(cmd_texture_upload_t, data_id, NULL)};
FIELDS(texture_destroy) {HDR, FH(cmd_texture_destroy_t, tex_id, "texture")};
FIELDS(shader_create) {
	HDR, FH(cmd_shader_create_t, shader_id, "shader"), F(cmd_shader_create_t, stage, "shader_stage"),
	F(cmd_shader_create_t, format, "shader_format"), PAD(cmd_shader_create_t, _pad, 2),
	FD(cmd_shader_create_t, code_data_id, NULL), FD(cmd_shader_create_t, entrypoint_data_id, NULL),
	F(cmd_shader_create_t, sampler_count, "u32"), F(cmd_shader_create_t, storage_texture_count, "u32"),
	F(cmd_shader_create_t, storage_buffer_count, "u32"), F(cmd_shader_create_t, uniform_buffer_count, "u32")};
FIELDS(shader_destroy) {HDR, FH(cmd_shader_destroy_t, shader_id, "shader")};
FIELDS(pipeline_create) {
	HDR, FH(cmd_pipeline_create_t, pipeline_id, "pipeline"), FH(cmd_pipeline_create_t, vs_id, "shader"),
	FH(cmd_pipeline_create_t, fs_id, "shader"), FH(cmd_pipeline_create_t, target_window_id, "window"),
	F(cmd_pipeline_create_t, vertex_stride, "u16"), F(cmd_pipeline_create_t, attr_count, "u8"),
	F(cmd_pipeline_create_t, topology, "topology"), F(cmd_pipeline_create_t, cull_mode, "cull_mode"),
	F(cmd_pipeline_create_t, depth_test, "depth_mode"), F(cmd_pipeline_create_t, blend_mode, "blend_mode"),
	PAD(cmd_pipeline_create_t, _pad, 1), FD(cmd_pipeline_create_t, attrs_data_id, "vertex_attr")};
FIELDS(pipeline_destroy) {HDR, FH(cmd_pipeline_destroy_t, pipeline_id, "pipeline")};
FIELDS(pass_begin) {
	HDR, FH(cmd_pass_begin_t, color_tex_id, "texture"), FH(cmd_pass_begin_t, depth_tex_id, "texture"),
	F(cmd_pass_begin_t, clear_flags, "clear_flags"), PAD(cmd_pass_begin_t, _pad, 3),
	FA(cmd_pass_begin_t, clear_rgba, "f32", 4), F(cmd_pass_begin_t, clear_depth, "f32")};
FIELDS(set_viewport) {
	HDR, F(cmd_set_viewport_t, x, "f32"), F(cmd_set_viewport_t, y, "f32"), F(cmd_set_viewport_t, width, "f32"),
	F(cmd_set_viewport_t, height, "f32"), F(cmd_set_viewport_t, min_depth, "f32"),
	F(cmd_set_viewport_t, max_depth, "f32")};
FIELDS(set_scissor) {
	HDR, F(cmd_set_scissor_t, x, "i32"), F(cmd_set_scissor_t, y, "i32"), F(cmd_set_scissor_t, width, "u32"),
	F(cmd_set_scissor_t, height, "u32")};
FIELDS(bind_pipeline) {HDR, FH(cmd_bind_pipeline_t, pipeline_id, "pipeline")};
FIELDS(bind_vbuffer) {
	HDR, F(cmd_bind_vbuffer_t, slot, "u32"), FH(cmd_bind_vbuffer_t, buffer_id, "buffer"),
	F(cmd_bind_vbuffer_t, offset_bytes, "u32"), F(cmd_bind_vbuffer_t, expected_stride, "u32")};
FIELDS(bind_ibuffer) {
	HDR, FH(cmd_bind_ibuffer_t, buffer_id, "buffer"), F(cmd_bind_ibuffer_t, offset_bytes, "u32"),
	F(cmd_bind_ibuffer_t, index_type, "index_type"), PAD(cmd_bind_ibuffer_t, _pad, 3)};
FIELDS(bind_uniform) {
	HDR, F(cmd_bind_uniform_t, stage, "shader_stage"), F(cmd_bind_uniform_t, slot, "u8"),
	PAD(cmd_bind_uniform_t, _pad, 2), FD(cmd_bind_uniform_t, data_id, NULL)};
FIELDS(bind_texture) {
	HDR, F(cmd_bind_texture_t, slot, "u8"), F(cmd_bind_texture_t, sampler_flags, "sampler_flags"),
	PAD(cmd_bind_texture_t, _pad, 2), FH(cmd_bind_texture_t, tex_id, "texture")};
FIELDS(draw) {HDR, F(cmd_draw_t, vertex_count, "u32"), F(cmd_draw_t, first_vertex, "u32")};
FIELDS(draw_indexed) {
	HDR, F(cmd_draw_indexed_t, index_count, "u32"), F(cmd_draw_indexed_t, first_index, "u32"),
	F(cmd_draw_indexed_t, vertex_offset, "i32")};
FIELDS(pass_define) {
	HDR, FH(gfx_hl_pass_define_t, pass_id, "pass"), FH(gfx_hl_pass_define_t, window_id, "window"),
	F(gfx_hl_pass_define_t, pass_order, "u32"), FH(gfx_hl_pass_define_t, color_target, "texture"),
	FA(gfx_hl_pass_define_t, clear_rgba, "f32", 4)};
FIELDS(draw_packet) {
	HDR, FH(gfx_hl_draw_packet_t, pass_id, "pass"), FH(gfx_hl_draw_packet_t, pipeline_id, "pipeline"),
	FH(gfx_hl_draw_packet_t, vertex_buffer_id, "buffer"), F(gfx_hl_draw_packet_t, first_vertex, "u32"),
	F(gfx_hl_draw_packet_t, vertex_count, "u32"), FD(gfx_hl_draw_packet_t, vertex_data_id, NULL),
	F(gfx_hl_draw_packet_t, vertex_stride, "u32"), F(gfx_hl_draw_packet_t, layer, "draw_layer"),
	F(gfx_hl_draw_packet_t, depth, "f32")};

#define ST(id, T) {#id, sizeof(T), id##_f, COUNT(id##_f)}
static const gfx_meta_struct_t structs[] = {
	ST(vertex_attr, gfx_vertex_attr_t), ST(header_only, gfx_cmd_header_t), ST(window_create, cmd_window_create_t),
	ST(window_resize, cmd_window_resize_t), ST(window_destroy, cmd_window_destroy_t), ST(frame, cmd_frame_t),
	ST(buffer_create, cmd_buffer_create_t), ST(buffer_upload, cmd_buffer_upload_t),
	ST(buffer_destroy, cmd_buffer_destroy_t), ST(texture_create, cmd_texture_create_t),
	ST(texture_upload, cmd_texture_upload_t), ST(texture_destroy, cmd_texture_destroy_t),
	ST(shader_create, cmd_shader_create_t), ST(shader_destroy, cmd_shader_destroy_t),
	ST(pipeline_create, cmd_pipeline_create_t), ST(pipeline_destroy, cmd_pipeline_destroy_t),
	ST(pass_begin, cmd_pass_begin_t), ST(set_viewport, cmd_set_viewport_t), ST(set_scissor, cmd_set_scissor_t),
	ST(bind_pipeline, cmd_bind_pipeline_t), ST(bind_vbuffer, cmd_bind_vbuffer_t),
	ST(bind_ibuffer, cmd_bind_ibuffer_t), ST(bind_uniform, cmd_bind_uniform_t),
	ST(bind_texture, cmd_bind_texture_t), ST(draw, cmd_draw_t), ST(draw_indexed, cmd_draw_indexed_t),
	ST(pass_define, gfx_hl_pass_define_t), ST(draw_packet, gfx_hl_draw_packet_t)};

static const struct { uint16_t opcode; const char *name; const char *type; } ops[] = {
	{GFX_OP_LL_NOP, "nop", "header_only"},
	{GFX_OP_LL_WINDOW_CREATE, "window_create", "window_create"},
	{GFX_OP_LL_WINDOW_RESIZE, "window_resize", "window_resize"},
	{GFX_OP_LL_WINDOW_DESTROY, "window_destroy", "window_destroy"},
	{GFX_OP_LL_FRAME_BEGIN, "frame_begin", "frame"},
	{GFX_OP_LL_FRAME_END, "frame_end", "frame"},
	{GFX_OP_LL_DATA, "data", NULL},
	{GFX_OP_LL_BUFFER_CREATE, "buffer_create", "buffer_create"},
	{GFX_OP_LL_BUFFER_UPLOAD, "buffer_upload", "buffer_upload"},
	{GFX_OP_LL_BUFFER_DESTROY, "buffer_destroy", "buffer_destroy"},
	{GFX_OP_LL_TEXTURE_CREATE, "texture_create", "texture_create"},
	{GFX_OP_LL_TEXTURE_UPLOAD, "texture_upload", "texture_upload"},
	{GFX_OP_LL_TEXTURE_DESTROY, "texture_destroy", "texture_destroy"},
	{GFX_OP_LL_SHADER_CREATE, "shader_create", "shader_create"},
	{GFX_OP_LL_SHADER_DESTROY, "shader_destroy", "shader_destroy"},
	{GFX_OP_LL_PIPELINE_CREATE, "pipeline_create", "pipeline_create"},
	{GFX_OP_LL_PIPELINE_DESTROY, "pipeline_destroy", "pipeline_destroy"},
	{GFX_OP_LL_PASS_BEGIN, "pass_begin", "pass_begin"},
	{GFX_OP_LL_PASS_END, "pass_end", "header_only"},
	{GFX_OP_LL_SET_VIEWPORT, "set_viewport", "set_viewport"},
	{GFX_OP_LL_SET_SCISSOR, "set_scissor", "set_scissor"},
	{GFX_OP_LL_BIND_PIPELINE, "bind_pipeline", "bind_pipeline"},
	{GFX_OP_LL_BIND_VBUFFER, "bind_vbuffer", "bind_vbuffer"},
	{GFX_OP_LL_BIND_IBUFFER, "bind_ibuffer", "bind_ibuffer"},
	{GFX_OP_LL_BIND_UNIFORM, "bind_uniform", "bind_uniform"},
	{GFX_OP_LL_BIND_TEXTURE, "bind_texture", "bind_texture"},
	{GFX_OP_LL_DRAW, "draw", "draw"},
	{GFX_OP_LL_DRAW_INDEXED, "draw_indexed", "draw_indexed"},
	{GFX_OP_HL_PASS_DEFINE, "pass_define", "pass_define"},
	{GFX_OP_HL_DRAW_PACKET, "draw_packet", "draw_packet"},
	{GFX_OP_HL_FRAME_SUBMIT_ALL, "frame_submit_all", "header_only"}};

gfx_result_t gfx_meta_register_builtin(gfx_meta_registry_t *reg)
{
	gfx_result_t result;
	for (uint32_t i = 0; i < COUNT(enums); i++)
		if ((result = gfx_meta_register_enum(reg, &enums[i])) != GFX_OK)
			return result;
	for (uint32_t i = 0; i < COUNT(structs); i++)
		if ((result = gfx_meta_register_struct(reg, &structs[i])) != GFX_OK)
			return result;
	for (uint32_t i = 0; i < COUNT(ops); i++)
		if ((result = gfx_meta_register_op(reg, ops[i].opcode, ops[i].name, ops[i].type)) != GFX_OK)
			return result;
	return GFX_OK;
}
