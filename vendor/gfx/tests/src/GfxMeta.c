#include <bake_test.h>
#include <gfx/gfx_meta.h>
#include "gfx_test_tier1.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	gfx_meta_type_t types[GFX_META_BUILTIN_TYPES];
	gfx_meta_op_t   ops[GFX_META_BUILTIN_OPS];
	gfx_meta_pop_t  program[GFX_META_BUILTIN_PROGRAM];
} registry_storage_t;

static void make_registry(gfx_meta_registry_t *reg, registry_storage_t *s)
{
	*reg = (gfx_meta_registry_t){
		.types = s->types, .type_capacity = GFX_META_BUILTIN_TYPES, .ops = s->ops,
		.op_capacity = GFX_META_BUILTIN_OPS, .program = s->program, .program_capacity = GFX_META_BUILTIN_PROGRAM};
	test_assert(gfx_meta_init(reg) == GFX_OK);
}

static gfx_result_t parse_text(const gfx_meta_registry_t *reg, const char *text, gfx_bytebuf_t *out,
                               gfx_meta_error_t *err, gfx_meta_line_t *lines, uint32_t *line_count)
{
	static uint64_t scratch[2048];
	static uint8_t payloads[65536];
	gfx_meta_symbol_t symbols[64];
	gfx_meta_parse_storage_t st = {
		.scratch = scratch, .scratch_bytes = sizeof(scratch), .payloads = payloads, .payload_capacity = sizeof(payloads),
		.symbols = symbols, .symbol_capacity = 64,
		.lines = lines, .line_capacity = lines ? 64 : 0};
	out->offset = 0;
	gfx_result_t result = gfx_meta_parse(reg, text, out, &st, err);
	if (line_count)
		*line_count = st.line_count;
	return result;
}

void GfxMeta_test_builtin_registration(void)
{
	registry_storage_t s;
	gfx_meta_registry_t reg;
	make_registry(&reg, &s);
	test_assert(gfx_meta_register_builtin(&reg) == GFX_OK);
	test_assert(gfx_meta_register_builtin(&reg) != GFX_OK);

	static const uint16_t all[] = {
		GFX_OP_LL_NOP, GFX_OP_LL_WINDOW_CREATE, GFX_OP_LL_WINDOW_RESIZE, GFX_OP_LL_WINDOW_DESTROY,
		GFX_OP_LL_FRAME_BEGIN, GFX_OP_LL_FRAME_END, GFX_OP_LL_DATA, GFX_OP_LL_BUFFER_CREATE,
		GFX_OP_LL_BUFFER_UPLOAD, GFX_OP_LL_BUFFER_DESTROY, GFX_OP_LL_TEXTURE_CREATE, GFX_OP_LL_TEXTURE_UPLOAD,
		GFX_OP_LL_TEXTURE_DESTROY, GFX_OP_LL_SHADER_CREATE, GFX_OP_LL_SHADER_DESTROY, GFX_OP_LL_PIPELINE_CREATE,
		GFX_OP_LL_PIPELINE_DESTROY, GFX_OP_LL_PASS_BEGIN, GFX_OP_LL_PASS_END, GFX_OP_LL_SET_VIEWPORT,
		GFX_OP_LL_SET_SCISSOR, GFX_OP_LL_BIND_PIPELINE, GFX_OP_LL_BIND_VBUFFER, GFX_OP_LL_BIND_IBUFFER,
		GFX_OP_LL_BIND_UNIFORM, GFX_OP_LL_BIND_TEXTURE, GFX_OP_LL_DRAW, GFX_OP_LL_DRAW_INDEXED,
		GFX_OP_HL_PASS_DEFINE, GFX_OP_HL_DRAW_PACKET, GFX_OP_HL_FRAME_SUBMIT_ALL,
		GFX_OP_HL_TYPED_DATA, GFX_OP_HL_TYPED_PIPELINE_CREATE};
	test_assert(gfx_meta_op_count(&reg) == sizeof(all) / sizeof(all[0]));
	for (uint32_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
		const gfx_meta_op_t *op = gfx_meta_op_by_opcode(&reg, all[i]);
		test_assert(op != NULL);
		test_assert(gfx_meta_op_by_name(&reg, op->name) == op);
	}
	test_assert(gfx_meta_op_by_opcode(&reg, 0x7f) == NULL);
	test_assert(gfx_meta_op_at(&reg, gfx_meta_op_count(&reg)) == NULL);

	const gfx_meta_op_t *pipeline = gfx_meta_op_by_opcode(&reg, GFX_OP_LL_PIPELINE_CREATE);
	test_assert(reg.types[pipeline->type].size == sizeof(cmd_pipeline_create_t));
	const gfx_meta_op_t *draw = gfx_meta_op_by_opcode(&reg, GFX_OP_HL_DRAW_PACKET);
	test_assert(reg.types[draw->type].size == sizeof(gfx_hl_draw_packet_t));
}

