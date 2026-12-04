# Graphics command demo

## Current implementation

The demo records in-process commands and executes them through a backend-neutral
dispatcher. The first implementation uses SDL3 GPU with Vulkan and SPIR-V.
It creates a resizable window and draws a colored triangle until the window
is closed.

This demo uses the Tier 2 interface directly; `gfx` also provides a narrow
Tier 1 compiler demonstrated by demo3. There is no SDL + OpenGL backend. Stream
records are 4-byte aligned, may be unaligned, and are read with `memcpy`.
Variable data is referenced by fixed-size `GFX_OP_LL_DATA` descriptors and
stream-local IDs; payload memory remains caller-owned and must outlive
execution and remain immutable while used. The backend targets window swapchains only; offscreen render
targets are not implemented. These are the current implementation details, not
the target described below.

## Target architecture and proposal status

The target is a minimal, backend-neutral rendering and windowing command system
in C99/C11 with two separated tiers. The current implementation and future
direction are intentionally distinguished; see
[the opcode design note](../../docs/design/opcode-layers.md) for labels and
proposal status.

- **ADOPTED boundary:** Reserved high-level opcode range `0x80–0xFF` and
  low-level opcode range `0x00–0x3F`. Three Tier 1 pass/draw records and a
  compiler to Tier 2 are implemented.
- **IMPLEMENTED:** The low-level RHI command stream uses `GFX_OP_LL_` opcodes
  and is executed by thin rendering backends. The prototype implements an
  SDL3 GPU backend.
- **PROPOSAL:** Optimizing draw ordering, instancing, batching, and direct
  backend calls are not implemented.
- **PROPOSAL / future backend:** An SDL + OpenGL backend remains a target,
  but is not present in the current prototype.

The command stream is an **in-process, host-endian C ABI**, not a wire format.
It is not designed for network transport, cross-process use, or independent
language implementations. Command fields use fixed-width integer types (and
`float` where needed). Current command records are padded to four-byte sizes
and may start at unaligned addresses. Resource identities use `gfx_handle_t`,
with zero reserved for null; upload, shader, title, and pipeline-attribute data
are recorded once under stream-local data IDs. The resulting stream must remain
unchanged until execution returns. Frame compilation, validation, and execution
should use caller-owned buffers or preallocated backend storage, without
per-frame or per-draw allocation.

**ADOPTED target principle:** The system stays geometry- and scene-agnostic:
vertex and uniform data are opaque byte spans, and the protocol does not define
meshes, cameras, materials, scene graphs, or input events. Flecs is an allowed
dependency and its containers may be used for implementation storage; they do not add ECS
concepts to the rendering protocol. Tier 1 remains a flat ordered command
sequence, not a render graph. Frames and passes do not nest, and buffer and
texture uploads occur outside render passes. `WINDOW_CREATE` registers a
swapchain texture handle, and `PASS_BEGIN` targets a color texture handle
uniformly for swapchain or offscreen targets.

For the status-labeled two-layer opcode design, including proposals and
non-goals, see [the design note](../../docs/design/opcode-layers.md).

## Build and run

The reusable graphics implementation is the `gfx` Bake package in
`vendor/gfx`; it provides the command stream, validator, dispatcher, and SDL3
GPU backend. From the repository root, build the package with
`bake rebuild vendor/gfx`, then build with `bake rebuild apps/demo1` and run
with `bake run apps/demo1`. A working SDL3 video driver, Vulkan implementation
and display are required. The executable also accepts `--frames N` to exit
after N frame attempts, including skipped frames; for example,
`apps/demo1/.bake/x64-Linux-debug/demo1 --frames 10` on a Linux debug build.

The embedded shaders are generated from `shaders/triangle.vert` and
`shaders/triangle.frag`. After changing either shader, run
`sh apps/demo1/shaders/build.sh` from the repository root. Generation requires
`glslc`, `spirv-val` and `xxd`; the generated `src/gfx_triangle_shaders.h` is
checked in, so those tools are not needed for an ordinary build. The generated
bytes must be regenerated with the same compiler version for byte-for-byte
reproducibility. The shaders use entry point `main` and no shader resources.
The GPU integration suite has its own triangle shader fixtures under
`vendor/gfx/tests/shaders`; regenerate them with
`sh vendor/gfx/tests/shaders/build.sh` after changing those fixtures.

Run all graphics tests with `bake test vendor/gfx/tests`. The `GfxValidator`
suite covers the CPU command stream and validation paths; `GfxGpu` exercises
rendering, resize, minimized/restore, preflight and injected failure paths.
Running the full test project requires a display and Vulkan GPU driver. A
minimized window does not necessarily produce a null SDL swapchain texture;
the null-texture case is also injected.

