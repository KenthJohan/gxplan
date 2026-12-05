# gfx Core Conformance Specification

- **Status:** Normative core for the current v1 implementation
- **Scope:** Portable Tier 1 and Tier 2 command semantics, validation, lowering, execution, memory, and backend conformance
- **Companion:** [`opcode-layers.md`](./opcode-layers.md) contains implementation status and deferred design proposals

## 1. Specification rules

The keywords **MUST**, **MUST NOT**, **REQUIRED**, **SHOULD**, **SHOULD NOT**, **MAY**, and **OPTIONAL** are to be interpreted as requirements on conforming implementations.

This document is the source of truth for gfx's portable core behavior. C header comments, implementation code, backends, and tests MUST agree with this specification.

Implementation-specific capabilities, limits, resource behavior, and GPU completion guarantees MUST be documented separately from this core specification.

## 2. Conformance profiles

A gfx implementation MUST identify at least one of these profiles:

- **Tier 2 conformance**: validates and executes Tier 2 streams.
- **Tier 1 conformance**: implements Tier 1 recording, validation, lowering, compiled-stream execution, and source mapping.
- **Backend conformance**: implements the execution contract for a supported subset of Tier 2 opcodes.

Tier 1 conformance includes Tier 2 conformance for the generated Tier 2 stream.

An implementation MUST NOT claim support for an opcode unless it satisfies the structural, ordering, resource, and runtime rules in this specification and in any applicable backend profile.

## 3. Terms

- **Record**: a fixed-size command or data descriptor with a four-byte-aligned size.
- **Stream**: zero or more in-process command records with no unrecorded gaps.
- **Tier 2**: executable low-level command stream.
- **Tier 1**: validated high-level input that lowers into a Tier 2 stream.
- **Frame**: a complete submission interval for one window.
- **Pass**: a complete interval between pass begin and pass end.
- **Handle**: a caller-assigned numeric resource identifier. Zero MUST be reserved and MUST NOT identify a resource.
- **External storage**: caller-owned memory referenced by a stream or descriptor.
- **Compiled stream**: an immutable Tier 2 view produced from Tier 1 input.

## 4. Memory and caller ownership

A gfx stream implementation MUST use caller-owned storage for recording unless explicitly stated otherwise. Data descriptors MAY contain process-local pointers to borrowed payloads; such streams are not portable serialized data.

While an API call is using external input, output, payload, or compiled-stream storage, the caller MUST NOT mutate or overlap storage in conflict with the call's contract.

A conformance implementation SHOULD detect overlap and invalid capacity, but MUST NOT depend on unspecified behavior when overlap rules are violated.

Each raw byte-buffer append is atomic. A record assembled from multiple appends
is not atomic: callers MUST check each result and discard the recording after
any failure, since an incomplete prefix can itself be valid. Callers initialize
record headers, exact sizes, data bytes, and padding. Setting the buffer offset
to zero logically discards its previous records.

Validation and execution take a caller-supplied non-overlapping scratch table,
indexed directly by data ID; compilation allocates its own table. Each entry holds a pointer, an
exact byte length, and a defined marker. ID zero is reserved; a nonzero ID
MUST be less than the table capacity. A zero-capacity table is valid for a
stream with no definitions or references. Validation clears the table, fills
it in a single forward pass, and rejects duplicate or out-of-range definitions
and undefined or forward references. Scratch is not a persistent data store.
The stream and table MUST remain unchanged while the operation uses them;
table entries MUST NOT be used after the operation returns or fails. Payload
memory referenced by a data descriptor MUST remain valid and immutable through
the operation that consumes it, including compiled execution. Payload storage
MUST be disjoint from the command stream, data table, compiler workspace, and
compiled output storage.

Data definitions are fixed-size inert descriptors and MAY occur anywhere,
including in passes. Each definition's flags MUST be zero; a nonzero length
requires a non-NULL payload pointer. Consumers reference whole data records,
which MAY be reused in the same stream. A data definition precedes every use.
Validation of the completed stream MUST precede compilation or execution;
successful preflight's table is reused during execution.

