# Opcode layers and compiler opportunities

- **Status:** Mixed reference: implementation facts, adopted directions, and proposals
- **Scope:** High-level and low-level opcode relationship; compiler behavior

This note separates implementation reality from future design options. Statements
and sections are labeled so that readers do not interpret a proposal as an API
contract or implemented behavior.

## Status vocabulary

- **IMPLEMENTED**: verified in the current prototype and covered by tests.
- **ADOPTED**: a selected project direction; implementation and detailed API
  fields may still be pending.
- **PROPOSAL**: an option requiring further API decisions and tests before adoption.
- **DEFERRED**: intentionally not part of v1 or the next implementation step.
- **OUT OF SCOPE**: excluded from the rendering protocol and not expected in v1.

The labels apply to the following statement or section, not merely to the note
as a whole. Only **IMPLEMENTED** and **ADOPTED** statements may be cited as
requirements for implementation work.

## Two opcode layers

**IMPLEMENTED / ADOPTED boundary**

The implementation reserves two opcode ranges for the target architecture:

- **High-level range (`0x80–0xFF`)**: reserved for declarative rendering intent.
  The frame-scoped submission contract below is adopted. Tier 2-only validation
  and execution continue to reject all records in this range.
- **Low-level range (`0x00–0x3F`, named with the `GFX_OP_LL_` prefix)**:
  implemented explicit RHI operations for a backend to execute.

**ADOPTED v1**

Tier 1 is a frame-scoped collection of render submissions, not an executable
command sequence. Systems may append render submissions in any order and may
interleave submissions for different windows and passes. Input order is
submission provenance only; it does not prescribe execution order.

The collection has the following conceptual records:

- `HL_PASS_DEFINE` declares a logical pass with a unique `pass_id`,
  `window_id`, `pass_order`, target, and pass load/clear behavior. A pass is
  identified by `pass_id` for this collection only. Its definition may appear
  anywhere in the collection; it need not be adjacent to its draw packets.
- `HL_DRAW_PACKET` declares a draw and references its pass by `pass_id`.
  Packets for one pass may be fragmented throughout the input and may be
  interleaved with definitions or packets for other passes.
- `HL_FRAME_SUBMIT_ALL` closes and finalizes the collection. It occurs exactly
  once, after all submissions, and no records follow it. Compilation validates
  the complete collection before producing executable output.

Pass IDs must be unique within a collection, every draw must reference exactly
one defined pass, and pass definitions must not conflict. `pass_order` is
unique within a window and determines execution order of that window's passes;
pass IDs are not ordering keys. Compilation emits one complete Tier 2 frame
per referenced window, with windows in ascending `window_id` order and passes
in ascending `pass_order` within each window. A defined pass with no draws is
still emitted, so its clear/load behavior remains observable.

Grouping submissions by window and pass is mandatory. Reordering draws within
a pass is permitted only by an explicit draw layer whose semantics
preserve observable draw ordering. Without such a policy, the compiler
preserves packet submission order within that pass. Deduplicating draw packets
is not implied: repeated draws may be intentional. The compiler may eliminate
redundant state changes or batch compatible draws only when doing so preserves
the pass's declared ordering and rendering semantics.

This unordered contract applies to render submissions, not arbitrary resource
lifecycle operations. An ordered prefix may contain data, resource and window
lifecycle operations and `LL_NOP`. Raw low-level frames, passes, bindings and
draws are not permitted. After the first pass definition or draw packet, only
data definitions may be interleaved with high-level records. Prefix operations
execute in input order before all generated frames, and data definitions
precede their uses. To update
resources between draws or tear them down after a frame, execute a separate
stream. A submit-all with no pass definitions is valid.

Draws default to ordered submission. Explicit opaque and transparent runs
permit the stable sorting defined in the core conformance specification;
identical consecutive bindings are eliminated. Draw merging is deferred. Pass
definitions specify a swapchain color target and a finite clear color; passes
always clear and store, including empty passes.

