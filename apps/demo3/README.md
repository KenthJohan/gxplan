# V1 Tier 1 compiler demo

This CPU-only demo uses the narrow v1 `gfx` contract described in
[the opcode design note](../../docs/design/opcode-layers.md).

The demo records pipeline definitions followed by two high-level color passes
and three ordered non-indexed draws. The compiler groups draws by window and
lowers each pass to `GFX_OP_LL_PASS_BEGIN` / `GFX_OP_LL_PASS_END`, with
pipeline and vertex-buffer bindings and non-indexed draws. It prints both
streams and the compiler's source map without executing the output.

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
