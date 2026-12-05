#include <gfx/gfx_meta.h>

#include <stddef.h>

#define COUNT(a) ((uint32_t)(sizeof(a) / sizeof((a)[0])))
#define EV(n, v) {n, (uint32_t)(v)}

static const gfx_meta_enum_value_t window_flags_v[] = {
	EV("NONE", GFX_WINDOW_NONE), EV("RESIZABLE", GFX_WINDOW_RESIZABLE), EV("BORDERLESS", GFX_WINDOW_BORDERLESS),
	EV("FULLSCREEN", GFX_WINDOW_FULLSCREEN), EV("HIGH_DPI", GFX_WINDOW_HIGH_DPI)};
static const gfx_meta_enum_value_t present_mode_v[] = {
	EV("IMMEDIATE", GFX_PRESENT_IMMEDIATE), EV("VSYNC", GFX_PRESENT_VSYNC), EV("MAILBOX", GFX_PRESENT_MAILBOX)};
static const gfx_meta_enum_value_t buffer_usage_v[] = {
	EV("VERTEX", GFX_BUFFER_VERTEX), EV("INDEX", GFX_BUFFER_INDEX), EV("UNIFORM", GFX_BUFFER_UNIFORM),
	EV("DYNAMIC", GFX_BUFFER_DYNAMIC)};
static const gfx_meta_enum_value_t texture_format_v[] = {
	EV("RGBA8_UNORM", GFX_FORMAT_RGBA8_UNORM), EV("RGBA8_SRGB", GFX_FORMAT_RGBA8_SRGB),
	EV("R8_UNORM", GFX_FORMAT_R8_UNORM), EV("RGBA16_FLOAT", GFX_FORMAT_RGBA16_FLOAT),
	EV("DEPTH24_STENCIL8", GFX_FORMAT_DEPTH24_STENCIL8), EV("DEPTH32_FLOAT", GFX_FORMAT_DEPTH32_FLOAT)};
static const gfx_meta_enum_value_t texture_usage_v[] = {
	EV("SAMPLED", GFX_TEXTURE_SAMPLED), EV("RENDER_TARGET", GFX_TEXTURE_RENDER_TARGET)};
static const gfx_meta_enum_value_t shader_stage_v[] = {
	EV("VERTEX", GFX_STAGE_VERTEX), EV("FRAGMENT", GFX_STAGE_FRAGMENT)};
static const gfx_meta_enum_value_t shader_format_v[] = {EV("SPIRV", GFX_SHADER_SPIRV)};
static const gfx_meta_enum_value_t attr_format_v[] = {
	EV("FLOAT", GFX_ATTR_FLOAT), EV("FLOAT2", GFX_ATTR_FLOAT2), EV("FLOAT3", GFX_ATTR_FLOAT3),
	EV("FLOAT4", GFX_ATTR_FLOAT4), EV("UBYTE4_NORM", GFX_ATTR_UBYTE4_NORM), EV("SHORT2_NORM", GFX_ATTR_SHORT2_NORM)};
static const gfx_meta_enum_value_t topology_v[] = {
	EV("TRIANGLES", GFX_TOPOLOGY_TRIANGLES), EV("TRIANGLE_STRIP", GFX_TOPOLOGY_TRIANGLE_STRIP),
	EV("LINES", GFX_TOPOLOGY_LINES), EV("LINE_STRIP", GFX_TOPOLOGY_LINE_STRIP), EV("POINTS", GFX_TOPOLOGY_POINTS)};
static const gfx_meta_enum_value_t cull_mode_v[] = {
	EV("NONE", GFX_CULL_NONE), EV("FRONT", GFX_CULL_FRONT), EV("BACK", GFX_CULL_BACK)};
static const gfx_meta_enum_value_t depth_mode_v[] = {
	EV("OFF", GFX_DEPTH_OFF), EV("LESS", GFX_DEPTH_LESS), EV("LEQUAL", GFX_DEPTH_LEQUAL),
	EV("READ_ONLY", GFX_DEPTH_READ_ONLY)};
static const gfx_meta_enum_value_t blend_mode_v[] = {
	EV("OPAQUE", GFX_BLEND_OPAQUE), EV("ALPHA", GFX_BLEND_ALPHA), EV("PREMUL_ALPHA", GFX_BLEND_PREMUL_ALPHA),
	EV("ADDITIVE", GFX_BLEND_ADDITIVE)};
static const gfx_meta_enum_value_t clear_flags_v[] = {
	EV("NONE", GFX_CLEAR_NONE), EV("COLOR", GFX_CLEAR_COLOR), EV("DEPTH", GFX_CLEAR_DEPTH)};
static const gfx_meta_enum_value_t index_type_v[] = {EV("U16", GFX_INDEX_U16), EV("U32", GFX_INDEX_U32)};
static const gfx_meta_enum_value_t sampler_flags_v[] = {
	EV("NEAREST", GFX_SAMPLER_NEAREST), EV("CLAMP", GFX_SAMPLER_CLAMP), EV("LINEAR", GFX_SAMPLER_LINEAR),
	EV("REPEAT", GFX_SAMPLER_REPEAT)};