typedef struct { float x, y; } vec2_t;
typedef struct { vec2_t pos; float color[3]; } vertex_t;
typedef struct {
	gfx_cmd_header_t header;
	uint32_t         id;
	vertex_t         corners[2];
} demo_cmd_t;

static const gfx_meta_field_t vec2_f[] = {{"x", "f32", offsetof(vec2_t, x), 0, NULL}, {"y", "f32", offsetof(vec2_t, y), 0, NULL}};
static const gfx_meta_struct_t vec2_s = {"vec2", sizeof(vec2_t), vec2_f, 2};
static const gfx_meta_field_t vertex_f[] = {
	{"pos", "vec2", offsetof(vertex_t, pos), 0, NULL}, {"color", "f32", offsetof(vertex_t, color), 3, NULL}};
static const gfx_meta_struct_t vertex_s = {"vertex", sizeof(vertex_t), vertex_f, 2};
static const gfx_meta_field_t demo_f[] = {
	{"header", "header", 0, 0, NULL}, {"id", "u32", offsetof(demo_cmd_t, id), 0, NULL},
	{"corners", "vertex", offsetof(demo_cmd_t, corners), 2, NULL}};
static const gfx_meta_struct_t demo_s = {"demo", sizeof(demo_cmd_t), demo_f, 3};

