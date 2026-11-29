#include "gfx_tier1_internal.h"
#include "gfx_validate_internal.h"

#include <math.h>
#include <string.h>

static gfx_validation_result_t result(gfx_result_t code, uint32_t offset, uint16_t opcode)
{
	return (gfx_validation_result_t){ code, offset, opcode };
}

gfx_result_t gfx_tier1_layout(uint16_t opcode, const void *cmd, uint32_t available, uint32_t *fixed_size, uint64_t *payload_size)
{
	switch (opcode) {
	case GFX_OP_HL_PASS_BEGIN:
		*fixed_size = sizeof(gfx_hl_pass_begin_t);
		break;
	case GFX_OP_HL_DRAW:
		*fixed_size = sizeof(gfx_hl_draw_t);
		break;
	case GFX_OP_HL_PASS_END:
		*fixed_size = sizeof(gfx_cmd_header_t);
		break;
	default:
		return gfx_command_layout(opcode, cmd, available, fixed_size, payload_size);
	}
	*payload_size = 0;
	return available < *fixed_size ? GFX_ERROR_INVALID_RECORD_SIZE : GFX_OK;
}

gfx_result_t gfx_tier1_transition(uint16_t opcode, uint16_t flags, const void *cmd, gfx_stream_state_t *state, gfx_handle_t *window, gfx_tier1_pass_t *pass)
{
	if (opcode >= GFX_OP_TIER1_MIN && opcode <= GFX_OP_TIER1_MAX) {
		if (flags)
			return GFX_ERROR_UNSUPPORTED_VALUE;
		switch (opcode) {
		case GFX_OP_HL_PASS_BEGIN: {
			gfx_hl_pass_begin_t value;
			memcpy(&value, cmd, sizeof(value));
			if (*state != GFX_STREAM_IN_FRAME || *pass != GFX_TIER1_NO_PASS)
				return GFX_ERROR_INVALID_ORDER;
			if (!value.color_target)
				return GFX_ERROR_INVALID_HANDLE;
			for (unsigned i = 0; i < 4; i++)
				if (!isfinite(value.clear_rgba[i]))
					return GFX_ERROR_UNSUPPORTED_VALUE;
			*state = GFX_STREAM_IN_PASS;
			*pass  = GFX_TIER1_HIGH_PASS;
			return GFX_OK;
		}
		case GFX_OP_HL_DRAW: {
			gfx_hl_draw_t value;
			memcpy(&value, cmd, sizeof(value));
			if (*pass != GFX_TIER1_HIGH_PASS)
				return GFX_ERROR_INVALID_ORDER;
			if (!value.pipeline_id || !value.vertex_buffer_id)
				return GFX_ERROR_INVALID_HANDLE;
			if (!value.vertex_count || value.first_vertex > INT32_MAX || value.vertex_count > INT32_MAX)
				return GFX_ERROR_UNSUPPORTED_VALUE;
			return GFX_OK;
		}
		case GFX_OP_HL_PASS_END:
			if (*pass != GFX_TIER1_HIGH_PASS)
				return GFX_ERROR_INVALID_ORDER;
			*state = GFX_STREAM_IN_FRAME;
			*pass  = GFX_TIER1_NO_PASS;
			return GFX_OK;
		default:
			return GFX_ERROR_UNSUPPORTED_OPCODE;
		}
	}
	if (*pass == GFX_TIER1_HIGH_PASS)
		return GFX_ERROR_INVALID_ORDER;
	if (*state != GFX_STREAM_OUTSIDE_FRAME &&
	    ((opcode >= GFX_OP_LL_WINDOW_CREATE && opcode <= GFX_OP_LL_WINDOW_DESTROY) || (opcode >= GFX_OP_LL_BUFFER_CREATE && opcode <= GFX_OP_LL_PIPELINE_DESTROY)))
		return GFX_ERROR_INVALID_ORDER;
	gfx_result_t code = gfx_command_transition(opcode, cmd, state, window);
	if (code != GFX_OK)
		return code;
	if (opcode == GFX_OP_LL_PASS_BEGIN)
		*pass = GFX_TIER1_LOW_PASS;
	else if (opcode == GFX_OP_LL_PASS_END)
		*pass = GFX_TIER1_NO_PASS;
	return GFX_OK;
}

void gfx_tier1_stream_reset(gfx_tier1_stream_t *stream)
{
	gfx_stream_reset(&stream->stream);
	stream->pass = GFX_TIER1_NO_PASS;
}