All data-bearing consumer fields require a nonzero data ID, even when the data
is empty. `LL_WINDOW_CREATE` references UTF-8 title bytes; `LL_BUFFER_UPLOAD`,
`LL_TEXTURE_UPLOAD`, and `LL_BIND_UNIFORM` reference their input bytes;
`LL_SHADER_CREATE` references separate shader code and entry-point records;
`LL_PIPELINE_CREATE` references vertex-attribute bytes whose length MUST equal
`attr_count * sizeof(gfx_vertex_attr_t)`. Window title, shader entry-point, and
uniform data lengths MUST fit in 16 bits. Backend-specific checks such as a
nonempty shader entry point and valid buffer upload size still apply.

ID zero, duplicate IDs, and missing or forward references fail with
`GFX_ERROR_INVALID_HANDLE`. An ID greater than or equal to scratch capacity
fails with `GFX_ERROR_CAPACITY_EXCEEDED`. A NULL table with nonzero capacity
fails with `GFX_ERROR_INVALID_ARGUMENT`. These errors report the current
record's offset and opcode, except invalid table arguments, which report offset
zero and `UINT16_MAX`.

Compilation MUST reset the supplied output before use and MUST publish output
and compiler-owned submission metadata only on success. On failure the output
MUST be logically empty, except when unusable or overlapping storage is rejected
before modification. The compiler allocates temporary workspace and a separate
source map and descriptor for each pending output. The caller MUST keep each
output and borrowed payload immutable until that submission is executed or
discarded; its source map remains valid only until retirement or discard.

A backend-owned diagnostic message MUST remain valid until the next operation on that backend, unless an implementation defines a longer lifetime.

## 5. Handles and resources

A handle MUST NOT be interpreted as a pointer or native GPU object by portable caller code.

Zero MUST NOT identify a resource. A backend MUST reject zero and out-of-range handles as `GFX_ERROR_INVALID_HANDLE` when the resource is required.

Windows, textures, buffers, shaders, and pipelines MAY use independent numeric namespaces. The backend MUST document its namespaces. A command resolves each handle in the namespace for the resource type required by that field. If different namespaces contain the same numeric value, the value identifies the resource in the namespace selected by the command; it does not carry its originating type.

A handle MUST refer to a resource existing in the backend before the command that uses it executes.

Creating a resource with a handle occupied in its namespace MUST fail with `GFX_ERROR_INVALID_HANDLE`.

Destroying a non-existing resource or invalid handle MUST fail with `GFX_ERROR_INVALID_HANDLE`.

After successful destruction, the handle MUST be considered invalid in that namespace until the value is used to create another resource there. The caller MAY reuse that value after destruction. A saved value from the old resource is indistinguishable from the new resource's handle and resolves to the new resource; the caller MUST NOT use stale references.

Backends MUST reject a handle that is absent from the namespace required by a command, but cannot detect a wrong-type or stale reference when its numeric value currently identifies a resource in that namespace. Callers are responsible for retaining the resource type and lifetime associated with each handle.

Resource existence and compatibility MUST NOT be checked by structural stream validation. They are runtime preflight or execution checks.

## 6. Record encoding

The current in-process format is a C record protocol. It is NOT a stable binary or wire format.

Every record MUST start with `gfx_cmd_header_t`:

| Field | Type | Meaning |
|---|---|---|
| `opcode` | `uint16_t` | Command opcode |
| `flags` | `uint16_t` | Opcode-specific flags |
| `byte_size` | `uint32_t` | Total record size, including fixed payload and padding |

Each record's byte offset relative to the beginning of the stream and its total size MUST be multiples of four. The stream's base address and record addresses MAY be unaligned; implementations MUST NOT require aligned record pointers.

For every command and data descriptor, `byte_size` MUST equal its fixed layout
size, which is four-byte aligned. Payload bytes are external to command records
and are referenced by data descriptors. A data descriptor is a process-local
view, not portable serialized data.

For C-authored streams, `gfx_cmd_push` appends fixed commands and `cmd_data_t`
descriptors. Data descriptors borrow their payload pointers without copying
payload bytes. Both append atomically and leave opcode-specific and stream
lifecycle validation to the validators.

