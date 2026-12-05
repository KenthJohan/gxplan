#include <gfx/gfx_meta.h>
#include <gfx/gfx_tier1.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static gfx_meta_type_t        types[GFX_META_BUILTIN_TYPES];
static gfx_meta_op_t          ops[GFX_META_BUILTIN_OPS];
static gfx_meta_pop_t         program[GFX_META_BUILTIN_PROGRAM];
static uint8_t                in_bytes[1 << 16];
static uint8_t                out_bytes[1 << 16];
static uint8_t                payloads[1 << 16];
static uint64_t               scratch[4096];
static gfx_meta_symbol_t      symbols[128];
static gfx_meta_line_t        lines[256];
static gfx_tier1_pipeline_state_t pipelines[2048], pipeline_staging[2048];
static gfx_layout_id_t data_layout_ids[64];
static char                   text[1 << 16];
static char                   printed[1 << 18];

static char *read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	size_t n = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[n] = 0;
	return text;
}

int main(int argc, char **argv)
{
	// print current directory
	char cwd[1024];
	if (getcwd(cwd, sizeof(cwd)) != NULL) {
		printf("Current directory: %s\n", cwd);
	}
	const char *path = argc > 1 ? argv[1] : "triangle.gfx";
	if (!read_file(path)) {
		fprintf(stderr, "cannot read %s\n", path);
		return 1;
	}

	gfx_meta_registry_t reg = {.types = types, .type_capacity = GFX_META_BUILTIN_TYPES, .ops = ops, .op_capacity = GFX_META_BUILTIN_OPS, .program = program, .program_capacity = GFX_META_BUILTIN_PROGRAM};
	gfx_meta_init(&reg);
	if (gfx_meta_register_builtin(&reg) != GFX_OK) {
		fprintf(stderr, "builtin registration failed\n");
		return 1;
	}

	gfx_bytebuf_t            in = {in_bytes, 0, sizeof in_bytes};
	gfx_meta_parse_storage_t st = {.scratch = scratch, .scratch_bytes = sizeof scratch, .payloads = payloads, .payload_capacity = sizeof payloads, .symbols = symbols, .symbol_capacity = 128, .lines = lines, .line_capacity = 256};
	gfx_meta_error_t         err;
	if (gfx_meta_parse(&reg, text, &in, &st, &err) != GFX_OK) {
		fprintf(stderr, "%s:%u:%u: %s\n", path, err.line, err.column, err.message);
		return 1;
	}

	gfx_bytebuf_t           out   = {out_bytes, 0, sizeof out_bytes};
	gfx_tier1_compiler_t compiler;
	gfx_result_t initialized = gfx_tier1_compiler_init(&compiler, pipelines, pipeline_staging, 2048,
		data_layout_ids, 64, 100);
	if (initialized != GFX_OK) {
		fprintf(stderr, "%s: compiler initialization failed (code %d)\n", path, initialized);
		return 1;
	}
	gfx_result_t code = gfx_tier1_compile(&compiler, &in, &out);
	gfx_validation_result_t v = compiler.last_result;
	if (code != GFX_OK) {
		fprintf(stderr, "%s:%u: validation failed (code %d, opcode %u)\n", path,
		gfx_meta_line_for_offset(st.lines, st.line_count, v.offset), v.code, v.opcode);
		if (gfx_tier1_compiler_destroy(&compiler) != GFX_OK)
			fprintf(stderr, "compiler destruction failed\n");
		return 1;
	}

	printf("=== Tier 1 (parsed from %s) ===\n", path);
	code = gfx_meta_print(&reg, in.buf, in.offset, GFX_META_PRINT_FULL|GFX_META_PRINT_COLOR|GFX_META_PRINT_PAD_OPNAMES, printed, sizeof printed, NULL);
	if (code != GFX_OK) {
		fprintf(stderr, "%s: Tier 1 printing failed (code %d)\n", path, code);
		if (gfx_tier1_compiler_destroy(&compiler) != GFX_OK)
			fprintf(stderr, "compiler destruction failed\n");
		return 1;
	}
	fputs(printed, stdout);
	printf("\n=== Tier 2 (compiled) ===\n");
	code = gfx_meta_print_compiled(&reg, &out, &compiler, GFX_META_PRINT_FULL|GFX_META_PRINT_COLOR|GFX_META_PRINT_PAD_OPNAMES, printed, sizeof printed, NULL);
	if (code != GFX_OK) {
		fprintf(stderr, "%s: Tier 2 printing failed (code %d)\n", path, code);
		if (gfx_tier1_compiler_destroy(&compiler) != GFX_OK)
			fprintf(stderr, "compiler destruction failed\n");
		return 1;
	}
	fputs(printed, stdout);
	if (gfx_tier1_compiler_destroy(&compiler) != GFX_OK) {
		fprintf(stderr, "compiler destruction failed\n");
		return 1;
	}
	return 0;
}
