#include "gfx_meta_internal.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ parse */

typedef struct {
	const gfx_meta_registry_t *reg;
	const char                *src;
	const char                *p;
	const char                *line_start;
	uint32_t                   line;
	uint32_t                   depth;
	gfx_bytebuf_t             *out;
	gfx_meta_parse_storage_t  *st;
	gfx_meta_error_t          *err;
	uint8_t                   *arena;
	uint32_t                   used;
	uint8_t                   *payloads;
	uint32_t                   payload_used;
	uint32_t                   symbol_count;
} parser_t;

static gfx_result_t fail_code(parser_t *ps, gfx_result_t code, const char *fmt, ...)
{
	if (ps->err) {
		va_list args;
		va_start(args, fmt);
		vsnprintf(ps->err->message, sizeof(ps->err->message), fmt, args);
		va_end(args);
		ps->err->line = ps->line;
		ps->err->column = (uint32_t)(ps->p - ps->line_start) + 1;
	}
	return code;
}

#define fail(ps, ...) fail_code((ps), GFX_ERROR_PARSE, __VA_ARGS__)

static void skip(parser_t *ps)
{
	for (;;) {
		char c = *ps->p;
		if (c == ' ' || c == '\t' || c == '\r') {
			ps->p++;
		} else if (c == '#') {
			while (*ps->p && *ps->p != '\n')
				ps->p++;
		} else if (c == '\n' && ps->depth) {
			ps->p++;
			ps->line++;
			ps->line_start = ps->p;
		} else {
			return;
		}
	}
}

static bool at_eol(parser_t *ps)
{
	skip(ps);
	return *ps->p == 0 || *ps->p == '\n';
}

static gfx_result_t expect(parser_t *ps, char c)
{
	skip(ps);
	if (*ps->p != c)
		return fail(ps, "expected '%c'", c);
	ps->p++;
	if (c == '[' || c == '{')
		ps->depth++;
	return GFX_OK;
}

static void close_bracket(parser_t *ps)
{
	ps->p++;
	ps->depth--;
}

static bool ident_start(char c)
{
	return isalpha((unsigned char)c) || c == '_';
}

static bool read_ident(parser_t *ps, const char **name, uint32_t *length)
{
	skip(ps);
	const char *s = ps->p;
	if (!ident_start(*s))
		return false;
	while (isalnum((unsigned char)*ps->p) || *ps->p == '_')
		ps->p++;
	*name = s;
	*length = (uint32_t)(ps->p - s);
	return true;
}

static bool peek_ident(parser_t *ps, const char **name, uint32_t *length)
{
	const char *save = ps->p;
	bool ok = read_ident(ps, name, length);
	ps->p = save;
	return ok;
}

static bool equals(const char *s, uint32_t n, const char *z)
{
	return strlen(z) == n && !memcmp(s, z, n);
}

static uint8_t *arena_alloc(parser_t *ps, uint32_t bytes)
{
	uint32_t padded = (bytes + 7u) & ~7u;
	if (padded < bytes || padded > ps->st->scratch_bytes - ps->used)
		return NULL;
	uint8_t *p = ps->arena + ps->used;
	ps->used += padded;
	return p;
}

static gfx_result_t read_token(parser_t *ps, char *buf, uint32_t capacity)
{
	skip(ps);
	const char *s = ps->p;
	while (isalnum((unsigned char)*ps->p) || *ps->p == '_' || *ps->p == '.' || *ps->p == '+' || *ps->p == '-')
		ps->p++;
	uint32_t n = (uint32_t)(ps->p - s);
	if (!n)
		return fail(ps, "expected a value");
	if (n >= capacity)
		return fail(ps, "value is too long");
	memcpy(buf, s, n);
	buf[n] = 0;
	return GFX_OK;
}

static void write_uint(uint8_t *dst, uint32_t size, uint64_t v)
{
	uint8_t b8 = (uint8_t)v;
	uint16_t b16 = (uint16_t)v;
	uint32_t b32 = (uint32_t)v;
	if (size == 1)
		memcpy(dst, &b8, 1);
	else if (size == 2)
		memcpy(dst, &b16, 2);
	else if (size == 4)
		memcpy(dst, &b32, 4);
	else
		memcpy(dst, &v, 8);
}

static gfx_result_t parse_integer(parser_t *ps, const char *token, bool is_signed, uint32_t size, uint64_t *out)
{
	char *end;
	errno = 0;
	if (is_signed) {
		long long v = strtoll(token, &end, 0);
		long long limit = 1ll << (size * 8 - 1);
		if (end == token || *end || errno || v < -limit || v >= limit)
			return fail(ps, "'%s' is not a %u-bit signed integer", token, size * 8);
		*out = (uint64_t)v;
	} else {
		unsigned long long v = strtoull(token, &end, 0);
		if (end == token || *end || errno || token[0] == '-' || (size < 8 && v >> (size * 8)))
			return fail(ps, "'%s' is not a %u-bit unsigned integer", token, size * 8);
		*out = v;
	}
	return GFX_OK;
}

