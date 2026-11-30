#ifndef GFX_TIER1_INTERNAL_H
#define GFX_TIER1_INTERNAL_H

#include <gfx/gfx_tier1.h>
#include <stddef.h>
#include "gfx_validate_internal.h"

gfx_result_t gfx_tier1_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size, uint64_t *payload_size);
gfx_result_t gfx_tier1_workspace_check(gfx_tier1_workspace_t workspace, const void *input, uint32_t size, gfx_data_table_t table);
gfx_result_t gfx_tier1_workspace_disjoint(gfx_tier1_workspace_t workspace, const void *ptr, size_t size);
gfx_result_t gfx_tier1_ranges_disjoint(const void *a, size_t a_size, const void *b, size_t b_size);

#endif
