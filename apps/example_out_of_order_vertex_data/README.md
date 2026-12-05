# Out-of-order vertex data example

Run from the repository root:

```sh
bake run apps/example_out_of_order_vertex_data
```

Each frame defines three triangle-sized data records and submits separate
transient draw packets. Blue data is defined first, but the draws are ordered
red, green, then blue. The compiler packs the data in draw order into a reserved
scratch vertex buffer, uploading each payload at its computed offset. The buffer
is reused across frames and released by backend destruction. The caller does not
calculate GPU offsets. Draws retain local vertex indices and remain separate
draw calls. Close the window to exit.
Each compiled stream is executed once before the next compilation. On an
execution error, the example reports both the output and mapped input location
before destroying the backend and resetting the compiler.

For a bounded smoke run, run the built executable with `--frames 10`:

```sh
apps/example_out_of_order_vertex_data/.bake/x64-Linux-debug/example_out_of_order_vertex_data --frames 10
```