static gfx_result_t parse_enum(parser_t *ps, const gfx_meta_enum_t *en, uint8_t *dst)
{
	uint64_t bits = 0;
	for (;;) {
		char token[48];
		gfx_result_t result = read_token(ps, token, sizeof(token));
		if (result != GFX_OK)
			return result;
		uint64_t v = 0;
		bool found = false;
		for (uint32_t i = 0; i < en->count && !found; i++) {
			if (!strcmp(en->values[i].name, token)) {
				v = en->values[i].value;
				found = true;
			}
		}
		if (!found && (result = parse_integer(ps, token, false, 4, &v)) != GFX_OK)
			return fail(ps, "'%s' is not a %s", token, en->name);
		bits |= v;
		skip(ps);
		if (!en->is_flags || *ps->p != '|')
			break;
		ps->p++;
	}
	if (en->size < 4 && bits >> (en->size * 8))
		return fail(ps, "value does not fit in %s", en->name);
	write_uint(dst, en->size, bits);
	return GFX_OK;
}

static gfx_result_t symbol_id(parser_t *ps, const char *ns, const char *name, uint32_t length, uint32_t *id)
{
	uint32_t count = 0;
	for (uint32_t i = 0; i < ps->symbol_count; i++) {
		const gfx_meta_symbol_t *s = &ps->st->symbols[i];
		if (strcmp(s->ns, ns))
			continue;
		if (name && s->name && s->length == length && !memcmp(s->name, name, length)) {
			*id = s->id;
			return GFX_OK;
		}
		count++;
	}
	if (ps->symbol_count >= ps->st->symbol_capacity)
		return fail_code(ps, GFX_ERROR_CAPACITY_EXCEEDED, "symbol table is full");
	ps->st->symbols[ps->symbol_count++] = (gfx_meta_symbol_t){name, length, ns, count + 1};
	*id = count + 1;
	return GFX_OK;
}

static gfx_result_t parse_handle(parser_t *ps, const char *ns, uint8_t *dst)
{
	skip(ps);
	uint32_t id;
	if (*ps->p == '$') {
		const char *name;
		uint32_t length;
		ps->p++;
		if (!read_ident(ps, &name, &length))
			return fail(ps, "expected a name after '$'");
		gfx_result_t result = symbol_id(ps, ns, name, length, &id);
		if (result != GFX_OK)
			return result;
	} else {
		char token[24];
		uint64_t v;
		gfx_result_t result = read_token(ps, token, sizeof(token));
		if (result != GFX_OK || (result = parse_integer(ps, token, false, 4, &v)) != GFX_OK)
			return result;
		id = (uint32_t)v;
	}
	write_uint(dst, 4, id);
	return GFX_OK;
}

static gfx_result_t run_struct(parser_t *ps, const gfx_meta_pop_t *blk, uint8_t *base, bool braced);

static gfx_result_t run_body(parser_t *ps, const gfx_meta_pop_t *op, uint8_t *base);

/* Reads a quoted string with escapes into dst; length excludes the terminator. */
static gfx_result_t parse_string(parser_t *ps, uint8_t *dst, uint32_t capacity, uint32_t *length)
{
	skip(ps);
	if (*ps->p != '"')
		return fail(ps, "expected a string");
	ps->p++;
	uint32_t n = 0;
	while (*ps->p != '"') {
		unsigned char c = (unsigned char)*ps->p;
		if (!c || c == '\n')
			return fail(ps, "unterminated string");
		ps->p++;
		if (c == '\\') {
			c = (unsigned char)*ps->p++;
			if (c == 'n') c = '\n';
			else if (c == 't') c = '\t';
			else if (c == 'r') c = '\r';
			else if (c == '0') c = 0;
			else if (c == 'x' && isxdigit((unsigned char)ps->p[0]) && isxdigit((unsigned char)ps->p[1])) {
				char hex[3] = {ps->p[0], ps->p[1], 0};
				c = (unsigned char)strtoul(hex, NULL, 16);
				ps->p += 2;
			} else if (c != '\\' && c != '"')
				return fail(ps, "unknown escape");
		}
		if (n >= capacity)
			return fail_code(ps, GFX_ERROR_CAPACITY_EXCEEDED, "scratch storage is full");
		dst[n++] = c;
	}
	ps->p++;
	*length = n;
	return GFX_OK;
}

static gfx_result_t parse_hex(parser_t *ps, uint8_t *dst, uint32_t capacity, uint32_t *length)
{
	uint8_t *text = dst;
	uint32_t n;
	gfx_result_t result = parse_string(ps, text, capacity, &n);
	if (result != GFX_OK)
		return result;
	uint32_t out = 0;
	int high = -1;
	for (uint32_t i = 0; i < n; i++) {
		if (isspace(text[i]))
			continue;
		if (!isxdigit(text[i]))
			return fail(ps, "invalid hex digit");
		int v = isdigit(text[i]) ? text[i] - '0' : (tolower(text[i]) - 'a' + 10);
		if (high < 0) {
			high = v;
		} else {
			dst[out++] = (uint8_t)(high << 4 | v);
			high = -1;
		}
	}
	if (high >= 0)
		return fail(ps, "odd number of hex digits");
	*length = out;
	return GFX_OK;
}

