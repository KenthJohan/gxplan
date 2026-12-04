#ifndef GFX_VALIDATE_INTERNAL_H
#define GFX_VALIDATE_INTERNAL_H

#include <gfx/gfx_stream.h>
#include <stddef.h>

typedef enum {
	GFX_STREAM_OUTSIDE_FRAME = 0,
	GFX_STREAM_IN_FRAME,
	GFX_STREAM_IN_PASS
} gfx_stream_state_t;

gfx_result_t gfx_command_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size, uint64_t *payload_size);
gfx_result_t gfx_command_transition(uint16_t opcode, const void *cmd, gfx_stream_state_t *state, gfx_handle_t *frame_window);
gfx_result_t gfx_data_table_reset(gfx_data_table_t table);
gfx_result_t gfx_data_record_validate(gfx_data_table_t table, uint16_t opcode, const uint8_t *record);
gfx_result_t gfx_ranges_disjoint(const void *a, size_t a_size, const void *b, size_t b_size);

#endif
