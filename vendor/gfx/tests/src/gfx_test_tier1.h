#ifndef GFX_TEST_TIER1_H
#define GFX_TEST_TIER1_H

#include <gfx/gfx_tier1.h>
#include <string.h>

static gfx_tier1_pipeline_state_t gfx_test_pipeline_registry[4096];
static gfx_tier1_pipeline_state_t gfx_test_pipeline_staging[4096];
static gfx_layout_id_t gfx_test_data_layouts[4096];
static gfx_tier1_compiler_t gfx_test_compiler_state;

static gfx_tier1_compiler_t *gfx_test_tier1_compiler(const void *input, uint32_t size, gfx_data_table_t table)
{
	if (gfx_test_compiler_state.initialized)
		test_assert(gfx_tier1_compiler_destroy(&gfx_test_compiler_state) == GFX_OK);
	gfx_result_t initialized = gfx_tier1_compiler_init(
		&gfx_test_compiler_state, gfx_test_pipeline_registry, gfx_test_pipeline_staging, 4096,
		gfx_test_data_layouts, sizeof(gfx_test_data_layouts) / sizeof(gfx_test_data_layouts[0]),
		2047);
	test_assert(initialized == GFX_OK && table.capacity <= 4096);

	bool has_pipeline_lifecycle = false;
	gfx_cmd_iter_t iter = gfx_cmd_iter(input, size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&iter, &cmd)) {
		if (cmd.header.opcode == GFX_OP_LL_PIPELINE_CREATE ||
		    cmd.header.opcode == GFX_OP_LL_PIPELINE_DESTROY ||
		    cmd.header.opcode == GFX_OP_HL_TYPED_PIPELINE_CREATE)
			has_pipeline_lifecycle = true;
	}
	if (!has_pipeline_lifecycle) {
		iter = gfx_cmd_iter(input, size);
		while (gfx_cmd_next(&iter, &cmd)) {
			if (cmd.header.opcode == GFX_OP_HL_DRAW_PACKET) {
				gfx_hl_draw_packet_t draw;
				memcpy(&draw, cmd.bytes, sizeof(draw));
				if (draw.pipeline_id && draw.pipeline_id < 4096)
					gfx_test_pipeline_registry[draw.pipeline_id] = (gfx_tier1_pipeline_state_t){
						.alive = true, .vertex_stride = 4
					};
			}
		}
	}
	return &gfx_test_compiler_state;
}

static inline gfx_validation_result_t gfx_test_tier1_compile(
	const void *input, uint32_t size, gfx_bytebuf_t *output,
	gfx_data_table_t table, gfx_tier1_workspace_t workspace)
{
	gfx_tier1_compiler_t *compiler = gfx_test_tier1_compiler(input, size, table);
	(void)workspace;
	gfx_bytebuf_t in = {(uint8_t *)input, size, size};
	gfx_result_t code = gfx_tier1_compile(compiler, &in, output);
	gfx_validation_result_t validation = compiler->last_result;
	validation.code = code;
	return validation;
}

static inline gfx_validation_result_t gfx_test_stateful_compile(
	const void *input, uint32_t size, gfx_bytebuf_t *output, gfx_tier1_compiler_t *compiler)
{
	gfx_bytebuf_t in = {(uint8_t *)input, size, size};
	gfx_result_t code = gfx_tier1_compile(compiler, &in, output);
	return (gfx_validation_result_t){code, compiler->last_result.offset, compiler->last_result.opcode};
}

#define gfx_tier1_validate(input, size, table, workspace) \
	gfx_tier1_validate(input, size, table, workspace, gfx_test_tier1_compiler(input, size, table))
#endif