static gfx_result_t parse_file(parser_t *ps, uint8_t *dst, uint32_t capacity, uint32_t *length)
{
	uint8_t path[256];
	uint32_t n;
	gfx_result_t result = parse_string(ps, path, sizeof(path) - 1, &n);
	if (result != GFX_OK)
		return result;
	path[n] = 0;
	FILE *f = fopen((const char *)path, "rb");
	if (!f)
		return fail(ps, "cannot open '%s'", (const char *)path);
	size_t got = fread(dst, 1, capacity, f);
	bool more = fgetc(f) != EOF;
	fclose(f);
	if (more)
		return fail_code(ps, GFX_ERROR_CAPACITY_EXCEEDED, "'%s' does not fit in scratch storage", (const char *)path);
	*length = (uint32_t)got;
	return GFX_OK;
}

/* Payload storage outlives each statement because data descriptors borrow it. */
static gfx_result_t parse_payload(parser_t *ps, int32_t elem, uint8_t **bytes, uint32_t *length)
{
	uint32_t capacity = ps->st->payload_capacity - ps->payload_used;
	uint8_t *buf = ps->payloads ? ps->payloads + ps->payload_used : NULL;
	*bytes = buf;
	uint32_t start_used = ps->payload_used;
	skip(ps);
	gfx_result_t result;
	if (*ps->p == '"')
		result = parse_string(ps, buf, capacity, length);
	else if (*ps->p == '[') {
		if (elem < 0)
			return fail(ps, "this data has no element type; use a string, hex() or file()");
		const gfx_meta_type_t *t = &ps->reg->types[elem];
		uint32_t n = 0;
		result = expect(ps, '[');
		while (result == GFX_OK) {
			skip(ps);
			if (*ps->p == ']') {
				close_bracket(ps);
				break;
			}
			if (t->size > capacity - n)
				return fail_code(ps, GFX_ERROR_CAPACITY_EXCEEDED, "payload storage is full");
			memset(buf + n, 0, t->size);
			result = run_struct(ps, &ps->reg->program[t->prog_start], buf + n, true);
			n += t->size;
		}
		*length = n;
	} else {
		const char *name;
		uint32_t n;
		if (read_ident(ps, &name, &n) && (equals(name, n, "hex") || equals(name, n, "file"))) {
			bool hex = equals(name, n, "hex");
			result = expect(ps, '(');
			if (result == GFX_OK)
				result = hex ? parse_hex(ps, buf, capacity, length) : parse_file(ps, buf, capacity, length);
			if (result == GFX_OK)
				result = expect(ps, ')');
		} else {
			return fail(ps, "expected a data payload");
		}
	}
	if (result == GFX_OK) {
		uint32_t padded = (*length + 7u) & ~7u;
		if (padded < *length || padded > capacity)
			return fail_code(ps, GFX_ERROR_CAPACITY_EXCEEDED, "payload storage is full");
		ps->payload_used = start_used + padded;
	}
	return result;
}

static gfx_result_t parse_data(parser_t *ps, const gfx_meta_pop_t *op, uint8_t *dst)
{
	skip(ps);
	uint32_t id;
	if (*ps->p == '$' || isdigit((unsigned char)*ps->p)) {
		return parse_handle(ps, "data", dst);
	}
	uint8_t *bytes;
	uint32_t length;
	gfx_result_t result = parse_payload(ps, op->a ? (int32_t)op->a - 1 : -1, &bytes, &length);
	if (result == GFX_OK)
		result = symbol_id(ps, "data", NULL, 0, &id);
	if (result == GFX_OK && (result = gfx_cmd_push(ps->out, &(cmd_data_t){.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(cmd_data_t)}, .id = id, .size = length, .bytes = bytes})) != GFX_OK)
		return fail_code(ps, result, "cannot append data to the stream");
	if (result == GFX_OK)
		write_uint(dst, 4, id);
	return result;
}

