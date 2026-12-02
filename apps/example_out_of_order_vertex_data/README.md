# Out-of-order vertex data example

Run from the repository root:

```sh
bake run apps/example_out_of_order_vertex_data
```

Each frame defines three triangle-sized data records and submits separate
transient draw packets. Blue data is defined first, but the draws are ordered
red, green, then blue. The compiler packs the data in draw order into one
upload, creates the reserved scratch vertex buffer before the frame, and
destroys it afterward. The caller does not calculate GPU offsets. Draws retain
local vertex indices and remain separate draw calls. Close the window to exit.

For a bounded smoke run, run the built executable with `--frames 10`:

```sh
apps/example_out_of_order_vertex_data/.bake/x64-Linux-debug/example_out_of_order_vertex_data --frames 10
```
