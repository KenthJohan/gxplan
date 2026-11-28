# Opcode layers and compiler opportunities

- **Status:** Mixed reference: implementation facts, adopted directions, and proposals
- **Scope:** High-level and low-level opcode relationship; compiler behavior

This note separates implementation reality from future design options. Statements
and sections are labeled so that readers do not interpret a proposal as an API
contract or implemented behavior.

## Status vocabulary

- **IMPLEMENTED**: verified in the current prototype and covered by tests.
- **ADOPTED**: an implementation-ready project direction, but not necessarily present in code.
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
  No packet opcodes or layouts have been adopted yet. These opcodes must be
  reported as unsupported by the Tier 2-only validator/executor until a Tier 1
  compiler exists.
- **Low-level range (`0x00–0x3F`, named with the `GFX_OP_LL_` prefix)**:
  implemented explicit RHI operations for a backend to execute.

**PROPOSAL**

Commands from both ranges may be mixed in one ordered **Tier 1 input** stream.
The compiler, not a Tier 2 backend, consumes that mixed input. A Tier 2-only
backend must reject high-level commands during preflight, before executing any
record, and report the unsupported opcode and its input offset.

Compilation should happen in an explicit frontend pass, tentatively
`gfx_compile_highlevel(in_stream, out_stream)`, never inside
`gfx_execute_stream`. The normal compiler output is a pure Tier 2 stream.
Tier 2 resource and window commands are preserved in order. Raw Tier 2
draw/pass blocks are optimization barriers: flush compiler state before them
and do not reorder high-level work across them. Frame boundaries and other
low-level commands also need well-defined ordering so compilation cannot move
operations across observable effects.

The low-level opcode layer should be replaceable by direct compilation in the
future. High-level commands should not depend on the exact encoding or
persistence of low-level records. A backend may eventually receive direct
draw-phase calls instead of a serialized Tier 2 stream, while preserving the
same ordering and error semantics. This requires a compiled representation or
execution interface that can express both output paths; the tentative
`gfx_compile_highlevel(in_stream, out_stream)` signature alone only describes
stream output.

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

## Proposed draw ordering

**PROPOSAL**

A single sort key is not enough to express all draw ordering semantics. For
`GFX_HL_DRAW_PACKET`, the proposed deterministic order is:

1. `pass_order`, ascending `uint16_t`, from `GFX_HL_PASS_DEFINE`.
2. `sort_layer`, with layer-specific ordering:
   - `GFX_LAYER_OPAQUE (0)`: ascending
     `(pipeline_id, vbuf_id, ibuf_id, tex_id[0])`, then `submit_index`.
   - `GFX_LAYER_TRANSPARENT (1)`: descending `depth_key` (back-to-front), then
     `submit_index`. The depth-key convention must define which values are
     farther from the viewer.
   - `GFX_LAYER_OVERLAY (2)`: ascending `submit_index`, with no reordering.
3. `submit_index`, a monotonically increasing `uint32_t` assigned as the
   compiler reads input, provides deterministic stability for equal keys.

This order is conditional on the API defining layer membership, depth-key
meaning, and ordering barriers. The opaque key only includes `tex_id[0]`; if
multiple texture bindings or other state affect compatibility, those must be
included in a complete deterministic key or batching/sorting must be limited
accordingly. Non-standard layer values also need a defined policy. Do not claim
a fixed performance improvement from sorting.

## Proposed geometry-agnostic instancing

**PROPOSAL**

Instancing can preserve geometry and scene agnosticism: the protocol carries
opaque per-instance bytes and does not interpret them as transforms, matrices,
or other scene data. A possible API adds `instance_count` and
`first_instance` to `cmd_draw_t`, `cmd_draw_indexed_t`, and
`hl_draw_packet_t`; `gfx_vertex_attr_t` could add `step_rate` (`0` per-vertex,
`1` per-instance).

Automatic batching should be opt-in and limited to compatible consecutive
packets with identical `(pass_id, sort_layer, pipeline_id, vbuf_id, ibuf_id,
textures)` and no per-draw inline uniforms, unless per-instance data is already
provided through an explicit instanced buffer. The compiler must not inspect
or rewrite vertex or uniform bytes. Before adopting this API, define how
multiple vertex-buffer slots identify per-vertex versus per-instance data:
the current attribute description has no buffer-slot field, and a per-attribute
step rate alone may not identify which bound buffer supplies each attribute.
Define compatible ranges/counts and preserve input order where batching cannot
be proven equivalent.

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

- `gfx_execute_stream` calls `gfx_validate_stream` before checking
  `backend->ops->supports`.
- The current validator recognizes Tier 2 opcodes and returns
  `GFX_ERROR_UNKNOWN_OPCODE` for unrecognized opcodes.
- Low-level structural validation and backend support preflight happen before
  record execution. Unsupported Tier 2 opcodes are reported with their byte
  offset and opcode.
- There is no high-level packet compiler or SDL + OpenGL backend in the
  prototype.

### ADOPTED boundary contract

- Opcode range `0x80–0xFF` is reserved for Tier 1 input.
- Tier 1 opcodes are not valid low-level records and must not reach a Tier 2
  backend's execution callback.
- Before the first implementation of `gfx_compile_highlevel`, a Tier 2-only
  executor must reject a complete high-level record in that range with
  `GFX_ERROR_UNSUPPORTED_OPCODE`, source offset, and opcode.
- Rejection must occur after structural preflight and before any backend effect.
- Exact high-level record layouts are not adopted merely by reserving this
  range.

### CONTRACT GAP

- The validator currently cannot distinguish reserved high-level opcodes from
  unknown opcodes. Implementing the adopted boundary requires a validator
  change and tests for high-level records, offsets, and no-execution behavior.
- No `gfx_compile_highlevel` implementation exists.
- No high-level packet definitions, instancing fields, pass output flags, or
  direct backend draw path exist.

### PROPOSALS NOT YET ADOPTED

- Mixed Tier 1 input compiling explicitly to pure Tier 2 output.
- Low-level draw/pass blocks forming compiler barriers while resource and window
  commands remain explicit and ordered.
- Deterministic layer-specific draw ordering.
- Instancing and batching.
- Direct backend draw-phase calls.

### DEFERRED / OUT OF SCOPE

- Dead-pass elimination and pass-flag inference.
- Transient texture aliasing and graph-like lifetime analysis.
