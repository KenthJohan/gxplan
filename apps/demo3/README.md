# V1 Tier 1 compiler demo

This CPU-only demo uses the narrow v1 `gfx` contract described in
[the opcode design note](../../docs/design/opcode-layers.md).

The demo records a mixed input stream containing a low-level frame boundary,
one high-level color pass, and two ordered non-indexed draws. It then
lowers the pass to `GFX_OP_LL_PASS_BEGIN` / `GFX_OP_LL_PASS_END`; each draw
becomes a pipeline bind, vertex-buffer bind in slot zero, and non-indexed draw.
The low-level frame boundaries pass through unchanged. The resulting stream is
validated by the existing Tier 2 validator and both streams and the source map
are printed.

Resources named by the sample draw are assumed to have been created earlier;
the demo checks stream structure and lowering, not resource existence or GPU
execution. It does not implement resource creation, sorting, indexed draws,
depth, blending, textures, uniforms, or inline geometry data.

From the repository root:

```sh
bake rebuild vendor/gfx
bake rebuild apps/demo3
bake run apps/demo3
```

No display or GPU is required.
