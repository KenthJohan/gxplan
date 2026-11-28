#include "gfx_backend.h"

#include <string.h>

gfx_execution_result_t gfx_execute_stream(gfx_backend_t *backend,
const void *stream, uint32_t size)
{
	gfx_execution_result_t  result = {.code = GFX_OK, .opcode = UINT16_MAX};
	gfx_validation_result_t validation;
	const uint8_t          *bytes = stream;
	uint32_t                offset;

	if (!backend || !backend->ops || !backend->ops->supports ||
	    !backend->ops->execute) {
		result.code = GFX_ERROR_INVALID_ARGUMENT;
		return result;
	}
	validation = gfx_validate_stream(stream, size);
	if (validation.code != GFX_OK) {
		result.code   = validation.code;
		result.offset = validation.offset;
		result.opcode = validation.opcode;
		return result;
	}
	for (offset = 0; offset < size;) {
		gfx_cmd_header_t header;
		memcpy(&header, bytes + offset, sizeof(header));
		if (!backend->ops->supports(backend, header.opcode)) {
			result.code   = GFX_ERROR_UNSUPPORTED_OPCODE;
			result.offset = offset;
			result.opcode = header.opcode;
			return result;
		}
		offset += header.byte_size;
	}
	for (offset = 0; offset < size;) {
		gfx_cmd_header_t header;
		memcpy(&header, bytes + offset, sizeof(header));
		result.code = backend->ops->execute(backend, header.opcode,
		bytes + offset, header.byte_size, &result.skipped_frames, &result.message);
		if (result.code != GFX_OK) {
			result.offset = offset;
			result.opcode = header.opcode;
			return result;
		}
		offset += header.byte_size;
	}
	result.offset = size;
	if (backend->ops->end_stream)
		result.code = backend->ops->end_stream(backend, &result.message);
	return result;
}

void gfx_backend_destroy(gfx_backend_t *backend)
{
	if (backend && backend->ops && backend->ops->destroy) {
		backend->ops->destroy(backend);
	}
}