A record with an unrecognized opcode MUST fail structural validation with `GFX_ERROR_UNKNOWN_OPCODE` in Tier 2 validation.

Tier 2 validation MUST reject the Tier 1 reserved range `0x80–0xFF` with `GFX_ERROR_UNSUPPORTED_OPCODE`; Tier 1 validation and lowering MUST recognize only the Tier 1 opcodes in their core or adopted profile.

A record MUST contain enough bytes for its complete fixed and variable layout before transition-state or backend checks are performed.

## 7. Tier 2 stream lifecycle

### 7.1 Lifecycle states

Every valid Tier 2 stream has one of these states:

- `OUTSIDE_FRAME`: no frame or pass is active.
- `IN_FRAME`: a frame is active and no pass is active.
- `IN_PASS`: a frame and pass are active.

The initial state MUST be `OUTSIDE_FRAME`.

### 7.2 Frame rules

1. `LL_FRAME_BEGIN` MUST be in `OUTSIDE_FRAME`.
2. `LL_FRAME_BEGIN` MUST record the command's window handle as the active frame window.
3. `LL_FRAME_END` MUST be in `IN_FRAME`.
4. `LL_FRAME_END` MUST refer to the same window handle as the corresponding frame begin.
5. A stream ending in `IN_FRAME` MUST fail with `GFX_ERROR_INCOMPLETE_FRAME`.
6. A stream ending in `IN_PASS` MUST fail with `GFX_ERROR_INCOMPLETE_PASS`.

### 7.3 Pass rules

1. `LL_PASS_BEGIN` MUST be in `IN_FRAME`.
2. `LL_PASS_END` MUST be in `IN_PASS`.
3. State and draw commands MUST execute only while `IN_PASS`.
4. Window and resource commands MUST NOT execute while `IN_PASS`.
5. `LL_NOP` and `LL_DATA` MUST NOT change frame or pass state.

State and draw commands include viewport, scissor, pipeline binding, buffer binding, uniform/texture binding, and non-indexed/indexed draw commands.

Window and resource commands include window, buffer, texture, shader, and pipeline operations. Tier 2 structural validation permits them both outside a frame and between passes within a frame; a backend MAY impose additional runtime restrictions. Frame commands obey the separate frame rules above.

### 7.4 Submission order

Records inside a frame or pass MUST execute in stream order.

A pass's observable color, depth, and stencil work MUST remain in that pass's submission order. Backends MUST NOT reorder work across a pass boundary or frame boundary.

Tier 1 lowering MUST preserve low-level record order except where one Tier 1 record has a defined multi-record lowering in this specification or an adopted Tier 1 extension.

## 8. Tier 2 structural validation

`gfx_validate_stream` MUST validate a stream from outside-frame state and MUST NOT inspect backend resource existence or backend capability state.

Structural validation MUST perform these checks in order:

1. Stream pointer and size validity.
2. Record header completeness.
3. Record size and alignment.
4. Record completeness.
5. Known opcode and fixed layout.
6. Data record layout and data ID definitions and references.
7. Frame/pass ordering.
8. Complete final lifecycle state.

The returned result MUST identify:

- `offset`: the failing record offset or one past the stream for end-state failures;
- `opcode`: the failing or relevant opcode, or `UINT16_MAX` when no complete record opcode exists.

An empty stream MUST be structurally valid.

A stream with a NULL buffer and nonzero size MUST fail with `GFX_ERROR_NULL_STREAM` at offset zero.

The core structural error precedence MUST follow record position. Earlier errors MUST be reported before later records are considered. Size and layout checks MUST precede lifecycle transitions.

## 9. Tier 2 execution

Before a backend executes any record, its stream execution function MUST:

1. Validate the complete stream structurally.
2. Preflight every complete record against backend support.
3. Run the stream only if every support check succeeds.

This is a preflight guarantee, not a transaction guarantee. Backend runtime failures MUST stop execution at the failing record; earlier successful effects remain observable.

For each supported record, the backend MUST receive:

- exactly the record starting at the record offset;
- the complete padded record size; and
- the stream-record order.

