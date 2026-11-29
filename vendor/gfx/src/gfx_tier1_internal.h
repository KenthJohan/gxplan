#ifndef GFX_TIER1_INTERNAL_H
#define GFX_TIER1_INTERNAL_H

#include <gfx/gfx_tier1.h>
#include "gfx_validate_internal.h"

typedef enum {
	GFX_TIER1_NO_PASS = 0,
	GFX_TIER1_HIGH_PASS,
	GFX_TIER1_LOW_PASS
} gfx_tier1_pass_t;

gfx_result_t gfx_tier1_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size, uint64_t *payload_size);
gfx_result_t gfx_tier1_transition(uint16_t opcode, uint16_t flags, const void *cmd, gfx_stream_state_t *state, gfx_handle_t *window, gfx_tier1_pass_t *pass);

#endif