static const gfx_meta_enum_value_t draw_layer_v[] = {
	EV("ORDERED", GFX_DRAW_ORDERED), EV("OPAQUE", GFX_DRAW_OPAQUE), EV("TRANSPARENT", GFX_DRAW_TRANSPARENT)};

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
	FD(cmd_buffer_upload_t, data_id, NULL), F(cmd_buffer_upload_t, size_bytes, "u32")};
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
FIELDS(typed_pipeline_create) {
	HDR, FH(gfx_hl_typed_pipeline_create_t, pipeline_id, "pipeline"),
	FH(gfx_hl_typed_pipeline_create_t, vs_id, "shader"), FH(gfx_hl_typed_pipeline_create_t, fs_id, "shader"),
	FH(gfx_hl_typed_pipeline_create_t, target_window_id, "window"),
	F(gfx_hl_typed_pipeline_create_t, vertex_stride, "u16"), F(gfx_hl_typed_pipeline_create_t, attr_count, "u8"),
	F(gfx_hl_typed_pipeline_create_t, topology, "topology"), F(gfx_hl_typed_pipeline_create_t, cull_mode, "cull_mode"),
	F(gfx_hl_typed_pipeline_create_t, depth_test, "depth_mode"), F(gfx_hl_typed_pipeline_create_t, blend_mode, "blend_mode"),
	PAD(gfx_hl_typed_pipeline_create_t, _pad, 1),
	FD(gfx_hl_typed_pipeline_create_t, attrs_data_id, "vertex_attr"),
	PAD(gfx_hl_typed_pipeline_create_t, _pad2, 4),
	F(gfx_hl_typed_pipeline_create_t, layout_id, "u64")};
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
	F(gfx_hl_draw_packet_t, layer, "draw_layer"), F(gfx_hl_draw_packet_t, depth, "f32")};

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
	ST(pass_define, gfx_hl_pass_define_t), ST(draw_packet, gfx_hl_draw_packet_t),
	ST(typed_pipeline_create, gfx_hl_typed_pipeline_create_t)};

static const struct { uint16_t opcode; const char *name; const char *type; } c[] = {
	{GFX_OP_LL_NOP, "NOP", "header_only"},
	{GFX_OP_LL_WINDOW_CREATE, "WINDOW_CREATE", "window_create"},
	{GFX_OP_LL_WINDOW_RESIZE, "WINDOW_RESIZE", "window_resize"},
	{GFX_OP_LL_WINDOW_DESTROY, "WINDOW_DESTROY", "window_destroy"},
	{GFX_OP_LL_FRAME_BEGIN, "FRAME_BEGIN", "frame"},
	{GFX_OP_LL_FRAME_END, "FRAME_END", "frame"},
	{GFX_OP_LL_DATA, "DATA", NULL},
	{GFX_OP_LL_BUFFER_CREATE, "BUFFER_CREATE", "buffer_create"},
	{GFX_OP_LL_BUFFER_UPLOAD, "BUFFER_UPLOAD", "buffer_upload"},
	{GFX_OP_LL_BUFFER_DESTROY, "BUFFER_DESTROY", "buffer_destroy"},
	{GFX_OP_LL_TEXTURE_CREATE, "TEXTURE_CREATE", "texture_create"},
	{GFX_OP_LL_TEXTURE_UPLOAD, "TEXTURE_UPLOAD", "texture_upload"},
	{GFX_OP_LL_TEXTURE_DESTROY, "TEXTURE_DESTROY", "texture_destroy"},
	{GFX_OP_LL_SHADER_CREATE, "SHADER_CREATE", "shader_create"},
	{GFX_OP_LL_SHADER_DESTROY, "SHADER_DESTROY", "shader_destroy"},
	{GFX_OP_LL_PIPELINE_CREATE, "PIPELINE_CREATE", "pipeline_create"},
	{GFX_OP_LL_PIPELINE_DESTROY, "PIPELINE_DESTROY", "pipeline_destroy"},
	{GFX_OP_LL_PASS_BEGIN, "PASS_BEGIN", "pass_begin"},
	{GFX_OP_LL_PASS_END, "PASS_END", "header_only"},
	{GFX_OP_LL_SET_VIEWPORT, "SET_VIEWPORT", "set_viewport"},
	{GFX_OP_LL_SET_SCISSOR, "SET_SCISSOR", "set_scissor"},
	{GFX_OP_LL_BIND_PIPELINE, "BIND_PIPELINE", "bind_pipeline"},
	{GFX_OP_LL_BIND_VBUFFER, "BIND_VBUFFER", "bind_vbuffer"},
	{GFX_OP_LL_BIND_IBUFFER, "BIND_IBUFFER", "bind_ibuffer"},
	{GFX_OP_LL_BIND_UNIFORM, "BIND_UNIFORM", "bind_uniform"},
	{GFX_OP_LL_BIND_TEXTURE, "BIND_TEXTURE", "bind_texture"},
	{GFX_OP_LL_DRAW, "DRAW", "draw"},
	{GFX_OP_LL_DRAW_INDEXED, "DRAW_INDEXED", "draw_indexed"},
	{GFX_OP_HL_PASS_DEFINE, "PASS_DEFINE", "pass_define"},
	{GFX_OP_HL_DRAW_PACKET, "DRAW_PACKET", "draw_packet"},
	{GFX_OP_HL_FRAME_SUBMIT_ALL, "FRAME_SUBMIT_ALL", "header_only"},
	{GFX_OP_HL_TYPED_DATA, "TYPED_DATA", NULL},
	{GFX_OP_HL_TYPED_PIPELINE_CREATE, "TYPED_PIPELINE_CREATE", "typed_pipeline_create"}};

gfx_result_t gfx_meta_register_builtin(gfx_meta_registry_t *reg)
{
	gfx_result_t result;
	for (uint32_t i = 0; i < COUNT(enums); i++)
		if ((result = gfx_meta_register_enum(reg, &enums[i])) != GFX_OK)
			return result;
	for (uint32_t i = 0; i < COUNT(structs); i++)
		if ((result = gfx_meta_register_struct(reg, &structs[i])) != GFX_OK)
			return result;
	for (uint32_t i = 0; i < COUNT(c); i++)
		if ((result = gfx_meta_register_op(reg, c[i].opcode, c[i].name, c[i].type)) != GFX_OK)
			return result;
	return GFX_OK;
}