V1 high-level passes target their declared window's swapchain, and pipelines
must target that window. The SDL backend checks these conditions and buffer
bounds at runtime. Tier 2 remains a fully ordered stream: the compiler is
responsible for translating the unordered Tier 1 collection into complete
window frames, passes, state changes, and draws.

The C layouts and transient scratch reservations are defined in
`gfx_tier1.h`.

**IMPLEMENTED**

The Tier 1 compiler validates the collection and emits grouped Tier 2 frames.
Low-level prefix operations are preserved in order. Unknown Tier 1 records
remain unsupported, and structural acceptance does not imply that a backend
supports every low-level command. The optional portable
rendering baseline and its conformance evidence are specified in
[gfx-core-conformance.md](./gfx-core-conformance.md); supporting its opcodes
alone is not a baseline conformance claim.

The current SDL subset uses opaque triangle pipelines without depth, slot-zero
vertex input and the drawable-size default viewport; it clears the swapchain
using SDL GPU load/store operations. An OpenGL implementation must explicitly
establish equivalent viewport, scissor and color write masks for full-target
clears and equivalent draw state, and document framebuffer color-space and
coordinate conventions. This mapping is a target, not a verified backend.

Records use a 4-byte padded in-process layout, not a portable wire format.
Callers append initialized command bytes directly and define variable data in
separate stream-local ID records. Callers provide separate non-overlapping
input and output buffers; the compiler owns and reuses its lookup table,
workspace, and source-map storage until reset or destruction.
Compilation copies data definitions and prefix records. Input remains immutable
during compilation; output and map remain
immutable through execution and error reporting. Compilation failure publishes
no output or map. Backend preflight precedes side effects, but runtime errors
are not transactional. The adopted unordered compiler maps every emitted record
to its originating input record; because compilation groups submissions,
source-map input offsets need not be monotonic. End-of-collection failures
have no originating record.

**IMPLEMENTED**

`gfx_tier1_compile` compiles the Tier 1 collection against caller-owned
transactional pipeline state into a Tier 2 byte buffer. Successful compilation
commits the compiler's pipeline registry and scratch capacity. The caller must
execute each successful output exactly once and successfully before compiling
the next stream. The Tier 2 backend is unaware of the compiler and cannot
enforce this ordering. External Tier 2 operations must not change the
compiler-tracked pipelines or the reserved scratch-buffer handle.

The compiler owns the latest source map; map an exact backend record offset
with `gfx_compiler_map_error_offset` before the next compilation or reset.
Offsets without an originating record, including stream-end failures, map to
`UINT32_MAX`. Source payloads referenced by compiled data records remain
borrowed and immutable until execution returns.

On any backend execution error, report the backend-owned error message and
map the offset before destroying the backend, then reset the compiler. If
continuing, create a fresh backend and replay the startup resource stream.
The same recovery is required if a successful compilation is abandoned.
Compiler reset alone cannot undo backend side effects. Normal shutdown
destroys the backend, which also releases its scratch buffer.

`gfx_backend_sdlgpu_execute` remains Tier 2-only. Command serialization does
not validate the input rules; compilation validates them before lowering.

**PROPOSAL**

The low-level opcode layer should be replaceable by direct compilation in the
future. High-level commands should not depend on the exact encoding or
persistence of low-level records. A backend may eventually receive direct
draw-phase calls instead of a serialized Tier 2 stream, while preserving the
same ordering and error semantics. This requires a compiled representation or
execution interface that can express both output paths; the current compiler
only produces stream output.

## Compiler optimization opportunities

**PROPOSAL**

The following are examples of what a high-level representation could enable.
They are opportunities to evaluate, not guaranteed behaviors or performance
claims.