A backend MUST execute or reject the record before the next record can execute.

The first runtime backend failure MUST be reported against the failing record offset and opcode.

A successful stream execution MUST include successful completion of any stream-end submission flush.

A successful stream-end flush MUST NOT by itself guarantee GPU hardware completion. GPU completion semantics MUST be declared by the backend.

A backend MAY successfully skip a frame when no presentation drawable is available. It MUST still perform the applicable resource, value, and ordering checks for that frame. A successfully ended skipped frame increments `skipped_frames`; its pass clears and draws need not produce presentation effects. A frame that fails before successful frame end MUST NOT be counted as successfully skipped.

An end-stream failure MUST report:

- offset equal to the stream size; and
- opcode equal to `UINT16_MAX`.

## 10. Backend contract

Every backend MUST provide stream execution and resource cleanup, and MUST
check opcode support without changing backend state.

Before any record executes, the implementation MUST check support for every record in the stream.

Support preflight MUST reject a known record the backend cannot execute. It MUST NOT silently reinterpret or omit the record.

Stream storage MUST remain valid and unchanged for the duration of execution.

A runtime failure MUST return a gfx result code and MAY provide a backend-owned message.

Backend resource validation MUST detect:

- invalid or destroyed handles;
- duplicate resource handles;
- handles absent from the namespace required by the command;
- incompatible resource usage;
- invalid ranges or bounds;
- unsupported enum values; and
- backend-specific capability constraints.

The generic execution engine MUST NOT add or remove records and MUST NOT know SDL or native resource APIs.

## 11. Tier 1 core profile

The Tier 1 core profile is a frame-scoped collection:

- `GFX_OP_HL_PASS_DEFINE` declares a nonzero pass ID, window and color target,
  a pass order unique within that window, and four finite clear components.
  Pass IDs MUST be unique in the collection.
- `GFX_OP_HL_DRAW_PACKET` references a defined nonzero pass ID and pipeline
  and exactly one of a persistent vertex-buffer handle or a previously
  defined transient vertex data ID. Its vertex range and shader-visible
  vertex indices are local to the selected source.
  Vertex count MUST be positive, and first vertex and vertex count MUST be at
  most `INT32_MAX`. The transient range MUST fit the exact data length using
  the stride of the active pipeline. Persistent packets do not carry a stride.
- `GFX_OP_HL_FRAME_SUBMIT_ALL` terminates the collection exactly once.
  Nothing may follow it.

All three records MUST have zero flags. Draw packets and pass definitions MAY
be interleaved, and packets MAY precede their pass definition. A missing pass,
duplicate pass ID, or duplicate order within a window MUST be rejected.
These failures report `GFX_ERROR_INVALID_HANDLE` at the offending draw or
later conflicting pass definition. A missing submit-all reports
`GFX_ERROR_INVALID_ORDER` at the end of input with opcode `UINT16_MAX`;
a record following submit-all reports an error at that record.

An ordered prefix MAY contain `LL_NOP`, `LL_DATA`, window lifecycle and
resource lifecycle commands. Data definitions MAY additionally appear among
high-level records, and MUST precede their uses. All other prefix records MUST
precede the first high-level pass or draw. Raw low-level frames,
passes, bindings and draws are not valid Tier 1 prefix records. A terminated
collection with no passes is valid.

Each pass MUST target its window's presentation color target and clear and
store it. Empty passes remain observable; section 9 applies to skipped frames.
Structural acceptance does not imply backend resource compatibility or opcode
support. Unknown Tier 1 opcodes remain unsupported.

## 12. Tier 1 lowering

Tier 1 compilation MUST make no backend calls. Managed compilation is
stateful: it stages pipeline registry changes and scratch high-water growth,
publishing those changes only after the complete Tier 2 stream and source map
have been produced and validated.

