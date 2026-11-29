#ifndef GFX_BACKEND_H
#define GFX_BACKEND_H

#include "gfx_commands.h"

/** @file Common backend execution result. */

#ifdef __cplusplus
extern "C" {
#endif

/** Result of validating or executing a command stream. */
typedef struct {
	gfx_result_t code; ///< Operation or execution status.
	uint32_t     offset; ///< Failing or stopping byte offset.
	uint16_t     opcode; ///< Failing or stopping opcode; UINT16_MAX for stream end.
	uint32_t     skipped_frames; ///< Successfully completed frames without a drawable.
	const char *message; ///< Backend-owned message, valid until the next backend operation.
} gfx_execution_result_t;

#ifdef __cplusplus
}
#endif

#endif