static gfx_result_t run_body(parser_t *ps, const gfx_meta_pop_t *op, uint8_t *base)
{
	char token[48];
	gfx_result_t result;
	uint64_t v;
	switch (op->kind) {
	case GFX_META_POP_STRUCT:
		return run_struct(ps, op, base, true);
	case GFX_META_POP_REPEAT:
		if ((result = expect(ps, '[')) != GFX_OK)
			return result;
		for (uint32_t i = 0; i < op->a; i++) {
			skip(ps);
			if (*ps->p == ']')
				return fail(ps, "expected %u elements, got %u", op->a, i);
			if ((result = run_body(ps, op + 1, base + (size_t)i * op->b)) != GFX_OK)
				return result;
		}
		skip(ps);
		if (*ps->p != ']')
			return fail(ps, "expected ']' after %u elements", op->a);
		close_bracket(ps);
		return GFX_OK;
	case GFX_META_POP_INT:
		if ((result = read_token(ps, token, sizeof(token))) != GFX_OK ||
		    (result = parse_integer(ps, token, op->is_signed, op->size, &v)) != GFX_OK)
			return result;
		write_uint(base + op->off, op->size, v);
		return GFX_OK;
	case GFX_META_POP_F32: {
		if ((result = read_token(ps, token, sizeof(token))) != GFX_OK)
			return result;
		char *end;
		float f = strtof(token, &end);
		if (end == token || *end)
			return fail(ps, "'%s' is not a number", token);
		memcpy(base + op->off, &f, sizeof(f));
		return GFX_OK; }
	case GFX_META_POP_ENUM:
		return parse_enum(ps, op->ref, base + op->off);
	case GFX_META_POP_HANDLE:
		return parse_handle(ps, op->ref, base + op->off);
	case GFX_META_POP_DATA:
		return parse_data(ps, op, base + op->off);
	}
	return fail(ps, "corrupt parse program");
}

static gfx_result_t run_struct(parser_t *ps, const gfx_meta_pop_t *blk, uint8_t *base, bool braced)
{
	uint64_t seen = 0;
	const gfx_meta_pop_t *keys = blk + 1;
	gfx_result_t result;
	if (braced && (result = expect(ps, '{')) != GFX_OK)
		return result;
	for (;;) {
		if (braced) {
			skip(ps);
			if (*ps->p == '}') {
				close_bracket(ps);
				return GFX_OK;
			}
			if (!*ps->p)
				return fail(ps, "unterminated '{'");
		} else if (at_eol(ps)) {
			return GFX_OK;
		}
		const char *name;
		uint32_t length;
		if (!read_ident(ps, &name, &length))
			return fail(ps, "expected a field name");
		uint32_t k = 0;
		while (k < blk->a && !equals(name, length, keys[k].name))
			k++;
		if (k == blk->a)
			return fail(ps, "%s has no field '%.*s'", blk->name, (int)length, name);
		if (seen & (1ull << k))
			return fail(ps, "duplicate field '%.*s'", (int)length, name);
		seen |= 1ull << k;
		if ((result = expect(ps, '=')) != GFX_OK || (result = run_body(ps, blk + keys[k].a, base)) != GFX_OK)
			return result;
	}
}

static gfx_result_t parse_data_command(parser_t *ps, const gfx_meta_op_t *op)
{
	uint8_t id_bytes[4];
	gfx_result_t result;
	skip(ps);
	if (*ps->p != '$' && !isdigit((unsigned char)*ps->p))
		return fail(ps, "expected a data ID or $name");
	if ((result = parse_handle(ps, "data", id_bytes)) != GFX_OK)
		return result;
	uint32_t id;
	memcpy(&id, id_bytes, 4);
	if (!id)
		return fail(ps, "data ID zero is reserved");
	gfx_layout_id_t layout_id = 0;
	if (op->opcode == GFX_OP_HL_TYPED_DATA) {
		char token[48];
		uint64_t value;
		if ((result = read_token(ps, token, sizeof(token))) != GFX_OK ||
		    (result = parse_integer(ps, token, false, 8, &value)) != GFX_OK)
			return result;
		layout_id = value;
	}

	int32_t elem = -1;
	const char *name;
	uint32_t n;
	if (peek_ident(ps, &name, &n) && !equals(name, n, "hex") && !equals(name, n, "file")) {
		read_ident(ps, &name, &n);
		for (uint32_t i = 0; i < ps->reg->type_count && elem < 0; i++) {
			const gfx_meta_type_t *t = &ps->reg->types[i];
			if (t->kind == GFX_META_TYPE_STRUCT && equals(name, n, t->name))
				elem = (int32_t)i;
		}
		if (elem < 0)
			return fail(ps, "'%.*s' is not a registered struct", (int)n, name);
		const gfx_meta_type_t *t = &ps->reg->types[elem];
		for (uint32_t i = 0; i < t->prog_count; i++)
			if (ps->reg->program[t->prog_start + i].kind == GFX_META_POP_DATA)
				return fail(ps, "'%s' contains data references", t->name);
	}
	uint8_t *bytes;
	uint32_t length;
	if ((result = parse_payload(ps, elem, &bytes, &length)) != GFX_OK)
		return result;
	if (op->opcode == GFX_OP_HL_TYPED_DATA) {
		gfx_hl_typed_data_t data = {
			.header = {.opcode = GFX_OP_HL_TYPED_DATA, .byte_size = sizeof(data)},
			.id = id, .size = length, .bytes = bytes, .layout_id = layout_id
		};
		result = gfx_cmd_push(ps->out, &data);
	} else {
		cmd_data_t data = {
			.header = {.opcode = GFX_OP_LL_DATA, .byte_size = sizeof(data)},
			.id = id, .size = length, .bytes = bytes
		};
		result = gfx_cmd_push(ps->out, &data);
	}
	if (result != GFX_OK)
		return fail_code(ps, result, "cannot append data to the stream");
	return GFX_OK;
}

