#ifndef GFX_TYPES_H
#define GFX_TYPES_H

#include <stdint.h>

/** @file Shared graphics handles, flags, formats, and modes. */

#ifdef __cplusplus
extern "C" {
#endif

/** Caller-assigned resource ID; zero is GFX_NULL_HANDLE.
 * The command field determines the resource namespace. An ID may be reused
 * after destruction; callers must not use stale references.
 */
typedef uint32_t gfx_handle_t;
/** Reserved null handle value. */
#define GFX_NULL_HANDLE ((gfx_handle_t)0)

/** Round an in-process byte count up to a four-byte boundary. */
#define GFX_ALIGN4(x) (((uint32_t)(x) + 3u) & ~3u)

/** Window creation behavior flags. */
typedef enum {
	GFX_WINDOW_NONE = 0, ///< No optional window behavior.
	GFX_WINDOW_RESIZABLE = 1 << 0, ///< Allow the window to be resized.
	GFX_WINDOW_BORDERLESS = 1 << 1, ///< Create a borderless window.
	GFX_WINDOW_FULLSCREEN = 1 << 2, ///< Create the window fullscreen.
	GFX_WINDOW_HIGH_DPI = 1 << 3 ///< Enable high-DPI rendering.
} gfx_window_flags_t;

/** Presentation timing modes. */
typedef enum {
	GFX_PRESENT_IMMEDIATE = 0, ///< Present immediately without vertical synchronization.
	GFX_PRESENT_VSYNC = 1, ///< Present in synchronization with vertical refresh.
	GFX_PRESENT_MAILBOX = 2 ///< Use mailbox presentation when available.
} gfx_present_mode_t;

/** Frame submission options. */
typedef enum {
	GFX_FRAME_DEFAULT = 0, ///< Use default frame behavior.
	GFX_FRAME_NO_VSYNC = 1 << 0 ///< Disable vertical synchronization for this frame.
} gfx_frame_flags_t;

/** Buffer usage capabilities. */
typedef enum {
	GFX_BUFFER_VERTEX = 1 << 0, ///< Buffer can contain vertices.
	GFX_BUFFER_INDEX = 1 << 1, ///< Buffer can contain indices.
	GFX_BUFFER_UNIFORM = 1 << 2, ///< Buffer can contain uniform data.
	GFX_BUFFER_DYNAMIC = 1 << 3 ///< Buffer supports frequent updates.
} gfx_buffer_usage_t;

/** Supported texture pixel formats. */
typedef enum {
	GFX_FORMAT_RGBA8_UNORM = 1, ///< Eight-bit normalized RGBA.
	GFX_FORMAT_RGBA8_SRGB = 2, ///< Eight-bit sRGB RGBA.
	GFX_FORMAT_R8_UNORM = 3, ///< Eight-bit normalized red channel.
	GFX_FORMAT_RGBA16_FLOAT = 4, ///< Sixteen-bit floating-point RGBA.
	GFX_FORMAT_DEPTH24_STENCIL8 = 5, ///< 24-bit depth with 8-bit stencil.
	GFX_FORMAT_DEPTH32_FLOAT = 6 ///< 32-bit floating-point depth.
} gfx_texture_format_t;

/** Texture usage capabilities. */
typedef enum {
	GFX_TEXTURE_SAMPLED = 1 << 0, ///< Texture can be sampled by shaders.
	GFX_TEXTURE_RENDER_TARGET = 1 << 1 ///< Texture can be used as a render target.
} gfx_texture_usage_t;

/** Shader pipeline stages. */
typedef enum {
	GFX_STAGE_VERTEX = 1, ///< Vertex stage.
	GFX_STAGE_FRAGMENT = 2 ///< Fragment stage.
} gfx_shader_stage_t;

/** Supported shader encodings. */
typedef enum {
	GFX_SHADER_SPIRV = 1 ///< SPIR-V shader bytecode.
} gfx_shader_format_t;

/** Supported vertex attribute formats. */
typedef enum {
	GFX_ATTR_FLOAT = 1, ///< One 32-bit floating-point component.
	GFX_ATTR_FLOAT2 = 2, ///< Two 32-bit floating-point components.
	GFX_ATTR_FLOAT3 = 3, ///< Three 32-bit floating-point components.
	GFX_ATTR_FLOAT4 = 4, ///< Four 32-bit floating-point components.
	GFX_ATTR_UBYTE4_NORM = 5, ///< Four normalized unsigned bytes.
	GFX_ATTR_SHORT2_NORM = 6 ///< Two normalized signed shorts.
} gfx_attr_format_t;

/** Primitive topologies. */
typedef enum {
	GFX_TOPOLOGY_TRIANGLES = 0, ///< Independent triangles.
	GFX_TOPOLOGY_TRIANGLE_STRIP = 1, ///< Triangle strip.
	GFX_TOPOLOGY_LINES = 2, ///< Independent line segments.
	GFX_TOPOLOGY_LINE_STRIP = 3, ///< Line strip.
	GFX_TOPOLOGY_POINTS = 4 ///< Individual points.
} gfx_topology_t;

/** Triangle face culling modes. */
typedef enum {
	GFX_CULL_NONE = 0, ///< No face culling.
	GFX_CULL_FRONT = 1, ///< Cull front-facing triangles.
	GFX_CULL_BACK = 2 ///< Cull back-facing triangles.
} gfx_cull_mode_t;

/** Depth test modes. */
typedef enum {
	GFX_DEPTH_OFF = 0, ///< Disable depth testing and writes.
	GFX_DEPTH_LESS = 1, ///< Pass when the incoming depth is less.
	GFX_DEPTH_LEQUAL = 2, ///< Pass when the incoming depth is less than or equal.
	GFX_DEPTH_READ_ONLY = 3 ///< Test depth but do not write depth.
} gfx_depth_mode_t;

/** Blend modes. */
typedef enum {
	GFX_BLEND_OPAQUE = 0, ///< Disable blending.
	GFX_BLEND_ALPHA = 1, ///< Standard source-alpha blending.
	GFX_BLEND_PREMUL_ALPHA = 2, ///< Blending for premultiplied-alpha source pixels.
	GFX_BLEND_ADDITIVE = 3 ///< Additive color blending.
} gfx_blend_mode_t;

/** Render-pass attachment clear flags. */
typedef enum {
	GFX_CLEAR_NONE = 0, ///< Clear no attachments.
	GFX_CLEAR_COLOR = 1 << 0, ///< Clear the color attachment.
	GFX_CLEAR_DEPTH = 1 << 1 ///< Clear the depth attachment.
} gfx_clear_flags_t;

/** Index element widths. */
typedef enum {
	GFX_INDEX_U16 = 1, ///< 16-bit unsigned indices.
	GFX_INDEX_U32 = 2 ///< 32-bit unsigned indices.
} gfx_index_type_t;

/** Texture sampler filtering and address modes. */
typedef enum {
	GFX_SAMPLER_NEAREST = 0, ///< Nearest-neighbor filtering.
	GFX_SAMPLER_LINEAR = 1 << 0, ///< Linear filtering.
	GFX_SAMPLER_CLAMP = 0, ///< Clamp texture coordinates to the edge.
	GFX_SAMPLER_REPEAT = 1 << 1 ///< Repeat texture coordinates.
} gfx_sampler_flags_t;

#ifdef __cplusplus
}
#endif

#endif
