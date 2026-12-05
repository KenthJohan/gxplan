#ifndef GFX_RESULT_H
#define GFX_RESULT_H

/** @file Result codes returned by graphics operations. */

/** Operation status; zero represents success and nonzero values identify errors. */
typedef enum {
	GFX_OK = 0, ///< Operation succeeded.
	GFX_ERROR_INVALID_ARGUMENT, ///< An argument or API state is invalid.
	GFX_ERROR_SIZE_OVERFLOW, ///< A calculated size exceeded the supported range.
	GFX_ERROR_CAPACITY_EXCEEDED, ///< Destination storage capacity was exhausted.
	GFX_ERROR_UNKNOWN_OPCODE, ///< An opcode has no known command layout.
	GFX_ERROR_INVALID_COMMAND_SIZE, ///< Fixed command size is invalid.
	GFX_ERROR_INVALID_PAYLOAD_SIZE, ///< Variable payload size is invalid.
	GFX_ERROR_INVALID_ORDER, ///< Operation would violate stream ordering.
	GFX_ERROR_FRAME_WINDOW_MISMATCH, ///< Frame begin and end referenced different windows.
	GFX_ERROR_NULL_STREAM, ///< Required stream storage was NULL.
	GFX_ERROR_TRUNCATED_HEADER, ///< A record header was incomplete.
	GFX_ERROR_INVALID_RECORD_SIZE, ///< A record size was invalid or unpadded.
	GFX_ERROR_TRUNCATED_RECORD, ///< A record was truncated at the stream end.
	GFX_ERROR_INCOMPLETE_FRAME, ///< Stream ended while a frame remained open.
	GFX_ERROR_INCOMPLETE_PASS, ///< Stream ended while a pass remained open.
	GFX_ERROR_UNSUPPORTED_OPCODE, ///< Opcode is not supported in this API layer.
	GFX_ERROR_UNSUPPORTED_VALUE, ///< An opcode argument value is unsupported.
	GFX_ERROR_INVALID_HANDLE, ///< A referenced resource handle is invalid.
	GFX_ERROR_BACKEND, ///< A backend operation failed.
	GFX_ERROR_PARSE, ///< Command text is malformed.
	GFX_ERROR_UNKNOWN_TYPE, ///< A reflection descriptor names an unregistered type.
	GFX_ERROR_INVALID_LAYOUT, ///< A reflection descriptor does not match a valid record layout.
	GFX_ERROR_OUT_OF_MEMORY ///< An internal allocation failed.
} gfx_result_t;

#endif