void GfxMeta_test_nested_structs(void)
{
	registry_storage_t s;
	gfx_meta_registry_t reg;
	make_registry(&reg, &s);
	test_assert(gfx_meta_register_struct(&reg, &vec2_s) == GFX_OK);
	test_assert(gfx_meta_register_struct(&reg, &vertex_s) == GFX_OK);
	test_assert(gfx_meta_register_struct(&reg, &demo_s) == GFX_OK);
	test_assert(gfx_meta_register_op(&reg, 0x90, "demo", "demo") == GFX_OK);
	/* Inner programs are embedded: the outer program covers the vec2 and vertex blocks. */
	test_assert(gfx_meta_type_by_name(&reg, "demo")->prog_count > gfx_meta_type_by_name(&reg, "vertex")->prog_count);

	uint8_t bytes[256];
	gfx_bytebuf_t out = {bytes, 0, sizeof(bytes)};
	const char *text =
		"demo id=7 corners=[{pos={x=1 y=-2.5} color=[0 0.5 1]}\n"
		"                   {color=[3 4 5] pos={y=6 x=7}}]\n";
	test_assert(parse_text(&reg, text, &out, NULL, NULL, NULL) == GFX_OK);
	test_assert(out.offset == sizeof(demo_cmd_t));
	demo_cmd_t cmd;
	memcpy(&cmd, bytes, sizeof(cmd));
	test_assert(cmd.header.opcode == 0x90 && cmd.header.byte_size == sizeof(cmd));
	test_assert(cmd.id == 7);
	test_assert(cmd.corners[0].pos.x == 1 && cmd.corners[0].pos.y == -2.5f);
	test_assert(cmd.corners[0].color[1] == 0.5f && cmd.corners[0].color[2] == 1);
	test_assert(cmd.corners[1].pos.x == 7 && cmd.corners[1].pos.y == 6);
	test_assert(cmd.corners[1].color[0] == 3 && cmd.corners[1].color[2] == 5);

	char printed[2048];
	uint32_t n;
	test_assert(gfx_meta_print(&reg, bytes, out.offset, 0, printed, sizeof(printed), &n) == GFX_OK);
	test_assert(!strcmp(printed,
		"demo id=7 corners=[{pos={x=1 y=-2.5} color=[0 0.5 1]} {pos={x=7 y=6} color=[3 4 5]}]\n"));
	test_assert(n == strlen(printed));
	test_assert(gfx_meta_print(&reg, bytes, out.offset, GFX_META_PRINT_COLOR, printed, sizeof(printed), &n) == GFX_OK);
	test_assert(!strcmp(printed,
		"\x1b[38;2;255;1;0mdemo\x1b[0m \x1b[38;2;160;160;160mid=\x1b[0m\x1b[38;2;181;206;168m7\x1b[0m \x1b[38;2;160;160;160mcorners=\x1b[0m[{\x1b[38;2;160;160;160mpos=\x1b[0m{\x1b[38;2;160;160;160mx=\x1b[0m\x1b[38;2;181;206;168m1\x1b[0m \x1b[38;2;160;160;160my=\x1b[0m\x1b[38;2;181;206;168m-2.5\x1b[0m} \x1b[38;2;160;160;160mcolor=\x1b[0m[\x1b[38;2;181;206;168m0\x1b[0m \x1b[38;2;181;206;168m0.5\x1b[0m \x1b[38;2;181;206;168m1\x1b[0m]} "
		"{\x1b[38;2;160;160;160mpos=\x1b[0m{\x1b[38;2;160;160;160mx=\x1b[0m\x1b[38;2;181;206;168m7\x1b[0m \x1b[38;2;160;160;160my=\x1b[0m\x1b[38;2;181;206;168m6\x1b[0m} \x1b[38;2;160;160;160mcolor=\x1b[0m[\x1b[38;2;181;206;168m3\x1b[0m \x1b[38;2;181;206;168m4\x1b[0m \x1b[38;2;181;206;168m5\x1b[0m]}]\n"));
	test_assert(n == strlen(printed));
	test_assert(gfx_meta_print(&reg, bytes, out.offset, GFX_META_PRINT_COMMENTS, printed, sizeof(printed), NULL) == GFX_OK);
	test_assert(!strcmp(printed,
		"# record @0\n"
		"demo id=7 corners=[{pos={x=1 y=-2.5} color=[0 0.5 1]} {pos={x=7 y=6} color=[3 4 5]}]\n"));
	test_assert(gfx_meta_print(&reg, bytes, out.offset, 0, printed, 10, &n) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(strlen(printed) == 9 && n > 9);
	test_assert(gfx_meta_register_op(&reg, 0x91, "demo_alt", "demo") == GFX_OK);
	demo_cmd_t second = cmd;
	second.header.opcode = 0x91;
	uint8_t colored_stream[sizeof(cmd) * 2];
	memcpy(colored_stream, &cmd, sizeof(cmd));
	memcpy(colored_stream + sizeof(cmd), &second, sizeof(second));
	test_assert(gfx_meta_print(&reg, colored_stream, sizeof(colored_stream), GFX_META_PRINT_COLOR,
	                           printed, sizeof(printed), NULL) == GFX_OK);
	test_assert(strstr(printed, "\x1b[38;2;255;1;0mdemo\x1b[0m") != NULL);
	test_assert(strstr(printed, "\x1b[38;2;157;56;98mdemo_alt\x1b[0m") != NULL);
}

void GfxMeta_test_descriptor_errors(void)
{
	registry_storage_t s;
	gfx_meta_registry_t reg;
	make_registry(&reg, &s);
	test_assert(gfx_meta_register_struct(&reg, &vec2_s) == GFX_OK);
	test_assert(gfx_meta_register_struct(&reg, &vec2_s) == GFX_ERROR_INVALID_ARGUMENT);

	const gfx_meta_field_t unknown[] = {{"a", "nope", 0, 0, NULL}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"u", 4, unknown, 1}) == GFX_ERROR_UNKNOWN_TYPE);
	const gfx_meta_field_t gap[] = {{"a", "u32", 0, 0, NULL}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"gap", 8, gap, 1}) == GFX_ERROR_INVALID_LAYOUT);
	const gfx_meta_field_t overlap[] = {{"a", "u32", 0, 0, NULL}, {"b", "u16", 2, 0, NULL}, {"c", "u16", 4, 0, NULL}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"overlap", 6, overlap, 3}) == GFX_ERROR_INVALID_LAYOUT);
	const gfx_meta_field_t oob[] = {{"a", "u32", 4, 0, NULL}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"oob", 4, oob, 1}) == GFX_ERROR_INVALID_LAYOUT);
	const gfx_meta_field_t dup[] = {{"a", "u16", 0, 0, NULL}, {"a", "u16", 2, 0, NULL}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"dup", 4, dup, 2}) == GFX_ERROR_INVALID_ARGUMENT);
	const gfx_meta_field_t nohandle_ns[] = {{"a", "handle", 0, 0, NULL}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"h", 4, nohandle_ns, 1}) == GFX_ERROR_INVALID_ARGUMENT);
	const gfx_meta_field_t elem_with_data[] = {{"a", "data", 0, 0, NULL}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"holder", 4, elem_with_data, 1}) == GFX_OK);
	const gfx_meta_field_t bad_elem[] = {{"a", "data", 0, 0, "holder"}};
	test_assert(gfx_meta_register_struct(&reg, &(gfx_meta_struct_t){"bad", 4, bad_elem, 1}) == GFX_ERROR_INVALID_LAYOUT);
	/* Failed registrations leave nothing behind. */
	test_assert(gfx_meta_type_by_name(&reg, "gap") == NULL && gfx_meta_type_by_name(&reg, "bad") == NULL);

	test_assert(gfx_meta_register_op(&reg, 0x90, "vec2", "vec2") == GFX_ERROR_INVALID_LAYOUT); // no header
	test_assert(gfx_meta_register_op(&reg, 0x90, "x", "missing") == GFX_ERROR_UNKNOWN_TYPE);

	gfx_meta_registry_t tiny = {.types = s.types, .type_capacity = 1, .ops = s.ops, .op_capacity = 1, .program = s.program, .program_capacity = 2};
	test_assert(gfx_meta_init(&tiny) == GFX_OK);
	test_assert(gfx_meta_register_struct(&tiny, &vec2_s) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(tiny.program_count == 0 && tiny.type_count == 0);
}