The ordered prefix is copied unchanged and interleaved data descriptors are
copied before generated frames. For transient draws the managed session reserves one unused nonzero buffer
handle across submissions. The first transient submission creates the buffer;
later submissions reuse it, and growth emits an ordered destroy/create before
frame execution at the four-byte-aligned high-water capacity. Each source blob
gets one packed destination region in input draw order, even when multiple
draws reference the same data ID. The backend gathers the borrowed spans into
mapped upload storage, adding up to three zero padding bytes where required for
GPU upload alignment. The compiled command stream contains no copy of payload
bytes. Input commands MUST NOT create, destroy, upload to, or bind the reserved
buffer. Bind offsets identify packed blobs; `first_vertex` remains local to
each blob and MUST NOT be divided by stride. Managed transient bindings may
specify zero expected stride because the compiler validates against the
authoritative pipeline registry.

Raw `LL_PIPELINE_CREATE` and `LL_DATA` records have layout identity zero.
`HL_TYPED_PIPELINE_CREATE` and `HL_TYPED_DATA` carry optional caller-defined
layout IDs and lower to ordinary Tier 2 create/data records. IDs are opaque
equality tokens and are compared only when both sides are nonzero. Typed and
raw data definitions share one stream-local data-ID namespace and forward-
reference rules. Layout IDs MUST NOT appear in Tier 2 records or backend state.

Pipeline create and destroy records are processed in input order against a
staged registry. Handles MUST be in range, create MUST target an inactive
entry, destroy MUST target an active entry, and every draw MUST use an active
pipeline. Destroy/recreate in one stream is valid. For transient draws,
`(first_vertex + vertex_count) * pipeline.vertex_stride` MUST fit in the
exact data length using checked 64-bit arithmetic; the pipeline stride MUST be
nonzero and valid. Compilation failures MUST leave the committed registry,
scratch capacity, sequence, and pending-submission count unchanged.

Each managed compiler is paired with exactly one initially empty backend.
Successful compiles receive a session identity, epoch, and monotonically
increasing sequence outside the Tier 2 bytes. Managed execution accepts each
descriptor once, in FIFO order, and retires it only after successful execution
(including a successfully skipped frame). Replay, cancellation, drop detected
by sequence mismatch, or execution/preflight failure invalidates the session.
Invalidation discards pending compiler-owned submission metadata; after an
invalidation the compiler can be destroyed. A standalone compiler may discard
its pending metadata on destruction.
Closing with pending submissions is an error. Recovery requires recreating
both compiler and backend from an empty state; optimistic registry state MUST
NOT be represented as backend state after failure. Direct unmanaged Tier 2
execution remains available on independent backends.

The compiler emits windows in
ascending window ID order, one complete frame per window, and passes within
each window in ascending pass order. Each defined pass emits `LL_PASS_BEGIN`
with its target and clear color, `GFX_CLEAR_COLOR`, and zero depth fields,
followed by its draws and `LL_PASS_END`. Each draw emits the required
`LL_BIND_PIPELINE` and `LL_BIND_VBUFFER` state changes and an `LL_DRAW` with
its input vertex range. The default ordered layer retains submission order.
Explicit opaque or transparent layers allow stable sorting only within
contiguous same-layer runs of a pass, bounded by other layers: opaque by
ascending pipeline and transparent by descending finite depth. Classification
is a caller assertion that reordering is valid. Duplicate draws are not
removed or merged. Submit-all emits no record.

Tier 2 records emitted from high-level records MUST have zero flags. The output stream MUST be a complete valid Tier 2 stream.

Lowering MUST preserve source identity for every emitted record. The source map MUST contain:

- output byte offset;
- originating Tier 1 byte offset; and
- originating Tier 1 opcode.

One Tier 1 record MAY map to multiple Tier 2 records. Generated scratch
create, packed data, upload, and destroy records map to the earliest input
transient draw. Generated frame records
map to the earliest input pass definition for that window, pass begin/end to
their pass definition, draw-related records to their draw packet, and copied
prefix records to themselves. Mapped input offsets need not be monotonic.

After lowering, the implementation MUST structurally validate the output Tier 2 stream.

If lowering or final Tier 2 validation fails after storage arguments have been
accepted:

- no output stream MUST remain logically published;
- no descriptor or source map MUST be published for the failed submission.

Invalid overlapping or otherwise unusable storage ranges MAY be rejected
before modifying output storage.

## 13. Compiled Tier 1 execution

