# TODO: Align command stream with in-process C ABI

- **Priority:** Low
- **Status:** In progress

The command stream is an in-process, host-endian C ABI, not a portable binary or
wire format. A standalone interpreter, network serialization, endian conversion
and protocol version negotiation are not requirements. The current stream is
still a prototype and does not yet match the intended record alignment and
payload ownership model.

## ABI work

- Align command record starts and sizes to 8 bytes with `GFX_ALIGN8`, and define
  the stream buffer alignment contract.
- Allow bulk upload and shader commands to reference caller-owned `const void
  *` data that remains valid and unchanged through `gfx_execute_stream`.
- Keep small per-draw values such as uniforms inline where appropriate.
- Validate record bounds and alignment before accessing command structs.
- Keep frame compilation, validation and execution allocation-free in hot
  paths by using caller-provided or preallocated storage.
- Document ownership, lifetime, alignment and validation rules with the command
  definitions.

The current prototype uses 4-byte-padded inline payloads, accepts unaligned
records and reads them using `memcpy`. Update implementation and tests when
bringing it into line with the intended ABI.