void GfxMeta_test_parse_errors(void)
{
	registry_storage_t s;
	gfx_meta_registry_t reg;
	make_registry(&reg, &s);
	test_assert(gfx_meta_register_builtin(&reg) == GFX_OK);
	uint8_t bytes[512];
	gfx_bytebuf_t out = {bytes, 0, sizeof(bytes)};
	gfx_meta_error_t err;
	struct { const char *text; uint32_t line; } bad[] = {
		{"bogus x=1\n", 1},
		{"\n\nFRAME_BEGIN windw_id=1\n", 3},
		{"FRAME_BEGIN window_id=1 window_id=2\n", 1},
		{"FRAME_BEGIN window_id=x\n", 1},
		{"WINDOW_CREATE present_mode=sometimes\n", 1},
		{"WINDOW_CREATE present_mode=vsync\n", 1},
		{"WINDOW_CREATE width=70000\n", 1},
		{"SET_VIEWPORT x=1.5.2\n", 1},
		{"PASS_DEFINE clear_rgba=[0 1 2]\n", 1},
		{"PASS_DEFINE clear_rgba=[0 1 2 3 4]\n", 1},
		{"PASS_DEFINE clear_rgba=[0 1 2 3\n", 2},
		{"FRAME_BEGIN window_id=1 junk\n", 1},
		{"DATA $x 3\n", 1},
		{"DATA 0 \"a\"\n", 1},
		{"DATA $x nothing [ ]\n", 1},
		{"DATA $x hex(\"abc\")\n", 1},
		{"FRAME_BEGIN window_id=1\nFRAME_END window_id=\"s\"\n", 2},
	};
	for (uint32_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		gfx_result_t r = parse_text(&reg, bad[i].text, &out, &err, NULL, NULL);
		test_assert(r == GFX_ERROR_PARSE);
		test_assert(err.line == bad[i].line);
		if (!i)
			test_assert(err.column == 6);
		test_assert(err.message[0] != 0);
	}
	test_assert(parse_text(&reg, "", &out, &err, NULL, NULL) == GFX_OK && out.offset == 0);
	test_assert(parse_text(&reg, "# only a comment\n\n   \n", &out, &err, NULL, NULL) == GFX_OK && out.offset == 0);

	gfx_bytebuf_t small = {bytes, 0, 8};
	static uint64_t scratch[64];
	static uint8_t payloads[64];
	gfx_meta_symbol_t symbols[1];
	gfx_meta_parse_storage_t st = {.scratch = scratch, .scratch_bytes = sizeof(scratch), .payloads = payloads, .payload_capacity = sizeof(payloads), .symbols = symbols, .symbol_capacity = 1};
	test_assert(gfx_meta_parse(&reg, "FRAME_BEGIN window_id=1\n", &small, &st, &err) == GFX_ERROR_CAPACITY_EXCEEDED);
	out.offset = 0;
	test_assert(gfx_meta_parse(&reg, "FRAME_BEGIN window_id=$a\nFRAME_END window_id=$b\n", &out, &st, &err) == GFX_ERROR_CAPACITY_EXCEEDED);
	test_assert(gfx_meta_parse(&reg, "x", &out, NULL, NULL) == GFX_ERROR_INVALID_ARGUMENT);
}