Before executing a compiled Tier 1 stream, gfx MUST validate:

- the compiled descriptor;
- compiled Tier 2 structure;
- source-map shape and input bounds;
- map entries against output record offsets; and
- compiled seal or mutation state.

A descriptor mutation MUST fail with `GFX_ERROR_INVALID_ARGUMENT` and MUST NOT call backend execution.

When runtime execution fails at a Tier 2 offset present in the source map, the returned result MUST identify:

- the mapped Tier 1 input offset; and
- the mapped Tier 1 input opcode.

When no source mapping exists, such as an end-stream failure, Tier 1 origin fields MUST be `UINT32_MAX` and `UINT16_MAX`, respectively.

The accidental-mutation seal is integrity support for descriptor use. It is NOT authentication or cryptographic signing.

## 14. Result codes and diagnostic precedence

The implementation MUST return exactly one primary `gfx_result_t` for an operation.

Argument and structural validation errors detected before preflight MUST take precedence over backend support and execution. Runtime argument and resource errors cannot take precedence over support preflight.

The core precedence for backend stream execution is:

1. invalid backend argument;
2. structural stream validation;
3. backend support preflight;
4. record execution;
5. end-stream flush.

Backend support MUST be checked for the whole stream before any record executes.

If preflight finds an unsupported record, it MUST report the first such record and MUST NOT execute any records, even if an earlier record would have failed at runtime. Once preflight succeeds, the first runtime failure at record `N` MUST report record `N`; later records MUST NOT execute.

The result offset and opcode MUST describe the operation or validation failure, except as required for end-stream and end-of-input errors.

## 15. Threading and reentrancy

Unless documented by a backend or application, concurrent use of the same output buffer or backend MUST be treated as undefined.

An API call's external stream and destination storage MUST remain caller-owned for the duration of that call. Input storage MUST remain immutable; destination storage MAY be modified by the operation as specified by its API contract, but MUST NOT be modified concurrently by the caller.

Reentrant backend operations are undefined unless the backend explicitly defines reentrancy.

## 16. Backend capability declarations

A backend MUST make its supported command subset observable through preflight.

A backend MAY support only a subset of portable Tier 2 commands.

Unsupported known opcodes MUST report `GFX_ERROR_UNSUPPORTED_OPCODE` during preflight.

Unsupported enum values or resource combinations MUST report `GFX_ERROR_UNSUPPORTED_VALUE` or `GFX_ERROR_INVALID_HANDLE` according to the applicable capability and resource rule.

Backend capabilities MUST NOT alter structural validation. A backend-specific rejection MUST NOT be reported as an unknown or malformed record when the record is structurally valid.

### 16.1 Portable rendering baseline v1

The **portable rendering baseline v1** is an optional profile in addition to the profiles in section 2. A backend MAY implement the general backend contract without implementing this profile. A backend claiming the baseline MUST document the supported device and window-system configurations and satisfy all of this section on those configurations. A claim requires the rendering-result evidence described below; opcode support or successful submission alone is not sufficient.

The profile applies to configurations capable of creating a device that accepts Vulkan-targeted SPIR-V 1.0, a presentation window, and an available drawable. It does not require SPIR-V translation or support on other platforms. Device creation, window-system errors, device loss, and allocation failures remain possible and MUST be reported as failures, not treated as conformance passes. A skipped drawable is subject to section 9 and does not provide rendering-result evidence.

The required Tier 2 commands are `LL_NOP`, `LL_DATA`, `LL_WINDOW_CREATE`, `LL_WINDOW_DESTROY`, `LL_FRAME_BEGIN`, `LL_FRAME_END`, `LL_BUFFER_CREATE`, `LL_BUFFER_UPLOAD`, `LL_BUFFER_DESTROY`, `LL_SHADER_CREATE`, `LL_SHADER_DESTROY`, `LL_PIPELINE_CREATE`, `LL_PIPELINE_DESTROY`, `LL_PASS_BEGIN`, `LL_PASS_END`, `LL_BIND_PIPELINE`, `LL_BIND_VBUFFER`, and `LL_DRAW`. All required command flags are zero. The backend MUST also execute streams generated by the section 12 Tier 1 lowering for these operations. Opcode preflight alone does not advertise individual formats, limits, or this profile.

