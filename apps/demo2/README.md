# High-level graphics command sketch

This demo explores what authoring a frame with high-level pass and draw packets
could look like. Its opcode values and packet structs are **local proposals**,
not part of the `gfx` API or an adopted binary format.

From the repository root:

```sh
bake rebuild vendor/gfx
bake rebuild apps/demo2
bake run apps/demo2
```

The program records a shared vertex layout and two pipeline descriptions,
followed by a low-level frame boundary around one proposed pass, two logical
data definitions, and four draws. It prints the proposal records in submission
order; the raw `GFX_OP_LL_DATA` definitions are not printed separately:

```text
HL_CREATE_VERTEX_LAYOUT color = { stride, position: float2, color: float3 }
HL_PIPELINE_CREATE opaque      = { layout: color, shaders, opaque state }
HL_PIPELINE_CREATE transparent = { layout: color, shaders, alpha blend state }
FRAME_BEGIN
HL_PASS_DEFINE main = { target, clear }
HL_DATA_DEFINE red  = { layout: color, bytes: red_vertices }
HL_DRAW_PACKET      { data: red, pipeline: opaque, category: opaque }
HL_DATA_DEFINE blue = { layout: color, bytes: blue_vertices }
HL_DRAW_PACKET      { data: blue, pipeline: transparent, category: transparent, depth_key: 10 }
HL_DRAW_PACKET      { data: blue, pipeline: transparent, category: transparent, depth_key: 20 }
HL_DRAW_PACKET      { data: red, pipeline: opaque, category: ordered }
FRAME_END
```

The layout record carries the stride and an attribute-data ID. The attributes,
red vertices, and blue vertices are each defined by a `GFX_OP_LL_DATA` record;
the proposal records refer to those stream-local IDs instead of carrying
payload bytes inline. Pipeline and data records reference the layout ID, while
draws refer to data IDs rather than physical buffers or offsets. The
illustrative values describe red and blue triangles.

In this sketch, layout and pipeline definitions precede their uses in the
stream, data IDs are nonzero and unique within the stream, and data values are
immutable. The checked byte-buffer writer copies each raw payload into the
stream when recorded, so the caller's source bytes may be reused afterward.
The layout does not prescribe
GPU storage. A future compiler might pack both values into one buffer and
upload them together while preserving draw order, but that is not implemented.

### Proposed pipeline lowering

A future compiler would keep the layout metadata, look up each pipeline's
layout ID, and emit `GFX_OP_LL_PIPELINE_CREATE` with that layout's stride and
attributes alongside the pipeline's shader, window, and render state. It would
also check that each draw's data layout is compatible with its pipeline. Neither
lowering nor compatibility validation is implemented by this demo.

The window and shaders are illustrative handles assumed to exist before
pipeline creation; the demo does not create them. The pipeline records and
blend settings are illustrative too: the current SDL backend does not support
alpha blending. Layout and pipeline ownership across streams, destruction,
structural layout equivalence, and compiler error handling remain unresolved.

### Proposed draw categories

- **Ordered** (the zero/default category): preserve submission order. Use this
  for overlays or any draw whose ordering must not change.
- **Opaque**: the caller explicitly permits reordering within a compatible
  opaque group; the compiler could group by pipeline and other complete state.
  The caller must ensure reordering is safe, including depth ties and shader
  side effects.
- **Transparent**: the caller permits back-to-front ordering within a compatible
  transparent group. The caller supplies `depth_key`; in this sketch larger
  values mean farther away, and equal keys retain submission order. A scalar
  key cannot resolve intersecting geometry in general.

The conservative sketch only permits sorting within consecutive draws of the
same category in the same pass, never across another category, pass boundary,
or an observable operation. The data definitions above are declarations, not
GPU updates. These categories describe ordering intent, not pipeline blend or
depth settings; a real pipeline must still be compatible with the intended
draw. The two transparent examples deliberately appear near-first in the
recorded output; a future compiler could reverse them, but this demo does not.

No window, buffer, shader, or pipeline is actually created. There is no Tier 1
compiler, sorting, graphics backend, or rendering in this example.
The existing Tier 2 validator rejects the first high-level packet as
unsupported; the demo checks and prints that result. The stream includes raw
data definitions but remains a local proposal and must not be sent to a
backend.

The protocol sketch treats the data bytes as opaque and describes no meshes,
materials, cameras, or scene objects. The example preserves submission order
and does not implement these proposed ordering rules. See
[the opcode design note](../../docs/design/opcode-layers.md) for the existing
proposal and its unresolved questions.