static const char *all_ops_text =
	"NOP\n"
	"WINDOW_CREATE window_id=$w swapchain_tex_id=$target width=640 height=480 present_mode=VSYNC window_flags=RESIZABLE|HIGH_DPI title_data_id=\"Title \\\"q\\\"\"\n"
	"WINDOW_RESIZE window_id=$w width=800 height=600\n"
	"FRAME_BEGIN window_id=$w\n"
	"FRAME_END window_id=$w\n"
	"BUFFER_CREATE buffer_id=$b size_bytes=64 usage_flags=VERTEX|DYNAMIC\n"
	"BUFFER_UPLOAD buffer_id=$b dst_offset=16 data_id=hex(\"00 01 02 ff\")\n"
	"TEXTURE_CREATE tex_id=$t width=4 height=4 format=RGBA8_SRGB usage_flags=SAMPLED|RENDER_TARGET\n"
	"TEXTURE_UPLOAD tex_id=$t x=1 y=2 width=3 height=4 data_id=hex(\"0a\")\n"
	"SHADER_CREATE shader_id=$vs stage=VERTEX format=SPIRV code_data_id=hex(\"03 02 23 07\") entrypoint_data_id=\"main\" sampler_count=1 storage_texture_count=2 storage_buffer_count=3 uniform_buffer_count=4\n"
	"PIPELINE_CREATE pipeline_id=$p vs_id=$vs fs_id=$vs target_window_id=$w vertex_stride=20 attr_count=2 topology=TRIANGLE_STRIP cull_mode=BACK depth_test=LEQUAL blend_mode=ADDITIVE attrs_data_id=[{location=0 format=FLOAT2 offset=0} {location=1 format=FLOAT3 offset=8}]\n"
	"TYPED_PIPELINE_CREATE pipeline_id=$p vs_id=$vs fs_id=$vs target_window_id=$w vertex_stride=20 attr_count=2 topology=TRIANGLE_STRIP cull_mode=BACK depth_test=LEQUAL blend_mode=ADDITIVE attrs_data_id=[{location=0 format=FLOAT2 offset=0} {location=1 format=FLOAT3 offset=8}] layout_id=7\n"
	"TYPED_DATA 10 7 hex(\"01 02 03\")\n"
	"PASS_BEGIN color_tex_id=$target depth_tex_id=$t clear_flags=COLOR|DEPTH clear_rgba=[0.25 0.5 0.75 1] clear_depth=1\n"
	"SET_VIEWPORT x=0 y=0 width=640 height=480 min_depth=0 max_depth=1\n"
	"SET_SCISSOR x=-1 y=-2 width=3 height=4\n"
	"BIND_PIPELINE pipeline_id=$p\n"
	"BIND_VBUFFER slot=1 buffer_id=$b offset_bytes=8 expected_stride=20\n"
	"BIND_IBUFFER buffer_id=$b offset_bytes=4 index_type=U32\n"
	"BIND_UNIFORM stage=FRAGMENT slot=2 data_id=hex(\"00 00 80 3f\")\n"
	"BIND_TEXTURE slot=3 sampler_flags=LINEAR|REPEAT tex_id=$t\n"
	"DRAW vertex_count=3 first_vertex=1\n"
	"DRAW_INDEXED index_count=6 first_index=2 vertex_offset=-4\n"
	"PASS_END\n"
	"TEXTURE_DESTROY tex_id=$t\n"
	"BUFFER_DESTROY buffer_id=$b\n"
	"SHADER_DESTROY shader_id=$vs\n"
	"PIPELINE_DESTROY pipeline_id=$p\n"
	"WINDOW_DESTROY window_id=$w\n"
	"PASS_DEFINE pass_id=$pass window_id=$w pass_order=2 color_target=$target clear_rgba=[0 0 0 1]\n"
	"DRAW_PACKET pass_id=$pass pipeline_id=$p vertex_buffer_id=$b first_vertex=1 vertex_count=3 vertex_data_id=hex(\"01 02\") layer=TRANSPARENT depth=0.5\n"
	"FRAME_SUBMIT_ALL\n";

void GfxMeta_test_round_trip(void)
{
	registry_storage_t s;
	gfx_meta_registry_t reg;
	make_registry(&reg, &s);
	test_assert(gfx_meta_register_builtin(&reg) == GFX_OK);

	static uint8_t first[8192], second[8192];
	static char text[16384], again[16384];
	gfx_bytebuf_t a = {first, 0, sizeof(first)}, b = {second, 0, sizeof(second)};
	gfx_meta_error_t err;
	test_assert(parse_text(&reg, all_ops_text, &a, &err, NULL, NULL) == GFX_OK);
	test_assert(a.offset > 0);
	test_assert(gfx_meta_print(&reg, first, a.offset, 0, text, sizeof(text), NULL) == GFX_OK);
	test_assert(parse_text(&reg, text, &b, &err, NULL, NULL) == GFX_OK);
	test_assert(a.offset == b.offset && !memcmp(first, second, a.offset));
	test_assert(gfx_meta_print(&reg, second, b.offset, 0, again, sizeof(again), NULL) == GFX_OK);
	test_assert(!strcmp(text, again));
	test_assert(gfx_meta_print(&reg, first, a.offset, GFX_META_PRINT_COLOR, again, sizeof(again), NULL) == GFX_OK);
	test_assert(strstr(again, "\x1b[38;2;160;160;160mstage=\x1b[0m\x1b[33mVERTEX\x1b[0m") != NULL);
	test_assert(strstr(again, "\x1b[38;2;160;160;160mwidth=\x1b[0m\x1b[38;2;181;206;168m640\x1b[0m") != NULL);
	test_assert(strstr(again, "\x1b[32m\"main\"\x1b[0m") != NULL);

	test_assert(gfx_meta_print(&reg, first, a.offset, GFX_META_PRINT_COMMENTS, again, sizeof(again), NULL) == GFX_OK);
	test_assert(parse_text(&reg, again, &b, &err, NULL, NULL) == GFX_OK);
	test_assert(a.offset == b.offset && !memcmp(first, second, a.offset));
	gfx_cmd_iter_t offsets = gfx_cmd_iter(first, a.offset);
	gfx_cmd_view_t record;
	const char *comment = again;
	while (gfx_cmd_next(&offsets, &record)) {
		char expected[32];
		snprintf(expected, sizeof(expected), "# record @%u\n", record.offset);
		comment = strstr(comment, expected);
		test_assert(comment != NULL);
		comment += strlen(expected);
	}
	test_assert(offsets.result.code == GFX_OK && strstr(comment, "# record @") == NULL);

	/* Every registered command appears in the printed text and every enum value survives. */
	for (uint32_t i = 0; i < gfx_meta_op_count(&reg); i++) {
		char probe[64];
		snprintf(probe, sizeof(probe), "\n%s", gfx_meta_op_at(&reg, i)->name);
		if (gfx_meta_op_at(&reg, i)->opcode != GFX_OP_LL_DATA)
			test_assert(strstr(text, probe) != NULL || !strncmp(text, probe + 1, strlen(probe) - 1));
	}
	test_assert(strstr(text, "window_flags=RESIZABLE|HIGH_DPI") != NULL);
	test_assert(strstr(text, "sampler_flags=LINEAR|REPEAT") != NULL);
	test_assert(strstr(text, "SET_SCISSOR x=-1 y=-2") != NULL);
	test_assert(strstr(text, "vertex_stride=20") != NULL);

	/* The records the parser wrote validate as ordinary streams. */
	gfx_cmd_iter_t it = gfx_cmd_iter(first, a.offset);
	gfx_cmd_view_t cmd;
	uint32_t records = 0;
	while (gfx_cmd_next(&it, &cmd))
		records++;
	test_assert(it.result.code == GFX_OK && records > 30);
}