## Backend contract

`gfx_backend_sdlgpu_execute` executes a stream directly. A stream is
structurally validated before any backend operation, then every opcode is
checked for backend support before any record is executed. Complete records
with Tier 1 opcodes `0x80–0xFF` are rejected during structural validation with
`GFX_ERROR_UNSUPPORTED_OPCODE`, the exact byte offset and opcode; they never
reach the backend. Unknown opcodes outside that range return
`GFX_ERROR_UNKNOWN_OPCODE`. Malformed record sizes and truncated headers or
records are reported before opcode classification. Structural or
unsupported-opcode failures therefore have no backend effects. Under the
current prototype, the producer owns the byte stream and must keep it
unchanged until execution returns; referenced data is read from the validated
resources or transfer buffers before the call returns.
Current records may be unaligned and are read using `memcpy`, not casts to
command-structure pointers; see the project goal for the intended ABI. A
backend stream-end flush submits deferred work after all records
have succeeded; it is not called after preflight or command failures.

Semantic and GPU errors stop at the failing command, with the byte offset,
opcode, error code and a backend-owned message. Previous effects are not
rolled back. For the SDL backend, any execution error makes the context
unusable; destroy it rather than submitting further streams. Errors in
preflight do not poison the context. A successful frame with no available
swapchain texture is skipped, counted in `skipped_frames`, and is not an
error. After a successful swapchain acquisition SDL requires submission rather
than cancellation, including during failure cleanup, so a partially recorded
frame may be submitted on error. Cleanup errors are logged.

The SDL backend batches consecutive buffer uploads to different buffers in one
copy pass and submits the batch before a non-upload command or at stream end.
Uploads to the same buffer start a new batch to preserve write order. If a
later upload fails, previously recorded uploads are flushed before returning
the original error; a secondary flush failure is logged. A flush failure before
another command is reported at that command's offset without executing it;
an end-of-stream flush failure reports the stream length and opcode
`UINT16_MAX`. Texture uploads are not yet supported.

SDL video initialization, event processing, backend creation, execution and
destruction must all run on the window-creation thread. The caller initializes
and quits SDL video. The backend owns its SDL GPU device and all resources it
creates. It waits for the GPU and releases remaining resources during
destruction. Completed resources persist across streams until destroyed.
The optional portable rendering baseline is defined in
[gfx-core-conformance.md](../../docs/design/gfx-core-conformance.md); SDL
opcode support and draw-call tests alone do not establish baseline conformance.
The baseline presentation capture harness and its X11 prerequisites are
documented in that specification.
The SDL backend uses separate, direct-indexed window, texture, buffer, shader
and pipeline namespaces, each with valid IDs 1 through 2047 (zero is null).
The same numeric ID can name resources of different types. Creating a duplicate
within a type or using a handle absent from the command's required namespace is
an error. A wrong-type reference cannot be detected if its numeric ID is also
present in the required namespace. Swapchains occupy texture slots, so a swapchain
and another texture cannot share an ID. Reusing an ID after destruction is
permitted; handles do not carry generations, so callers must not use stale
references after reuse. Destroy a window's pipelines before destroying the
window. Swapchain handles belong to their windows and are invalidated with
them.

Window sizes in create/resize commands are SDL logical window coordinates,
not drawable pixels. The swapchain is acquired afresh for each frame and
SDL's default viewport uses the acquired drawable size; resizing and pixel
density changes therefore do not require a fixed-size framebuffer. An explicit
viewport uses drawable pixels. A frame's color target must be that window's
swapchain handle. Pipelines explicitly name the window whose swapchain format
they target. Resource/window operations are restricted to outside frames by
this backend, although the structural validator permits them outside passes.

The SDL backend supports NOP; window create/resize/destroy; frame begin/end;
vertex buffer create/upload/destroy; shader create/destroy; pipeline
create/destroy; pass begin/end; viewport, pipeline and vertex-buffer bindings;
and non-indexed draw. Other known opcodes fail preflight. Command flags must be
zero. The implemented subset accepts vsync, resizable/high-DPI windows,
vertex-only buffers, SPIR-V vertex/fragment shaders without resources, and
triangle-list opaque pipelines without depth or culling. Pipelines support up
to 16 distinct float/float2/float3/float4 attributes in vertex slot zero;
stride and attribute offsets are four-byte aligned. Upload offsets and sizes
are four-byte aligned and bounded by buffer size. Draws require both bindings
and a range within the vertex buffer; vertex binding offsets must be four-byte
aligned. Newly created buffer contents are
undefined until uploaded. Passes clear the window color target and do not use
depth. Other values fail explicitly at execution. The format is an internal C
representation, not a versioned or portable binary protocol.
