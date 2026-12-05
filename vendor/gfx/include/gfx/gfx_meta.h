#ifndef GFX_META_H
#define GFX_META_H

#include "gfx_tier1.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @file Runtime reflection of command records and a text codec built on it.
 *
 * Record layouts are described once, by name, with gfx_meta_register_struct().
 * Registration validates the layout and compiles it into a flat parse program.
 * A struct that contains another struct embeds a copy of the inner program, so
 * parsing and printing never look types up. The text codec only runs these
 * programs; it has no per-opcode code.
 *
 * Descriptors and the strings they hold must outlive the registry. The
 * registry itself uses caller-owned storage and never allocates.
 *
 * Text format, one command per line (newlines are ignored inside [] and {}):
 *
 *     command_name field=value field=value ...   # comment
 *
 *     value := integer | float | enum_name | flag|flag | $symbol
 *            | [ value ... ]            fixed array
 *            | { field=value ... }      nested struct
 *            | data payload             see below
 *
 * Handles are integers or $symbols; each handle namespace numbers its symbols
 * from one in order of first use. A data field accepts a data ID, a $symbol, or
 * an inline payload that is stored in caller-owned payload storage and
 * referenced by a fixed-size data descriptor ahead of the command:
 * "string", hex("0a ff"), file("path"), or [{...} ...] for typed elements.
 * A data record can also be written on its own, in any order:
 *
 *     data $name [type] payload
 */

/** Maximum number of parsed fields in one registered struct. */
#define GFX_META_MAX_FIELDS 64
/** Maximum registered struct size in bytes. */
#define GFX_META_MAX_STRUCT_SIZE 1024

/** One named enum or flag value. */
typedef struct {
	const char *name; ///< Text name.
	uint32_t    value; ///< Numeric value.
} gfx_meta_enum_value_t;

/** Named enum or bit-flag set stored in a fixed-width integer. */
typedef struct {
	const char                  *name; ///< Type name used by gfx_meta_field_t::type.
	const gfx_meta_enum_value_t *values; ///< Named values.
	uint32_t                     count; ///< Number of values.
	uint8_t                      size; ///< Storage width in bytes: 1, 2 or 4.
	bool                         is_flags; ///< Values combine with '|'.
} gfx_meta_enum_t;

/** One member of a struct.
 *
 * type is one of "u8" "u16" "u32" "i32" "f32" "handle" "data", a registered
 * enum, or a registered struct. Two more types describe bytes without text:
 * "header" (a gfx_cmd_header_t at offset zero) and "pad" (count reserved
 * bytes). Fields must cover every byte of the struct exactly once.
 */
typedef struct {
	const char *name; ///< Text key; ignored for "header" and "pad".
	const char *type; ///< Type name.
	uint16_t    offset; ///< Byte offset in the enclosing struct.
	uint16_t    count; ///< Fixed array length, or byte count for "pad"; zero means one.
	const char *ref; ///< "handle": namespace such as "shader". "data": element struct name or NULL for bytes.
} gfx_meta_field_t;

/** Description of one C struct. */
typedef struct {
	const char             *name; ///< Unique type name.
	uint32_t                size; ///< sizeof() of the C struct.
	const gfx_meta_field_t *fields; ///< Members in any order.
	uint32_t                field_count; ///< Number of members.
} gfx_meta_struct_t;

/** Kinds of registered type. */
typedef enum {
	GFX_META_TYPE_ENUM = 1, ///< Registered enum.
	GFX_META_TYPE_STRUCT ///< Registered struct with a parse program.
} gfx_meta_type_kind_t;

/** Compiled parse operation. Internal; exposed only to size caller storage. */
typedef struct {
	uint8_t     kind;
	uint8_t     size;
	uint8_t     is_signed;
	uint16_t    off;
	uint32_t    a;
	uint32_t    b;
	const char *name;
	const void *ref;
} gfx_meta_pop_t;