void GfxMeta_test_data_and_symbols(void)
{
	registry_storage_t s;
	gfx_meta_registry_t reg;
	make_registry(&reg, &s);
	test_assert(gfx_meta_register_builtin(&reg) == GFX_OK);
	test_assert(gfx_meta_register_struct(&reg, &vec2_s) == GFX_OK);
	test_assert(gfx_meta_register_struct(&reg, &vertex_s) == GFX_OK);

	uint8_t bytes[1024];
	gfx_bytebuf_t out = {bytes, 0, sizeof(bytes)};
	gfx_meta_line_t lines[64];
	uint32_t line_count;
	gfx_meta_error_t err;
	const char *text =
		"# draws may name data that is defined later\n"
		"DRAW_PACKET pass_id=$p pipeline_id=$pl vertex_count=3 vertex_data_id=$tri\n"
		"\n"
		"DATA $tri vertex [\n"
		"    {pos={x=0 y=1} color=[1 0 0]}\n"
		"    {pos={x=2 y=3} color=[0 1 0]}\n"
		"]\n"
		"PASS_DEFINE pass_id=$p window_id=$w color_target=$t\n"
		"DRAW_PACKET pass_id=$p pipeline_id=$pl vertex_count=1 vertex_data_id=$tri\n";
	test_assert(parse_text(&reg, text, &out, &err, lines, &line_count) == GFX_OK);

	/* Symbols are per namespace and numbered by first use: $p is pass 1, window 1 is $w. */
	gfx_cmd_iter_t it = gfx_cmd_iter(bytes, out.offset);
	gfx_cmd_view_t cmd;
	test_assert(gfx_cmd_next(&it, &cmd) && cmd.header.opcode == GFX_OP_HL_DRAW_PACKET);
	gfx_hl_draw_packet_t first;
	memcpy(&first, cmd.bytes, sizeof(first));
	test_assert(first.pass_id == 1 && first.pipeline_id == 1 && first.vertex_data_id == 1);
	test_assert(gfx_cmd_next(&it, &cmd) && cmd.header.opcode == GFX_OP_LL_DATA);
	cmd_data_t data;
	memcpy(&data, cmd.bytes, sizeof(data));
	test_assert(data.id == 1 && data.size == 2 * sizeof(vertex_t));
	float v[5];
	memcpy(v, (const uint8_t *)data.bytes + sizeof(vertex_t), sizeof(v));
	test_assert(v[0] == 2 && v[1] == 3 && v[3] == 1 && v[4] == 0);
	test_assert(gfx_cmd_next(&it, &cmd) && cmd.header.opcode == GFX_OP_HL_PASS_DEFINE);
	gfx_hl_pass_define_t pass;
	memcpy(&pass, cmd.bytes, sizeof(pass));
	test_assert(pass.pass_id == 1 && pass.window_id == 1 && pass.color_target == 1);
	test_assert(gfx_cmd_next(&it, &cmd) && cmd.header.opcode == GFX_OP_HL_DRAW_PACKET);
	memcpy(&first, cmd.bytes, sizeof(first));
	test_assert(first.vertex_data_id == 1 && !gfx_cmd_next(&it, &cmd) && it.result.code == GFX_OK);

	/* Offsets map back to the text line that produced them. */
	test_assert(line_count == 4);
	test_assert(gfx_meta_line_for_offset(lines, line_count, 0) == 2);
	test_assert(gfx_meta_line_for_offset(lines, line_count, lines[1].stream_offset) == 4);
	test_assert(gfx_meta_line_for_offset(lines, line_count, lines[2].stream_offset) == 8);
	test_assert(gfx_meta_line_for_offset(lines, line_count, out.offset - 1) == 9);
	test_assert(gfx_meta_line_for_offset(lines, 0, 5) == 0);

	/* Typed data prints with its element type and round-trips. */
	static char printed[4096];
	test_assert(gfx_meta_print(&reg, bytes, out.offset, 0, printed, sizeof(printed), NULL) == GFX_OK);
	test_assert(strstr(printed, "DATA 1 hex(") != NULL); /* vertex_data_id has no element type */
	uint8_t pipeline_bytes[512];
	gfx_bytebuf_t p = {pipeline_bytes, 0, sizeof(pipeline_bytes)};
	test_assert(parse_text(&reg, "PIPELINE_CREATE pipeline_id=1 attrs_data_id=[{location=3 format=FLOAT4 offset=12}]\n", &p, &err, NULL, NULL) == GFX_OK);
	test_assert(gfx_meta_print(&reg, pipeline_bytes, p.offset, GFX_META_PRINT_NESTED_NEWLINES,
	                           printed, sizeof(printed), NULL) == GFX_OK);
	test_assert(strstr(printed, "DATA 1 vertex_attr [\n    {location=3 format=FLOAT4 offset=12}\n]") != NULL);
	test_assert(strstr(printed, "attrs_data_id=1") != NULL);
	uint8_t again_bytes[512];
	gfx_bytebuf_t again = {again_bytes, 0, sizeof(again_bytes)};
	test_assert(parse_text(&reg, printed, &again, &err, NULL, NULL) == GFX_OK);
	test_assert(again.offset == p.offset && !memcmp(again_bytes, pipeline_bytes, p.offset));

	/* Unregistered opcodes and bad framing are reported, not guessed at. */
	gfx_cmd_header_t unknown = {0x70, 0, sizeof(unknown)};
	test_assert(gfx_meta_print(&reg, &unknown, sizeof(unknown), 0, printed, sizeof(printed), NULL) == GFX_OK);
	test_assert(strstr(printed, "# unknown opcode 112") != NULL);
	test_assert(gfx_meta_print(&reg, bytes, 3, 0, printed, sizeof(printed), NULL) != GFX_OK);
}