| Optimization | Information visible to the compiler | Possible lowering |
|---|---|---|
| Draw ordering and state minimization | A set of declarative draws with pass, layer, pipeline, and texture keys | Order compatible draws by a documented key, then emit pipeline or texture binds only when state changes. The ordering must preserve explicit ordering requirements and blending semantics. |
| Instancing or batching | Multiple draws with compatible pipeline, vertex data, texture state, and per-instance data | Combine draws into a batch or instanced draw, if both the data model and backend capabilities support it. Opaque per-instance bytes could be forwarded without defining transform or matrix semantics in the protocol. |
| Unused pass elimination | Pass outputs and all later reads, presentation, or other observable uses | **Out of scope for v1.** Consider only if explicit resource-use and side-effect rules are later adopted; never silently drop observable work such as a window clear or readback. |
| Transient resource reuse | Creation, use, and last-use information for temporary resources | **Out of scope.** Do not add transient texture aliasing or graph-like lifetime analysis. |

These optimizations have different design costs. Sorting may fit a flat,
sortable packet sequence. Instancing requires a way to identify compatible
draws and carry per-instance data. Dead-pass elimination would require enough
resource-use information to prove an output is unused, and remains out of
scope for v1. Transient aliasing is out of scope.

## Draw ordering policy

**IMPLEMENTED**

A single sort key is not enough to express all draw ordering semantics.
`HL_DRAW_PACKET` ordering follows these adopted constraints:

- Grouping and pass ordering are determined by `window_id` and `pass_order` as
  specified above, not by submission order or `pass_id`.
- The default within-pass behavior is stable submission order.
- Packets may opt into opaque or transparent sorting as specified by the
  core conformance profile. Other layers separate sortable runs.
- Draw elimination is not a sorting policy; duplicate-looking packets are
  retained unless the API defines them as semantically redundant.

Opaque and transparent sorting is an explicit caller assertion that the
resulting order is acceptable. Equal keys retain submission order. Additional
layer policies remain proposals. No policy claims a fixed performance
improvement from sorting.

## Proposed geometry-agnostic instancing

**PROPOSAL**

Instancing can preserve geometry and scene agnosticism: the protocol carries
opaque per-instance bytes and does not interpret them as transforms, matrices,
or other scene data. A possible API adds `instance_count` and
`first_instance` to `cmd_draw_t`, `cmd_draw_indexed_t`, and
`hl_draw_packet_t`; `gfx_vertex_attr_t` could add `step_rate` (`0` per-vertex,
`1` per-instance).

Automatic batching should be opt-in and limited to compatible packets that
become adjacent in compiled pass order, with identical `(pass_id, sort_layer,
pipeline_id, vbuf_id, ibuf_id, textures)` and no per-draw inline uniforms,
unless per-instance data is already provided through an explicit instanced
buffer. The compiler must not inspect or rewrite vertex or uniform bytes.
Before adopting this API, define how multiple vertex-buffer slots identify
per-vertex versus per-instance data: the current attribute description has no
buffer-slot field, and a per-attribute step rate alone may not identify which
bound buffer supplies each attribute. Define compatible ranges/counts and
preserve input order where batching cannot be proven equivalent.

## Direct backend execution consistency

**PROPOSAL**

If direct backend calls are introduced, only draw-phase bindings and draws may
bypass Tier 2 records: pipeline, vertex/index buffer, uniform and texture
bindings, and draw/draw-indexed, all inside an active pass. Resource creation,
destruction, uploads and window lifecycle remain explicit stream operations,
ordered before use, so resource lifetimes remain deterministic.

Both execution paths must use the same canonical preflight rules before
touching GPU state. Direct execution is legal only after required resource
operations have passed preflight and are ordered before the pass. On runtime
failure, both paths halt at the failing operation, retain earlier effects, and
report equivalent `gfx_execution_result_t` information, including source
offset and opcode. Maintaining source locations for directly compiled calls
must therefore be part of the compiled representation.

## Pass culling and resource aliasing

**DEFERRED / OUT OF SCOPE**

