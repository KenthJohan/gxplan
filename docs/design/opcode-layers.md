# Opcode layers and compiler opportunities

- **Status:** Exploring
- **Scope:** High-level and low-level opcode relationship; compiler behavior

This note records a possible direction for the rendering command design. It is
not an API specification, and the examples below do not imply that the
corresponding opcodes, compiler, or optimizations exist today.

## Two opcode layers

The design may use two opcode ranges:

- **High-level opcodes (`0x80–0xFF`)** describe declarative rendering intent,
  such as draws and passes.
- **Low-level opcodes (`0x00–0x3F`, named with the `GFX_OP_LL_` prefix)**
  describe explicit RHI operations for a backend to execute.

Commands from both ranges should be mixable in one ordered command stream.
Mixing would let callers use high-level operations where useful and low-level
operations where they need explicit control. The ordering and effects of
interleaved commands must remain well-defined; the stream must not silently
reorder explicit low-level operations across high-level work.

The high-level compiler is expected to lower high-level commands either into
low-level opcodes or, where a backend can do so more directly, into backend
calls. This is a future design possibility, not a requirement that every
backend expose a second execution interface.

The low-level opcode layer is also intended to be replaceable by direct
compilation in the future. High-level commands should not depend on the exact
encoding or persistence of low-level records; a compiler could target a
backend-specific command path without changing the high-level API. The current
prototype has no high-level compiler and executes its low-level command records
through a backend dispatcher.

## Compiler optimization opportunities

The following are examples of what a high-level representation could enable.
They are opportunities to evaluate, not guaranteed behaviors or performance
claims.

| Optimization | Information visible to the compiler | Possible lowering |
|---|---|---|
| Draw ordering and state minimization | A set of declarative draws with pass, layer, pipeline, and texture keys | Order compatible draws by a documented key, then emit pipeline or texture binds only when state changes. The ordering must preserve explicit ordering requirements and blending semantics. |
| Instancing or batching | Multiple draws with compatible pipeline, vertex data, texture state, and per-instance data | Combine draws into a batch or instanced draw, if both the data model and backend capabilities support it. Opaque per-instance bytes could be forwarded without defining transform or matrix semantics in the protocol. |
| Unused pass elimination | Pass outputs and all later reads, presentation, or other observable uses | Omit work whose results provably cannot be observed. This requires explicit resource-use information and a defined treatment of side effects. |
| Transient resource reuse | Creation, use, and last-use information for temporary resources | Reuse backing storage for compatible resources whose lifetimes do not overlap, if resource lifetime and compatibility rules are made explicit. |

These optimizations have different design costs. Sorting may fit a flat,
sortable packet sequence. Instancing requires a way to identify compatible
draws and carry per-instance data. Dead-pass elimination requires enough
resource-use information to prove an output is unused. Transient aliasing
requires lifetime analysis and allocation policy.

## Open questions and constraints to revisit

- What is the exact mixed-stream dispatch and validation contract? In
  particular, how are unknown high-level opcodes handled by a Tier 2-only
  backend, and where does compilation occur?
- Which low-level operations may be replaced by direct backend calls, and how
  are ordering, errors, and resource lifetime kept consistent between paths?
- Which ordering guarantees do high-level draws provide? A sort key alone may
  not preserve all transparency or side-effect requirements.
- Should high-level draw data permit batching or instancing without defining
  geometry, transforms, or other scene concepts?
- What resource-use declarations would permit safe dead-pass elimination?
- Is transient texture aliasing in scope? It conflicts with the earlier
  constraint to avoid transient texture aliasers and may require graph-like
  dependency or lifetime analysis. Keep that constraint unless it is
  deliberately reconsidered.
- Any new low-level opcode or field must be justified for both intended
  backends, SDL3 GPU and SDL + OpenGL.

Until these questions are decided, keep the current Tier 2 prototype behavior
separate from these exploratory compiler ideas. Record accepted API decisions
explicitly rather than treating an example in this note as a commitment.