void GfxMeta_test_print_compiled(void)
{
	registry_storage_t s;
	gfx_meta_registry_t reg;
	make_registry(&reg, &s);
	test_assert(gfx_meta_register_builtin(&reg) == GFX_OK);

	const char *text =
		"WINDOW_CREATE window_id=$w swapchain_tex_id=$t width=64 height=64 title_data_id=\"w\"\n"
		"SHADER_CREATE shader_id=$vs stage=VERTEX format=SPIRV code_data_id=hex(\"03 02 23 07 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00\") entrypoint_data_id=\"main\"\n"
		"SHADER_CREATE shader_id=$fs stage=FRAGMENT format=SPIRV code_data_id=hex(\"03 02 23 07\") entrypoint_data_id=\"main\"\n"
		"PIPELINE_CREATE pipeline_id=$p vs_id=$vs fs_id=$fs target_window_id=$w vertex_stride=8 attr_count=1 attrs_data_id=[{location=0 format=FLOAT2 offset=0}]\n"
		"PASS_DEFINE pass_id=$pass window_id=$w color_target=$t clear_rgba=[0 0 0 1]\n"
		"DRAW_PACKET pass_id=$pass pipeline_id=$p vertex_count=3 vertex_data_id=hex(\"00 00 00 00 00 00 80 3f 00 00 80 3f 00 00 00 00 00 00 00 00 00 00 00 00\")\n"
		"FRAME_SUBMIT_ALL\n";
	uint8_t in_bytes[4096], out_bytes[4096];
	gfx_bytebuf_t in = {in_bytes, 0, sizeof(in_bytes)}, out = {out_bytes, 0, sizeof(out_bytes)};
	gfx_meta_error_t err;
	test_assert(parse_text(&reg, text, &in, &err, NULL, NULL) == GFX_OK);

	gfx_data_entry_t entries[64] = {{0}};
	gfx_data_table_t table = {entries, 64};
	uint32_t passes[2], draws[2];
	gfx_tier1_workspace_t work = {.passes = passes, .pass_capacity = 2, .draws = draws, .draw_capacity = 2};
	gfx_validation_result_t v = gfx_test_tier1_compile(in.buf, in.offset, &out, table, work);
	test_assert(v.code == GFX_OK);

	static char printed[8192];
	uint32_t n;
	test_assert(gfx_meta_print_compiled(&reg, &out, &gfx_test_compiler_state, GFX_META_PRINT_ABBREVIATE, printed, sizeof(printed), &n) == GFX_OK);
	test_assert(strstr(printed, "# from ") == NULL);
	test_assert(strstr(printed, "# record @") == NULL);
	test_assert(strstr(printed, "FRAME_BEGIN window_id=1") != NULL);
	test_assert(strstr(printed, "PASS_BEGIN ") != NULL && strstr(printed, "DRAW vertex_count=3") != NULL);
	test_assert(strstr(printed, "FRAME_END window_id=1") != NULL);
	test_assert(strstr(printed, "...(20 bytes)") != NULL);
	test_assert(strstr(printed, "vertex_attr [") != NULL);
	test_assert(gfx_meta_print(&reg, in.buf, in.offset, GFX_META_PRINT_PAD_OPNAMES, printed, sizeof(printed), &n) == GFX_OK);
	char *window_create = strstr(printed, "WINDOW_CREATE");
	char *shader_create = strstr(printed, "SHADER_CREATE");
	char *data_record = strstr(printed, "\nDATA");
	if (data_record)
		data_record++;
	test_assert(window_create && shader_create && data_record);
	char *window_field = strstr(window_create, "window_id=");
	char *shader_field = strstr(shader_create, "shader_id=");
	char *data_value = data_record + strlen("DATA");
	while (*data_value == ' ')
		data_value++;
	test_assert(window_field && shader_field);
	test_assert(window_field - window_create == shader_field - shader_create);
	test_assert(window_field - window_create == data_value - data_record);
	char *vertex_attrs = strstr(printed, "vertex_attr [");
	test_assert(vertex_attrs != NULL);
	char *vertex_attrs_end = strchr(vertex_attrs, ']');
	test_assert(vertex_attrs_end != NULL);
	test_assert(memchr(vertex_attrs, '\n', (size_t)(vertex_attrs_end - vertex_attrs)) == NULL);
	test_assert(gfx_meta_print(&reg, in.buf, in.offset, GFX_META_PRINT_NESTED_NEWLINES,
	                           printed, sizeof(printed), &n) == GFX_OK);
	vertex_attrs = strstr(printed, "vertex_attr [");
	test_assert(vertex_attrs && strstr(vertex_attrs, "vertex_attr [\n    {location=0 format=FLOAT2 offset=0}\n]"));
	test_assert(gfx_meta_print_compiled(&reg, &out, &gfx_test_compiler_state, GFX_META_PRINT_ABBREVIATE | GFX_META_PRINT_PAD_OPNAMES,
	                                    printed, sizeof(printed), &n) == GFX_OK);
	char *frame_begin = strstr(printed, "FRAME_BEGIN");
	char *pass_begin = strstr(printed, "PASS_BEGIN");
	char *draw = strstr(printed, "\nDRAW");
	if (draw)
		draw++;
	data_record = strstr(printed, "\nDATA");
	if (data_record)
		data_record++;
	test_assert(frame_begin && pass_begin && draw && data_record);
	char *frame_field = strstr(frame_begin, "window_id=");
	char *pass_field = strstr(pass_begin, "color_tex_id=");
	char *draw_field = strstr(draw, "vertex_count=");
	data_value = data_record + strlen("DATA");
	while (*data_value == ' ')
		data_value++;
	test_assert(frame_field && pass_field && draw_field);
	test_assert(frame_field - frame_begin == pass_field - pass_begin);
	test_assert(frame_field - frame_begin == draw_field - draw);
	test_assert(frame_field - frame_begin == data_value - data_record);
	test_assert(gfx_meta_print_compiled(&reg, &out, &gfx_test_compiler_state, GFX_META_PRINT_ABBREVIATE | GFX_META_PRINT_COMMENTS, printed, sizeof(printed), NULL) == GFX_OK);
	test_assert(strstr(printed, "# from DRAW_PACKET @") != NULL);
	test_assert(strstr(printed, "# from PASS_DEFINE @") != NULL);
	test_assert(strstr(printed, "# record @0\n") != NULL);
	test_assert(strstr(printed, "...(20 bytes)") != NULL);
	test_assert(gfx_meta_print_compiled(&reg, &out, &gfx_test_compiler_state, GFX_META_PRINT_ABBREVIATE, printed, 16, &n) == GFX_ERROR_CAPACITY_EXCEEDED);

	/* The compiled text is valid input too. */
	test_assert(gfx_meta_print_compiled(&reg, &out, &gfx_test_compiler_state, GFX_META_PRINT_COMMENTS, printed, sizeof(printed), NULL) == GFX_OK);
	uint8_t reparsed[4096];
	gfx_bytebuf_t again = {reparsed, 0, sizeof(reparsed)};
	test_assert(parse_text(&reg, printed, &again, &err, NULL, NULL) == GFX_OK);
	test_assert(again.offset == out.offset && !memcmp(reparsed, out_bytes, out.offset));
}