gfx_result_t gfx_tier1_stream_push(gfx_tier1_stream_t *stream, uint16_t opcode, uint16_t flags, const void *cmd, uint32_t cmd_size, const void *extra, uint32_t extra_size)
{
	if (!stream)
		return GFX_ERROR_INVALID_ARGUMENT;
	gfx_stream_t *raw = &stream->stream;
	if (raw->error != GFX_OK)
		return raw->error;
	if (!raw->bytes.buf || !cmd || cmd_size < sizeof(gfx_cmd_header_t) || (cmd_size & 3u) || (!extra && extra_size) || raw->bytes.offset > raw->bytes.capacity ||
	    (raw->bytes.offset & 3u) || raw->state < GFX_STREAM_OUTSIDE_FRAME || raw->state > GFX_STREAM_IN_PASS || stream->pass < GFX_TIER1_NO_PASS ||
	    stream->pass > GFX_TIER1_LOW_PASS || ((raw->state == GFX_STREAM_IN_PASS) != (stream->pass != GFX_TIER1_NO_PASS))) {
		raw->error = GFX_ERROR_INVALID_ARGUMENT;
		return raw->error;
	}

	uint32_t     fixed_size;
	uint64_t     payload_size;
	gfx_result_t code = gfx_tier1_layout(opcode, cmd, cmd_size, &fixed_size, &payload_size);
	if (code == GFX_ERROR_INVALID_RECORD_SIZE)
		code = GFX_ERROR_INVALID_COMMAND_SIZE;
	if (code == GFX_OK && fixed_size != cmd_size)
		code = GFX_ERROR_INVALID_COMMAND_SIZE;
	if (code == GFX_OK && payload_size != extra_size)
		code = GFX_ERROR_INVALID_PAYLOAD_SIZE;
	gfx_stream_state_t state  = raw->state;
	gfx_handle_t       window = raw->frame_window;
	gfx_tier1_pass_t   pass   = stream->pass;
	if (code == GFX_OK)
		code = gfx_tier1_transition(opcode, flags, cmd, &state, &window, &pass);
	if (code != GFX_OK) {
		raw->error = code;
		return code;
	}
	code = gfx_stream_push_unsafe(raw, opcode, flags, cmd, cmd_size, extra, extra_size);
	if (code == GFX_OK) {
		raw->state        = state;
		raw->frame_window = window;
		stream->pass      = pass;
	}
	return code;
}

gfx_validation_result_t gfx_tier1_validate(const void *input, uint32_t size)
{
	const uint8_t     *bytes  = input;
	uint32_t           offset = 0;
	gfx_stream_state_t state  = GFX_STREAM_OUTSIDE_FRAME;
	gfx_handle_t       window = GFX_NULL_HANDLE;
	gfx_tier1_pass_t   pass   = GFX_TIER1_NO_PASS;
	if (!bytes && size)
		return result(GFX_ERROR_NULL_STREAM, 0, UINT16_MAX);
	while (offset < size) {
		uint32_t         remaining = size - offset;
		gfx_cmd_header_t header;
		if (remaining < sizeof(header))
			return result(GFX_ERROR_TRUNCATED_HEADER, offset, UINT16_MAX);
		memcpy(&header, bytes + offset, sizeof(header));
		if (header.byte_size < sizeof(header) || (header.byte_size & 3u))
			return result(GFX_ERROR_INVALID_RECORD_SIZE, offset, header.opcode);
		if (header.byte_size > remaining)
			return result(GFX_ERROR_TRUNCATED_RECORD, offset, header.opcode);
		uint32_t     fixed_size;
		uint64_t     payload_size;
		gfx_result_t code = gfx_tier1_layout(header.opcode, bytes + offset, header.byte_size, &fixed_size, &payload_size);
		if (code != GFX_OK)
			return result(code, offset, header.opcode);
		if ((uint64_t)fixed_size + ((payload_size + 3u) & ~(uint64_t)3u) != header.byte_size)
			return result(GFX_ERROR_INVALID_PAYLOAD_SIZE, offset, header.opcode);
		code = gfx_tier1_transition(header.opcode, header.flags, bytes + offset, &state, &window, &pass);
		if (code != GFX_OK)
			return result(code, offset, header.opcode);
		offset += header.byte_size;
	}
	if (state == GFX_STREAM_IN_PASS)
		return result(GFX_ERROR_INCOMPLETE_PASS, offset, UINT16_MAX);
	if (state == GFX_STREAM_IN_FRAME)
		return result(GFX_ERROR_INCOMPLETE_FRAME, offset, UINT16_MAX);
	return result(GFX_OK, offset, UINT16_MAX);
}