The following minimums are required simultaneously; backends MAY support more. A value beyond a minimum is not necessarily invalid.

| Area | Baseline requirement |
|---|---|
| Window | One window and its presentation texture, with width and height 64 logical units, `GFX_PRESENT_VSYNC`, no window flags, and a non-NUL UTF-8 title. The actual drawable size is determined by the window system. |
| Resources | One vertex buffer, one vertex shader, one fragment shader, and one compatible pipeline, with caller-assigned nonzero handles. |
| Buffer | Vertex-only usage; sizes 60 through 4096 bytes in multiples of four; nonempty uploads with four-byte-aligned offsets and sizes within the buffer. Newly created contents are unspecified until uploaded. |
| Shaders | SPIR-V 1.0 modules valid for the Vulkan 1.0 environment, with entry point `main`, vertex and fragment stages respectively, and no bound shader resources. The baseline requires the supplied [vertex](../../vendor/gfx/tests/shaders/triangle.vert) and [fragment](../../vendor/gfx/tests/shaders/triangle.frag) conformance shaders; other shader programs are outside the minimum guarantee. |
| Pipeline | Triangle list, no culling, no depth test or writes, opaque output, single sample, and one per-vertex input buffer at slot zero. The stride is 20 bytes, with `FLOAT2` at location 0 offset 0 and `FLOAT3` at location 1 offset 8. |
| Pass | The active frame window's presentation texture as the only color attachment; no depth attachment; color clear and store; finite clear components in `[0, 1]`. |
| Draw | Bind the baseline pipeline and vertex buffer at slot and byte offset zero; non-indexed draws of complete triangles whose nonzero vertex counts and first vertices select vertices wholly within the buffer. |

Window and resource operations occur outside frames for baseline streams. After the last use, destroy the pipeline before its window, and destroy the remaining resources. Uploads that precede a draw in stream order MUST be visible to that draw, including across successful stream submissions. Destruction does not imply a public GPU-completion guarantee.

For baseline vertex shaders, normalized device coordinates have X and Y in `[-1, 1]`, with negative Y at the bottom and positive Y at the top; Z is in `[0, 1]`, with zero at the near plane. The framebuffer origin is top-left, and framebuffer Y increases downward. At the beginning of each pass, the viewport and scissor cover the acquired drawable; bindings do not carry over from a previous pass. Float vertex attributes are read as their corresponding 32-bit floating-point components. Draws in a pass are ordered as submitted. An empty non-skipped pass still clears and stores.

The presentation attachment uses an SDR sRGB-encoded output with four eight-bit normalized components, stored as RGBA or BGRA. Baseline clear and shader output RGB values are interpreted as sRGB-encoded numeric values; no linear-to-sRGB transfer is implied by the attachment. Values are clamped to `[0, 1]` and converted to normalized eight-bit output. The display compositor and physical display may apply further color management; physical screen appearance and presentation timing are not specified.

The baseline image oracle compares decoded RGB channels in the attachment's encoded numeric space, allowing an absolute error of two eight-bit code values per channel, and samples pixels at least two pixels from primitive edges. Presentation capture MUST document and account for channel order and any known compositor conversion. Captures affected by unknown color conversion, occlusion, scaling, or an unavailable drawable are not valid evidence. Alpha composition by the window system is not part of this oracle.

Baseline conformance evidence MUST include positive and boundary tests for the table above, rejection of invalid handle and out-of-bounds inputs, and actual output tests for an empty clear, a triangle, and overlapping opaque triangles in both orders. Output tests MUST include control cases that change the clear color or draw order and demonstrate a corresponding pixel change. An unavailable capture MUST be reported as not run, not as a pass. Call-count tests are supplementary evidence only.

The current baseline test mapping is:

