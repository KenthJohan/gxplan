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
a pass is permitted only by an explicit pass sorting policy whose semantics
preserve observable draw ordering. Without such a policy, the compiler
preserves packet submission order within that pass. Deduplicating draw packets
is not implied: repeated draws may be intentional. The compiler may eliminate
redundant state changes or batch compatible draws only when doing so preserves
the pass's declared ordering and rendering semantics.

This unordered contract applies to render submissions, not arbitrary resource
lifecycle operations. Resource creation, upload, and destruction remain
dependency-ordered operations and must precede their uses; they are not moved
across conflicting uses or lifetime boundaries. Data definitions must satisfy
the data-reference rules of the operations that consume them. A collection
that cannot be compiled without violating those dependencies is invalid.

V1 high-level passes target their declared window's swapchain, and pipelines
must target that window. The SDL backend checks these conditions and buffer
bounds at runtime. Tier 2 remains a fully ordered stream: the compiler is
responsible for translating the unordered Tier 1 collection into complete
window frames, passes, state changes, and draws.

The exact C layouts and sort-policy fields for these conceptual records must
be specified before implementation. Until then, these semantics define the
adopted design and do not claim that the current prototype accepts these
records.

**IMPLEMENTED legacy prototype**

The current Tier 1 implementation still accepts the older ordered
`HL_PASS_BEGIN` / `HL_DRAW` / `HL_PASS_END` stream. It validates sequential
frame/pass transitions and compiles records in input order; it does not accept
the collection records above, group by window, or reorder draws. This legacy
behavior is implementation status, not the adopted Tier 1 submission contract.

Low-level operations embedded in the current prototype are preserved in order.
Unknown Tier 1 records remain unsupported, and structural acceptance does not
imply that a backend supports every low-level command. The optional portable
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
input, output, source-map, and direct-indexed lookup-table storage. In the
current ordered prototype, compilation copies data definitions and passthrough
records. Input remains immutable during compilation; output and map remain
immutable through execution and error reporting. Compilation failure publishes
no output or map. Backend preflight precedes side effects, but runtime errors
are not transactional. The adopted unordered compiler maps every emitted record
to its originating input record; because compilation groups submissions,
source-map input offsets need not be monotonic. End-of-collection failures
have no originating record.

**IMPLEMENTED legacy behavior**

`gfx_tier1_compile` compiles the current ordered Tier 1 prototype to a pure
Tier 2 stream; `gfx_backend_sdlgpu_execute` remains Tier 2-only. Command
serialization does not validate the input rules; compilation validates them
before lowering. Output records carry a source map for
`gfx_backend_sdlgpu_execute_compiled`.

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

**ADOPTED constraint; policy details remain a proposal**

A single sort key is not enough to express all draw ordering semantics.
`HL_DRAW_PACKET` ordering follows these adopted constraints:

- Grouping and pass ordering are determined by `window_id` and `pass_order` as
  specified above, not by submission order or `pass_id`.
- The default within-pass behavior is stable submission order.
- A pass may opt into a sorting policy only when the policy explicitly defines
  which packets may be reordered and the ordering semantics for equal keys.
- Draw elimination is not a sorting policy; duplicate-looking packets are
  retained unless the API defines them as semantically redundant.

Layer-specific opaque, transparent, and overlay policies remain proposals until
the API defines layer membership, depth-key meaning, complete compatibility
keys, and ordering barriers. Any policy must include every state value that
affects draw compatibility or restrict sorting/batching where it cannot prove
equivalence. Submission indices provide stable tie-breaking when a policy
reorders packets. No policy claims a fixed performance improvement from
sorting.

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
- `gfx_tier1_compile` implements the legacy ordered prototype; `apps/demo3`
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
- `HL_PASS_DEFINE`, `HL_DRAW_PACKET`, and `HL_FRAME_SUBMIT_ALL` are the adopted
  conceptual v1 records. Their layouts and sorting-policy fields must be
  specified before implementing the Tier 1 API.

### CONTRACT GAP

- The current ordered prototype does not implement the adopted submission
  collection, pass IDs, window grouping, or finalization behavior.
- No instancing fields, pass output flags, or direct backend draw path exist.

### PROPOSALS NOT YET ADOPTED

- Deterministic layer-specific draw ordering beyond the adopted constraints.
- Instancing and batching.
- Direct backend draw-phase calls.

### DEFERRED / OUT OF SCOPE

- Dead-pass elimination and pass-flag inference.
- Transient texture aliasing and graph-like lifetime analysis.