static gfx_result_t parse_statement(parser_t *ps)
{
	const char *name;
	uint32_t length;
	uint32_t line = ps->line, start = ps->out->offset;
	gfx_result_t result;
	ps->used = 0;
	if (!read_ident(ps, &name, &length))
		return fail(ps, "expected a command name");
	const gfx_meta_op_t *op = NULL;
	for (uint32_t i = 0; i < ps->reg->op_count && !op; i++)
		if (equals(name, length, ps->reg->ops[i].name))
			op = &ps->reg->ops[i];
	if (!op)
		return fail(ps, "unknown command '%.*s'", (int)length, name);

	if (op->type < 0) {
		result = parse_data_command(ps, op);
	} else {
		const gfx_meta_type_t *t = &ps->reg->types[op->type];
		uint32_t size = GFX_ALIGN4(t->size);
		uint8_t *rec = arena_alloc(ps, size);
		if (!rec)
			return fail_code(ps, GFX_ERROR_CAPACITY_EXCEEDED, "scratch storage is full");
		memset(rec, 0, size);
		gfx_cmd_header_t header = {op->opcode, 0, size};
		memcpy(rec, &header, sizeof(header));
		result = run_struct(ps, &ps->reg->program[t->prog_start], rec, false);
		if (result == GFX_OK && (result = gfx_cmd_push(ps->out, rec)) != GFX_OK)
			return fail_code(ps, result, "cannot append command to the stream");
	}
	if (result == GFX_OK && !at_eol(ps))
		return fail(ps, "unexpected text after command");
	if (result == GFX_OK && ps->st->lines) {
		if (ps->st->line_count >= ps->st->line_capacity)
			return fail_code(ps, GFX_ERROR_CAPACITY_EXCEEDED, "line map is full");
		ps->st->lines[ps->st->line_count++] = (gfx_meta_line_t){start, line};
	}
	return result;
}

gfx_result_t gfx_meta_parse(const gfx_meta_registry_t *reg, const char *text, gfx_bytebuf_t *stream,
                            gfx_meta_parse_storage_t *storage, gfx_meta_error_t *error)
{
	if (!reg || !text || !stream || !storage || !storage->scratch || ((uintptr_t)storage->scratch & 7) ||
	    (!storage->payloads && storage->payload_capacity) ||
	    (storage->symbol_capacity && !storage->symbols) || (storage->line_capacity && !storage->lines))
		return GFX_ERROR_INVALID_ARGUMENT;
	storage->line_count = 0;
	storage->payload_used = 0;
	parser_t ps = {.reg = reg, .src = text, .p = text, .line_start = text, .line = 1, .out = stream, .st = storage,
	               .err = error, .arena = storage->scratch, .payloads = storage->payloads};
	if (error)
		*error = (gfx_meta_error_t){0};
	for (;;) {
		skip(&ps);
		if (*ps.p == '\n') {
			ps.p++;
			ps.line++;
			ps.line_start = ps.p;
			continue;
		}
		if (!*ps.p)
			return GFX_OK;
		gfx_result_t result = parse_statement(&ps);
		if (result != GFX_OK)
			return result;
	}
}

uint32_t gfx_meta_line_for_offset(const gfx_meta_line_t *lines, uint32_t count, uint32_t stream_offset)
{
	uint32_t lo = 0, hi = count;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2;
		if (lines[mid].stream_offset <= stream_offset)
			lo = mid + 1;
		else
			hi = mid;
	}
	return lo ? lines[lo - 1].line : 0;
}

/* ------------------------------------------------------------------ print */

typedef struct {
	char    *p;
	uint32_t capacity;
	uint32_t len;
	bool     on;
} sb_t;

typedef struct {
	const gfx_meta_registry_t *reg;
	sb_t                       sb;
	uint32_t                   flags;
	uint32_t                   opname_width;
	uint32_t                   want_id; ///< Collect mode: data ID whose element type is wanted.
	int32_t                    found;
	bool                       collect;
} printer_t;

static void sb_put(sb_t *sb, const char *s, uint32_t n)
{
	if (!sb->on)
		return;
	if (sb->len < sb->capacity) {
		uint32_t room = sb->capacity - sb->len;
		memcpy(sb->p + sb->len, s, n < room ? n : room);
	}
	sb->len += n;
}

static void sb_puts(sb_t *sb, const char *s)
{
	sb_put(sb, s, (uint32_t)strlen(s));
}