| Requirement | Evidence |
|---|---|
| Stream structure, ordering, lowering, and preflight | `GfxValidator` and `GfxTier1` suites in section 19. |
| Required opcodes, 60- and 4096-byte buffers, end-of-buffer upload, Tier 1 draws, bounds rejection, and pass binding reset | `GfxGpu.test_baseline`. |
| Invalid and duplicate handles, skipped frames, and backend failure locations | `GfxGpu.test_invalid_draw_and_duplicate_handle`, `test_handle_boundaries`, `test_acquire_outcomes`, and `test_frame_failure`. |
| Presentation clear, encoded intermediate color, uploaded vertex data, orientation, and draw ordering | `GfxGpu.test_baseline_image` run via [`capture_baseline_x11.py`](../../vendor/gfx/tests/capture_baseline_x11.py). |

The X11 image fixture draws two identical triangles using the supplied shaders and a 64 by 64 drawable. Their vertices are `(-0.8, -0.8)`, `(0.8, -0.8)`, and `(0, 0.8)`, with all vertices red for the first triangle and blue for the second. It captures the actual presented window on an isolated Xvfb display. The harness checks RGB at `(32,32)`, `(4,4)`, `(14,48)`, and `(14,16)` in top-left framebuffer coordinates. It checks green and white empty-pass clears, an encoded `(0.25, 0.5, 0.75)` clear, and both triangle submission orders with persistent and transient vertices, with the two-code-value tolerance above.

The ordinary test runner does not capture presentation and reports `test_baseline_image` as not run. On Linux, after building the tests, run the image harness with Python 3, Xvfb, and `xwd` available:

```sh
python3 vendor/gfx/tests/capture_baseline_x11.py \
  "$PWD/vendor/gfx/tests/.bake/x64-Linux-debug/gfx_tests"
```

The selected SDL Vulkan driver must support presentation on Xvfb. A driver or capture failure is reported as a failure, not converted into a pass. Passing this harness supplies evidence only for the tested backend, device, and X11 environment; it does not establish conformance on other configurations.

## 17. Non-goals of the core specification

The core specification intentionally does not define:

- public binary or wire compatibility;
- GPU device selection policy;
- GPU-completion or fence guarantees;
- shader language reflection or portability;
- render graph or frame graph behavior;
- automatic barrier insertion;
- resource aliasing or general-purpose transient allocation;
- draw sorting beyond the explicit Tier 1 layer policies;
- batching or instancing;
- scene, mesh, material, camera, or transform semantics;
- multithreading or parallel command generation;
- ray tracing, compute, indirect drawing, queries, or readback;
- pipeline caches or pipeline prewarming;
- authentication or secrecy for compiled streams.

These features require separate adopted specifications, capability declarations, and conformance tests.

## 18. Conformance test requirements

A conforming implementation MUST provide automated tests for at least:

- empty, valid, and truncated streams;
- all record alignment and padding boundaries;
- every core opcode layout;
- fixed and variable payload mismatches;
- unknown and Tier 1 reserved opcodes;
- frame begin/end mismatch and incomplete lifecycle states;
- pass begin/end mismatch and pass nesting;
- resource and state commands in invalid lifecycle positions;
- failed record append atomicity and explicit error propagation;
- capacity overflow and reset behavior;
- complete backend support preflight;
- first runtime failure and end-stream failure locations;
- invalid, duplicate, destroyed, reused, and namespace-resolved handles, including equal numeric values in different namespaces where supported;
- Tier 1 validation and lowering;
- mixed pass validation;
- Tier 1 lowering capacity failures;
- source-map correctness;
- mutation detection for compiled streams.

A test MUST assert primary result code, byte offset, opcode, lifecycle state, and observable backend effects where applicable.

## 19. Test mapping

The following suites provide the current executable conformance evidence:

- [`GfxValidator.c`](../../vendor/gfx/tests/src/GfxValidator.c): structural validation, preflight, execution, and failure locations.
- [`GfxTier1.c`](../../vendor/gfx/tests/src/GfxTier1.c): fragmented submissions,
  grouping, prefix validation, capacity, and source mapping.
- [`GfxGpu.c`](../../vendor/gfx/tests/src/GfxGpu.c): SDL GPU resource, frame, upload, handle, and backend behavior.

Implementation changes affecting a normative requirement MUST update the specification and the corresponding conformance test in the same change.
