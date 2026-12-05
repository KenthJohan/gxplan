# Multiple-window Tier 1 example

Run from the repository root:

```sh
bake run apps/example_multiple_window
```

Two windows open. The first shows a blue triangle over a larger red triangle;
the second shows a green triangle. Each frame submits draws in window order
1, 2, 1. Tier 1 groups them into one frame per window while preserving the
two draws' order in the first window. Close either window to exit.
Each compiled stream is executed once before the next compilation. On an
execution error, the example reports both the output and mapped input location
before destroying the backend and resetting the compiler.

For a bounded smoke run, run the built executable with `--frames 10`:

```sh
apps/example_multiple_window/.bake/x64-Linux-debug/example_multiple_window --frames 10
```
