#ifndef GFX_TIER1_INTERNAL_H
#define GFX_TIER1_INTERNAL_H

#include <gfx/gfx_tier1.h>
#include <stddef.h>
#include "gfx_validate_internal.h"

typedef struct {
	const void *ptr;
	size_t size;
} gfx_tier1_storage_range_t;

struct gfx_tier1_submission {
	gfx_compiled_stream_t compiled;
	gfx_source_map_entry_t *map;
	uint32_t map_capacity;
	uint32_t output_capacity;
	struct gfx_tier1_submission *next;
};

void gfx_tier1_discard_submissions(gfx_tier1_compiler_t *compiler);
void gfx_tier1_retire_submission(gfx_tier1_compiler_t *compiler);
gfx_result_t gfx_tier1_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size, uint64_t *payload_size);
gfx_result_t gfx_tier1_workspace_check(gfx_tier1_workspace_t workspace, const void *input, uint32_t size, gfx_data_table_t table);
gfx_result_t gfx_tier1_workspace_disjoint(gfx_tier1_workspace_t workspace, const void *ptr, size_t size);
gfx_result_t gfx_tier1_borrowed_data_check(const void *input, uint32_t size, gfx_data_table_t table, gfx_tier1_workspace_t workspace, const gfx_tier1_compiler_t *compiler, const gfx_tier1_storage_range_t *ranges, uint32_t range_count);


#endif
