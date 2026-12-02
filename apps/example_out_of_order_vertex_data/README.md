# Out-of-order vertex data example

Run from the repository root:

```sh
bake run apps/example_out_of_order_vertex_data
```

The setup stream splits the vertex buffer into three triangle-sized data
records. It uploads the third triangle to the end of the buffer, then the
first triangle to the start, then the second triangle in the middle. Each
chunk has its own data ID; upload order is independent of its destination
offset. The rendered result is three nested triangles: red, green, then blue.
Close the window to exit.

For a bounded smoke run, run the built executable with `--frames 10`:

```sh
apps/example_out_of_order_vertex_data/.bake/x64-Linux-debug/example_out_of_order_vertex_data --frames 10
```
