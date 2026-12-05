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
	gfx_result_t initialized = gfx_tier1_compiler_init(
		&gfx_test_compiler_state, gfx_test_pipeline_registry, gfx_test_pipeline_staging, 4096,
		gfx_test_data_layouts, sizeof(gfx_test_data_layouts) / sizeof(gfx_test_data_layouts[0]),
		2047, 1, 1);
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

#define gfx_tier1_validate(input, size, table, workspace) \
	gfx_tier1_validate(input, size, table, workspace, gfx_test_tier1_compiler(input, size, table))
#define gfx_tier1_compile(input, size, output, map, map_capacity, compiled, table, workspace) \
	gfx_tier1_compile(input, size, output, map, map_capacity, compiled, table, workspace, gfx_test_tier1_compiler(input, size, table))

#endif