static uint32_t max_opname_width(const gfx_meta_registry_t *reg)
{
	uint32_t width = 0;
	for (uint32_t i = 0; i < reg->op_count; i++) {
		uint32_t name_width = (uint32_t)strlen(reg->ops[i].name);
		if (name_width > width)
			width = name_width;
	}
	return width;
}

static void sb_printf(sb_t *sb, const char *fmt, ...);

static void print_opname(printer_t *pr, const gfx_meta_op_t *op)
{
	uint32_t name_width = (uint32_t)strlen(op->name);
	if (pr->flags & GFX_META_PRINT_COLOR) {
		uint32_t color = ((uint32_t)op->opcode * 40503u + 17u) & 0xffffu;
		uint32_t red = color >> 8;
		uint32_t green = color & 0xffu;
		sb_printf(&pr->sb, "\x1b[38;2;%u;%u;%um", red, green, 255u - red);
	}
	sb_puts(&pr->sb, op->name);
	if (pr->flags & GFX_META_PRINT_COLOR)
		sb_puts(&pr->sb, "\x1b[0m");
	for (uint32_t i = name_width; i < pr->opname_width; i++)
		sb_puts(&pr->sb, " ");
}

static void sb_printf(sb_t *sb, const char *fmt, ...)
{
	char tmp[64];
	va_list args;
	va_start(args, fmt);
	int n = vsnprintf(tmp, sizeof(tmp), fmt, args);
	va_end(args);
	if (n > 0)
		sb_put(sb, tmp, (uint32_t)n < sizeof(tmp) ? (uint32_t)n : (uint32_t)sizeof(tmp) - 1);
}

static uint64_t read_uint(const uint8_t *p, uint32_t size)
{
	uint8_t b8;
	uint16_t b16;
	uint32_t b32;
	uint64_t b64;
	if (size == 1) { memcpy(&b8, p, 1); return b8; }
	if (size == 2) { memcpy(&b16, p, 2); return b16; }
	if (size == 8) { memcpy(&b64, p, 8); return b64; }
	memcpy(&b32, p, 4);
	return b32;
}

static void print_color_begin(printer_t *pr, uint32_t color)
{
	if (pr->flags & GFX_META_PRINT_COLOR)
		sb_printf(&pr->sb, "\x1b[%um", color);
}

static void print_color_end(printer_t *pr)
{
	if (pr->flags & GFX_META_PRINT_COLOR)
		sb_puts(&pr->sb, "\x1b[0m");
}

static void print_number_begin(printer_t *pr)
{
	if (pr->flags & GFX_META_PRINT_COLOR)
		sb_puts(&pr->sb, "\x1b[38;2;181;206;168m");
}

static void print_enum_begin(printer_t *pr)
{
	print_color_begin(pr, 33);
}

static void print_enum(sb_t *sb, const gfx_meta_enum_t *en, uint32_t value)
{
	if (!en->is_flags) {
		for (uint32_t i = 0; i < en->count; i++) {
			if (en->values[i].value == value) {
				sb_puts(sb, en->values[i].name);
				return;
			}
		}
		sb_printf(sb, "%u", value);
		return;
	}
	if (!value) {
		for (uint32_t i = 0; i < en->count; i++) {
			if (!en->values[i].value) {
				sb_puts(sb, en->values[i].name);
				return;
			}
		}
		sb_puts(sb, "0");
		return;
	}
	bool first = true;
	uint32_t rest = value;
	for (uint32_t i = 0; i < en->count; i++) {
		uint32_t v = en->values[i].value;
		if (v && (rest & v) == v) {
			if (!first)
				sb_puts(sb, "|");
			sb_puts(sb, en->values[i].name);
			first = false;
			rest &= ~v;
		}
	}
	if (rest) {
		if (!first)
			sb_puts(sb, "|");
		sb_printf(sb, "0x%x", rest);
	}
}

static void print_struct(printer_t *pr, const gfx_meta_pop_t *blk, const uint8_t *base, bool braced);

static void print_body(printer_t *pr, const gfx_meta_pop_t *op, const uint8_t *base)
{
	sb_t *sb = &pr->sb;
	switch (op->kind) {
	case GFX_META_POP_STRUCT:
		print_struct(pr, op, base, true);
		break;
	case GFX_META_POP_REPEAT:
		sb_puts(sb, "[");
		for (uint32_t i = 0; i < op->a; i++) {
			if (i)
				sb_puts(sb, " ");
			print_body(pr, op + 1, base + (size_t)i * op->b);
		}
		sb_puts(sb, "]");
		break;
	case GFX_META_POP_INT: {
		uint64_t v = read_uint(base + op->off, op->size);
		print_number_begin(pr);
		if (op->is_signed)
			sb_printf(sb, "%d", (int32_t)v);
		else
			sb_printf(sb, "%llu", (unsigned long long)v);
		print_color_end(pr);
		break; }
	case GFX_META_POP_F32: {
		float f;
		memcpy(&f, base + op->off, sizeof(f));
		print_number_begin(pr);
		sb_printf(sb, "%.9g", (double)f);
		print_color_end(pr);
		break; }
	case GFX_META_POP_ENUM:
		print_enum_begin(pr);
		print_enum(sb, op->ref, (uint32_t)read_uint(base + op->off, op->size));
		print_color_end(pr);
		break;
	case GFX_META_POP_HANDLE:
		print_number_begin(pr);
		sb_printf(sb, "%u", (uint32_t)read_uint(base + op->off, 4));
		print_color_end(pr);
		break;
	case GFX_META_POP_DATA: {
		uint32_t id = (uint32_t)read_uint(base + op->off, 4);
		if (pr->collect && id == pr->want_id && op->a && pr->found < 0)
			pr->found = (int32_t)op->a - 1;
		print_number_begin(pr);
		sb_printf(sb, "%u", id);
		print_color_end(pr);
		break; }
	}
}