/** Registered type. Internal layout. */
typedef struct {
	const char            *name;
	uint8_t                kind; ///< gfx_meta_type_kind_t.
	bool                   has_header;
	uint32_t               size;
	const gfx_meta_enum_t *en;
	uint32_t               prog_start;
	uint32_t               prog_count;
} gfx_meta_type_t;

/** A command bound to a struct. */
typedef struct {
	uint16_t    opcode; ///< Command opcode.
	const char *name; ///< Text command name.
	int32_t     type; ///< Index of the record struct, or -1 for data descriptors.
} gfx_meta_op_t;

/** Caller-owned registry. Fill the storage pointers and capacities, then
 * call gfx_meta_init(). Counts are managed by the library.
 */
typedef struct {
	gfx_meta_type_t *types; ///< Storage for enums and structs.
	uint32_t         type_capacity;
	uint32_t         type_count;
	gfx_meta_op_t   *ops; ///< Storage for commands.
	uint32_t         op_capacity;
	uint32_t         op_count;
	gfx_meta_pop_t  *program; ///< Storage for compiled parse programs.
	uint32_t         program_capacity;
	uint32_t         program_count;
} gfx_meta_registry_t;

/** Storage needed to register everything in gfx_meta_register_builtin(), with room for applications to add more. */
enum {
	GFX_META_BUILTIN_TYPES = 96,
	GFX_META_BUILTIN_OPS = 48,
	GFX_META_BUILTIN_PROGRAM = 2048
};

/** Validate caller storage and reset all counts. Capacities may be zero. */
gfx_result_t gfx_meta_init(gfx_meta_registry_t *reg);

/** Register a named enum. Fails on a duplicate name, an empty table, or a size other than 1, 2 or 4. */
gfx_result_t gfx_meta_register_enum(gfx_meta_registry_t *reg, const gfx_meta_enum_t *desc);

/** Validate and compile a struct.
 *
 * Every field type must already be registered, so a struct can never contain
 * itself. Fields must be in bounds, must not overlap and must cover the whole
 * struct together with "header" and "pad" fields; this is what makes a
 * descriptor that disagrees with its C struct fail at registration.
 * @return GFX_OK, GFX_ERROR_UNKNOWN_TYPE, GFX_ERROR_INVALID_LAYOUT,
 *         GFX_ERROR_INVALID_ARGUMENT for duplicate names, or
 *         GFX_ERROR_CAPACITY_EXCEEDED.
 */
gfx_result_t gfx_meta_register_struct(gfx_meta_registry_t *reg, const gfx_meta_struct_t *desc);

/** Bind an opcode and text name to a struct that begins with a "header" field.
 * A NULL struct_name registers a data descriptor handled by the codec
 * (GFX_OP_LL_DATA). Opcodes and names must be unique.
 */
gfx_result_t gfx_meta_register_op(gfx_meta_registry_t *reg, uint16_t opcode, const char *name, const char *struct_name);

/** Register every built-in enum, struct and opcode of the Tier 1 and Tier 2 command sets. */
gfx_result_t gfx_meta_register_builtin(gfx_meta_registry_t *reg);

/** Find a command by opcode; NULL when unregistered. */
const gfx_meta_op_t *gfx_meta_op_by_opcode(const gfx_meta_registry_t *reg, uint16_t opcode);
/** Find a command by text name; NULL when unregistered. */
const gfx_meta_op_t *gfx_meta_op_by_name(const gfx_meta_registry_t *reg, const char *name);
/** Number of registered commands. */
uint32_t gfx_meta_op_count(const gfx_meta_registry_t *reg);
/** Command at an index in registration order, or NULL. */
const gfx_meta_op_t *gfx_meta_op_at(const gfx_meta_registry_t *reg, uint32_t index);
/** Find a registered type by name; NULL when unregistered. */
const gfx_meta_type_t *gfx_meta_type_by_name(const gfx_meta_registry_t *reg, const char *name);

/** Parse failure location. */
typedef struct {
	uint32_t line; ///< One-based line.
	uint32_t column; ///< One-based column.
	char     message[96]; ///< Description.
} gfx_meta_error_t;