Dead-pass elimination is out of scope for v1. Without explicit resource-use
metadata, culling can discard observable effects, including clearing a window
with no draws or producing a texture consumed by readback. If reconsidered,
require explicit output/lifetime declarations rather than inferring a render
graph from incidental command order.

One possible future signal is `GFX_PASS_FLAG_EXTERNAL_OUTPUT`, set
automatically for swapchain outputs and explicitly for readback targets. An
offscreen pass whose outputs are neither externally observable nor consumed
by a surviving pass might then be removable, subject to declared side effects.
The earlier proposal called for “two explicit flags” but names only this one;
the second flag or condition is unspecified and must be resolved before this
approach can be implemented. This note does not adopt either a flag scheme or
pass culling.

Transient texture aliasing is explicitly out of scope. It would require
lifetime/liveness analysis plus backend-specific compatibility and
synchronization rules, contrary to the flat-command constraint.

## Cross-backend justification

**ADOPTED requirement; details below are unresolved**

Every opcode and field must have coherent semantics on both SDL3 GPU and
SDL + OpenGL before adoption. Similar-looking API calls do not by themselves
prove that a field maps 1:1:

- Instance counts and base-instance values have corresponding SDL GPU and
  OpenGL operations, but the OpenGL baseline/version or required extension
  must be specified. `step_rate` also needs an attribute-to-buffer-slot model
  and matching divisor semantics.
- Inline uniforms can be expressed with SDL GPU push-uniform calls and OpenGL
  uniform buffers, but these have different binding/storage behavior. A
  ring-buffered UBO is an implementation choice with allocation and lifetime
  costs, not a 1:1 mapping. Define common size, stage, slot, alignment and
  update semantics before considering the field justified.

## Implementation status and next contract

### IMPLEMENTED

- `gfx_backend_sdlgpu_execute` calls `gfx_validate_stream` before checking
  backend opcode support.
- The validator recognizes Tier 2 opcodes, reports complete records in the
  reserved Tier 1 range as `GFX_ERROR_UNSUPPORTED_OPCODE`, and returns
  `GFX_ERROR_UNKNOWN_OPCODE` for other unrecognized opcodes.
- Low-level structural validation and backend support preflight happen before
  record execution. Unsupported Tier 2 opcodes are reported with their byte
  offset and opcode.
- `gfx_tier1_compile` implements the stateful submission compiler; `apps/demo3`
  serializes commands into a byte buffer and compiles them. There is no SDL +
  OpenGL backend.

### ADOPTED boundary contract

- Opcode range `0x80–0xFF` is reserved for Tier 1 input.
- Tier 1 input is an out-of-order render-submission collection finalized by
  `HL_FRAME_SUBMIT_ALL`; it is not itself an executable command sequence.
- The compiler groups render submissions by pass and window, then emits
  complete ordered Tier 2 frames. It may reorder draws only under an explicit
  semantics-preserving pass sorting policy.
- Tier 1 opcodes are not valid low-level records and must not reach a Tier 2
  backend's execution loop.
- A Tier 2-only executor must reject a complete high-level record in that range with
  `GFX_ERROR_UNSUPPORTED_OPCODE`, source offset, and opcode.
- Rejection must occur after structural preflight and before any backend effect.
- `HL_PASS_DEFINE`, `HL_DRAW_PACKET`, and `HL_FRAME_SUBMIT_ALL` are the v1
  records. The API does not yet expose configurable sorting policies.

### CONTRACT GAP

- No instancing fields, pass output flags, or direct backend draw path exist.

### PROPOSALS NOT YET ADOPTED

- Deterministic layer-specific draw ordering beyond the adopted constraints.
- Instancing and batching.
- Direct backend draw-phase calls.

### DEFERRED / OUT OF SCOPE

- Dead-pass elimination and pass-flag inference.
- Transient texture aliasing and graph-like lifetime analysis.