static void print_struct(printer_t *pr, const gfx_meta_pop_t *blk, const uint8_t *base, bool braced)
{
	if (braced)
		sb_puts(&pr->sb, "{");
	for (uint32_t k = 0; k < blk->a; k++) {
		const gfx_meta_pop_t *key = &blk[1 + k];
		if (braced ? k : 1)
			sb_puts(&pr->sb, " ");
		if (pr->flags & GFX_META_PRINT_COLOR)
			sb_puts(&pr->sb, "\x1b[38;2;160;160;160m");
		sb_puts(&pr->sb, key->name);
		sb_puts(&pr->sb, "=");
		print_color_end(pr);
		print_body(pr, blk + key->a, base);
	}
	if (braced)
		sb_puts(&pr->sb, "}");
}

static int32_t find_data_elem(const gfx_meta_registry_t *reg, const void *stream, uint32_t size, uint32_t id)
{
	printer_t pr = {.reg = reg, .want_id = id, .found = -1, .collect = true};
	gfx_cmd_iter_t it = gfx_cmd_iter(stream, size);
	gfx_cmd_view_t cmd;
	while (pr.found < 0 && gfx_cmd_next(&it, &cmd)) {
		const gfx_meta_op_t *op = gfx_meta_op_by_opcode(reg, cmd.header.opcode);
		if (!op || op->type < 0 || cmd.header.byte_size < reg->types[op->type].size)
			continue;
		const gfx_meta_type_t *t = &reg->types[op->type];
		print_struct(&pr, &reg->program[t->prog_start], cmd.bytes, false);
	}
	return pr.found;
}

static bool printable(const uint8_t *p, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++)
		if (p[i] < 0x20 || p[i] > 0x7e)
			return false;
	return true;
}

static void print_bytes(printer_t *pr, const uint8_t *p, uint32_t n)
{
	sb_t *sb = &pr->sb;
	print_color_begin(pr, 32);
	if (printable(p, n)) {
		sb_puts(sb, "\"");
		for (uint32_t i = 0; i < n; i++) {
			if (p[i] == '"' || p[i] == '\\')
				sb_puts(sb, "\\");
			sb_put(sb, (const char *)&p[i], 1);
		}
		sb_puts(sb, "\"");
	} else if ((pr->flags & GFX_META_PRINT_ABBREVIATE) && n > 16) {
		sb_printf(sb, "...(%u bytes)", n);
	} else {
		sb_puts(sb, "hex(\"");
		for (uint32_t i = 0; i < n; i++)
			sb_printf(sb, i ? " %02x" : "%02x", p[i]);
		sb_puts(sb, "\")");
	}
	print_color_end(pr);
}

static void print_data_record(printer_t *pr, const gfx_meta_op_t *op, const gfx_cmd_view_t *cmd,
                              const void *stream, uint32_t stream_size)
{
	cmd_data_t d = {0};
	gfx_layout_id_t layout_id = 0;
	if (cmd->header.opcode == GFX_OP_HL_TYPED_DATA) {
		gfx_hl_typed_data_t typed;
		if (cmd->header.byte_size < sizeof(typed)) {
			sb_puts(&pr->sb, "# truncated typed data record");
			return;
		}
		memcpy(&typed, cmd->bytes, sizeof(typed));
		d.id = typed.id;
		d.size = typed.size;
		d.bytes = typed.bytes;
		layout_id = typed.layout_id;
	} else if (cmd->header.byte_size < sizeof(d)) {
		sb_puts(&pr->sb, "# truncated data record");
		return;
	} else {
		memcpy(&d, cmd->bytes, sizeof(d));
	}
	const uint8_t *payload = d.bytes;
	if (!payload && d.size) {
		sb_puts(&pr->sb, "# data record has no payload");
		return;
	}
	int32_t elem = find_data_elem(pr->reg, stream, stream_size, d.id);
	print_opname(pr, op);
	sb_puts(&pr->sb, " ");
	sb_printf(&pr->sb, "%u", d.id);
	sb_puts(&pr->sb, " ");
	if (cmd->header.opcode == GFX_OP_HL_TYPED_DATA) {
		sb_printf(&pr->sb, "%llu ", (unsigned long long)layout_id);
	}
	if (elem >= 0 && pr->reg->types[elem].size && d.size % pr->reg->types[elem].size == 0) {
		const gfx_meta_type_t *t = &pr->reg->types[elem];
		sb_printf(&pr->sb, "%s [", t->name);
		for (uint32_t off = 0; off < d.size; off += t->size) {
			if (pr->flags & GFX_META_PRINT_NESTED_NEWLINES)
				sb_puts(&pr->sb, "\n    ");
			else if (off)
				sb_puts(&pr->sb, " ");
			print_struct(pr, &pr->reg->program[t->prog_start], payload + off, true);
		}
		sb_puts(&pr->sb, d.size && (pr->flags & GFX_META_PRINT_NESTED_NEWLINES) ? "\n]" : "]");
	} else {
		print_bytes(pr, payload, d.size);
	}
}

