#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp_vert=$(mktemp)
tmp_frag=$(mktemp)
trap 'rm -f "$tmp_vert" "$tmp_frag"' EXIT
glslc -fshader-stage=vertex triangle.vert -o "$tmp_vert"
glslc -fshader-stage=fragment triangle.frag -o "$tmp_frag"
spirv-val "$tmp_vert"
spirv-val "$tmp_frag"
{
    echo '#ifndef GFX_TRIANGLE_SHADERS_H'
    echo '#define GFX_TRIANGLE_SHADERS_H'
    xxd -i -n triangle_vertex_spv "$tmp_vert"
    xxd -i -n triangle_fragment_spv "$tmp_frag"
    echo '#endif'
} > ../src/gfx_triangle_shaders.h