/** Maps a stream byte offset to the text line that produced it. */
typedef struct {
	uint32_t stream_offset; ///< Offset of the first record written for the line.
	uint32_t line; ///< One-based text line.
} gfx_meta_line_t;

/** Named handle or data symbol. Internal layout. */
typedef struct {
	const char *name; ///< Points into the parsed text; NULL for anonymous data.
	uint32_t    length;
	const char *ns;
	uint32_t    id;
} gfx_meta_symbol_t;

/** Caller-owned storage for one parse and its borrowed payloads. */
typedef struct {
	void              *scratch; ///< Temporary record workspace, 8-byte aligned.
	uint32_t           scratch_bytes; ///< Size of scratch.
	void              *payloads; ///< Persistent payload storage referenced by output descriptors.
	uint32_t           payload_capacity; ///< Size of payload storage.
	uint32_t           payload_used; ///< Output: bytes consumed by payloads.
	gfx_meta_symbol_t *symbols; ///< Symbol table.
	uint32_t           symbol_capacity; ///< Number of symbols.
	gfx_meta_line_t   *lines; ///< Optional offset-to-line map; may be NULL.
	uint32_t           line_capacity; ///< Number of entries in lines.
	uint32_t           line_count; ///< Output: entries written.
} gfx_meta_parse_storage_t;

/** Parse text into a command stream appended to stream.
 *
 * Fields that are not written stay zero. Inline payloads are copied to
 * caller-owned payload storage and referenced by the output stream; that
 * storage must remain valid and immutable through execution. Nothing is validated beyond syntax,
 * ranges and names; run gfx_validate_stream() or gfx_tier1_validate() on the
 * result and map failures back with gfx_meta_line_for_offset().
 * @param error Optional; set on GFX_ERROR_PARSE.
 */
gfx_result_t gfx_meta_parse(const gfx_meta_registry_t *reg, const char *text, gfx_bytebuf_t *stream,
                            gfx_meta_parse_storage_t *storage, gfx_meta_error_t *error);

/** Text for one stream offset: line of the last entry at or before it, or zero. */
uint32_t gfx_meta_line_for_offset(const gfx_meta_line_t *lines, uint32_t count, uint32_t stream_offset);

/** Print options. */
typedef enum {
	GFX_META_PRINT_FULL = 0, ///< Print every data byte so output parses back.
	GFX_META_PRINT_ABBREVIATE = 1 << 0, ///< Replace large untyped data with its size; output no longer parses.
	GFX_META_PRINT_COMMENTS = 1 << 1, ///< Add record offsets and compiled-stream source-map comments.
	GFX_META_PRINT_COLOR = 1 << 2, ///< Color opcode names, field names, enum names, numeric values and data payloads; output is for display, not parsing.
	GFX_META_PRINT_PAD_OPNAMES = 1 << 3, ///< Pad opcode names to the widest registered name.
	GFX_META_PRINT_NESTED_NEWLINES = 1 << 4 ///< Put typed data struct elements on separate lines.
} gfx_meta_print_flags_t;

/** Print a stream as text. Records with unregistered opcodes become comments.
 * @param written Optional; receives the length needed, excluding the terminator.
 * @return GFX_OK, or GFX_ERROR_CAPACITY_EXCEEDED when out is too small (out is still terminated),
 *         or a framing error.
 */
gfx_result_t gfx_meta_print(const gfx_meta_registry_t *reg, const void *stream, uint32_t size, uint32_t flags,
                            char *out, uint32_t capacity, uint32_t *written);

/** Print the latest compiled Tier 2 stream. With GFX_META_PRINT_COMMENTS,
 * records with source-map entries are preceded by comments naming their Tier 1
 * origins. The stream must be the output of the compiler's latest compile.
 */
gfx_result_t gfx_meta_print_compiled(const gfx_meta_registry_t *reg, const gfx_bytebuf_t *stream, const gfx_tier1_compiler_t *compiler, uint32_t flags,
                                     char *out, uint32_t capacity, uint32_t *written);

#ifdef __cplusplus
}
#endif

#endif