static void print_record(printer_t *pr, const gfx_cmd_view_t *cmd, const void *stream, uint32_t stream_size)
{
	if (pr->flags & GFX_META_PRINT_COMMENTS)
		sb_printf(&pr->sb, "# record @%u\n", cmd->offset);
	const gfx_meta_op_t *op = gfx_meta_op_by_opcode(pr->reg, cmd->header.opcode);
	if (!op) {
		sb_printf(&pr->sb, "# unknown opcode %u (%u bytes)", cmd->header.opcode, cmd->header.byte_size);
	} else if (op->type < 0) {
		print_data_record(pr, op, cmd, stream, stream_size);
	} else {
		const gfx_meta_type_t *t = &pr->reg->types[op->type];
		if (cmd->header.byte_size < t->size) {
			sb_puts(&pr->sb, "# ");
			print_opname(pr, op);
			sb_printf(&pr->sb, " record is too small (%u bytes)", cmd->header.byte_size);
		} else {
			print_opname(pr, op);
			print_struct(pr, &pr->reg->program[t->prog_start], cmd->bytes, false);
		}
	}
	sb_puts(&pr->sb, "\n");
}

static gfx_result_t finish(printer_t *pr, char *out, uint32_t capacity, uint32_t *written, gfx_result_t status)
{
	if (capacity)
		out[pr->sb.len < capacity ? pr->sb.len : capacity - 1] = 0;
	if (written)
		*written = pr->sb.len;
	if (status == GFX_OK && pr->sb.len >= capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	return status;
}

gfx_result_t gfx_meta_print(const gfx_meta_registry_t *reg, const void *stream, uint32_t size, uint32_t flags,
                            char *out, uint32_t capacity, uint32_t *written)
{
	if (!reg || (size && !stream) || (capacity && !out))
		return GFX_ERROR_INVALID_ARGUMENT;
	printer_t pr = {.reg = reg, .sb = {out, capacity, 0, true}, .flags = flags,
	                .opname_width = (flags & GFX_META_PRINT_PAD_OPNAMES) ? max_opname_width(reg) : 0, .found = -1};
	gfx_cmd_iter_t it = gfx_cmd_iter(stream, size);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&it, &cmd))
		print_record(&pr, &cmd, stream, size);
	return finish(&pr, out, capacity, written, it.result.code);
}

gfx_result_t gfx_meta_print_compiled(const gfx_meta_registry_t *reg, const gfx_bytebuf_t *stream, const gfx_tier1_compiler_t *compiler, uint32_t flags, char *out, uint32_t capacity, uint32_t *written)
{
	if (!reg || !stream || !compiler || !compiler->initialized ||
	    stream->offset > stream->capacity || (stream->offset && !stream->buf) ||
	    (capacity && !out) || (compiler->map_count && !compiler->map))
		return GFX_ERROR_INVALID_ARGUMENT;
	printer_t pr = {.reg = reg, .sb = {out, capacity, 0, true}, .flags = flags,
	                .opname_width = (flags & GFX_META_PRINT_PAD_OPNAMES) ? max_opname_width(reg) : 0, .found = -1};
	gfx_cmd_iter_t it = gfx_cmd_iter(stream->buf, stream->offset);
	gfx_cmd_view_t cmd;
	while (gfx_cmd_next(&it, &cmd)) {
		for (uint32_t i = 0; (flags & GFX_META_PRINT_COMMENTS) && i < compiler->map_count; i++) {
			const gfx_source_map_entry_t *m = &compiler->map[i];
			if (m->output_offset != cmd.offset)
				continue;
			const gfx_meta_op_t *src = gfx_meta_op_by_opcode(reg, m->input_opcode);
			if (src)
				sb_printf(&pr.sb, "# from %s @%u\n", src->name, m->input_offset);
			else
				sb_printf(&pr.sb, "# from opcode %u @%u\n", m->input_opcode, m->input_offset);
		}
		print_record(&pr, &cmd, stream->buf, stream->offset);
	}
	return finish(&pr, out, capacity, written, it.result.code);
}
