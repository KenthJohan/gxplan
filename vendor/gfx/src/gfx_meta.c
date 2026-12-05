#include "gfx_meta_internal.h"

#include <string.h>

typedef enum {
	R_HEADER, R_PAD, R_INT, R_F32, R_HANDLE, R_DATA, R_ENUM, R_STRUCT
} resolved_kind_t;

typedef struct {
	resolved_kind_t kind;
	uint32_t        size; ///< Bytes of one element.
	bool            is_signed;
	int32_t         type; ///< Index of the enum or struct type.
} resolved_t;

static int32_t find_type(const gfx_meta_registry_t *reg, const char *name)
{
	for (uint32_t i = 0; i < reg->type_count; i++)
		if (!strcmp(reg->types[i].name, name))
			return (int32_t)i;
	return -1;
}

const gfx_meta_type_t *gfx_meta_type_by_name(const gfx_meta_registry_t *reg, const char *name)
{
	int32_t i = reg && name ? find_type(reg, name) : -1;
	return i < 0 ? NULL : &reg->types[i];
}

static bool resolve_scalar(const char *name, resolved_t *out)
{
	static const struct { const char *name; resolved_kind_t kind; uint32_t size; bool is_signed; } scalars[] = {
		{"u8", R_INT, 1, false}, {"u16", R_INT, 2, false}, {"u32", R_INT, 4, false},
		{"u64", R_INT, 8, false}, {"i32", R_INT, 4, true},
		{"f32", R_F32, 4, false}, {"handle", R_HANDLE, 4, false}, {"data", R_DATA, 4, false},
		{"header", R_HEADER, sizeof(gfx_cmd_header_t), false}, {"pad", R_PAD, 1, false}
	};
	for (uint32_t i = 0; i < sizeof(scalars) / sizeof(scalars[0]); i++) {
		if (!strcmp(scalars[i].name, name)) {
			*out = (resolved_t){scalars[i].kind, scalars[i].size, scalars[i].is_signed, -1};
			return true;
		}
	}
	return false;
}

static gfx_result_t resolve(const gfx_meta_registry_t *reg, const char *name, resolved_t *out)
{
	if (resolve_scalar(name, out))
		return GFX_OK;
	int32_t i = find_type(reg, name);
	if (i < 0)
		return GFX_ERROR_UNKNOWN_TYPE;
	const gfx_meta_type_t *t = &reg->types[i];
	*out = (resolved_t){t->kind == GFX_META_TYPE_ENUM ? R_ENUM : R_STRUCT, t->size, false, i};
	return GFX_OK;
}

gfx_result_t gfx_meta_init(gfx_meta_registry_t *reg)
{
	if (!reg || (reg->type_capacity && !reg->types) || (reg->op_capacity && !reg->ops) ||
	    (reg->program_capacity && !reg->program))
		return GFX_ERROR_INVALID_ARGUMENT;
	reg->type_count = reg->op_count = reg->program_count = 0;
	return GFX_OK;
}

gfx_result_t gfx_meta_register_enum(gfx_meta_registry_t *reg, const gfx_meta_enum_t *desc)
{
	resolved_t unused;
	if (!reg || !desc || !desc->name || !desc->values || !desc->count ||
	    (desc->size != 1 && desc->size != 2 && desc->size != 4))
		return GFX_ERROR_INVALID_ARGUMENT;
	for (uint32_t i = 0; i < desc->count; i++)
		if (!desc->values[i].name)
			return GFX_ERROR_INVALID_ARGUMENT;
	if (find_type(reg, desc->name) >= 0 || resolve_scalar(desc->name, &unused))
		return GFX_ERROR_INVALID_ARGUMENT;
	if (reg->type_count >= reg->type_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	reg->types[reg->type_count++] = (gfx_meta_type_t){
		.name = desc->name, .kind = GFX_META_TYPE_ENUM, .size = desc->size, .en = desc};
	return GFX_OK;
}

static gfx_result_t emit(gfx_meta_registry_t *reg, gfx_meta_pop_t op)
{
	if (reg->program_count >= reg->program_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	reg->program[reg->program_count++] = op;
	return GFX_OK;
}

static gfx_result_t emit_leaf(gfx_meta_registry_t *reg, const gfx_meta_field_t *f, const resolved_t *r)
{
	gfx_meta_pop_t op = {.size = (uint8_t)r->size, .off = f->offset};
	switch (r->kind) {
	case R_INT: op.kind = GFX_META_POP_INT; op.is_signed = r->is_signed; break;
	case R_F32: op.kind = GFX_META_POP_F32; break;
	case R_ENUM: op.kind = GFX_META_POP_ENUM; op.ref = reg->types[r->type].en; break;
	case R_HANDLE: op.kind = GFX_META_POP_HANDLE; op.ref = f->ref; break;
	default: op.kind = GFX_META_POP_DATA; break;
	}
	return emit(reg, op);
}

static gfx_result_t emit_inner_block(gfx_meta_registry_t *reg, const gfx_meta_type_t *inner, uint32_t offset)
{
	if (reg->program_count + inner->prog_count > reg->program_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	for (uint32_t i = 0; i < inner->prog_count; i++) {
		gfx_meta_pop_t op = reg->program[inner->prog_start + i];
		if (gfx_meta_pop_is_leaf(op.kind))
			op.off = (uint16_t)(op.off + offset);
		reg->program[reg->program_count++] = op;
	}
	return GFX_OK;
}

gfx_result_t gfx_meta_register_struct(gfx_meta_registry_t *reg, const gfx_meta_struct_t *desc)
{
	resolved_t scalar, res[GFX_META_MAX_FIELDS * 2];
	uint8_t covered[GFX_META_MAX_STRUCT_SIZE] = {0};
	if (!reg || !desc || !desc->name || (desc->field_count && !desc->fields))
		return GFX_ERROR_INVALID_ARGUMENT;
	if (!desc->size || desc->size > GFX_META_MAX_STRUCT_SIZE || desc->field_count > GFX_META_MAX_FIELDS * 2)
		return GFX_ERROR_INVALID_LAYOUT;
	if (find_type(reg, desc->name) >= 0 || resolve_scalar(desc->name, &scalar))
		return GFX_ERROR_INVALID_ARGUMENT;
	if (reg->type_count >= reg->type_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;

	uint32_t parsed = 0;
	bool has_header = false;
	for (uint32_t i = 0; i < desc->field_count; i++) {
		const gfx_meta_field_t *f = &desc->fields[i];
		gfx_result_t result;
		if (!f->type)
			return GFX_ERROR_INVALID_ARGUMENT;
		if ((result = resolve(reg, f->type, &res[i])) != GFX_OK)
			return result;
		uint32_t count = f->count ? f->count : 1;
		if (res[i].kind == R_HEADER) {
			if (f->offset != 0 || count != 1)
				return GFX_ERROR_INVALID_LAYOUT;
			has_header = true;
		} else if (res[i].kind != R_PAD) {
			if (!f->name || !*f->name)
				return GFX_ERROR_INVALID_ARGUMENT;
			for (uint32_t j = 0; j < i; j++)
				if (res[j].kind != R_HEADER && res[j].kind != R_PAD && !strcmp(desc->fields[j].name, f->name))
					return GFX_ERROR_INVALID_ARGUMENT;
			if (++parsed > GFX_META_MAX_FIELDS || (res[i].kind == R_HANDLE && !f->ref))
				return GFX_ERROR_INVALID_ARGUMENT;
			if (res[i].kind == R_DATA && f->ref) {
				int32_t elem = find_type(reg, f->ref);
				if (elem < 0 || reg->types[elem].kind != GFX_META_TYPE_STRUCT)
					return GFX_ERROR_UNKNOWN_TYPE;
				const gfx_meta_type_t *et = &reg->types[elem];
				for (uint32_t k = 0; k < et->prog_count; k++)
					if (reg->program[et->prog_start + k].kind == GFX_META_POP_DATA)
						return GFX_ERROR_INVALID_LAYOUT; // payload elements are built in shared scratch
			}
		}
		uint32_t bytes = res[i].size * count;
		if ((uint32_t)f->offset + bytes > desc->size)
			return GFX_ERROR_INVALID_LAYOUT;
		for (uint32_t b = f->offset; b < f->offset + bytes; b++) {
			if (covered[b])
				return GFX_ERROR_INVALID_LAYOUT;
			covered[b] = 1;
		}
	}
	for (uint32_t b = 0; b < desc->size; b++)
		if (!covered[b])
			return GFX_ERROR_INVALID_LAYOUT;

	uint32_t start = reg->program_count;
	gfx_result_t result = emit(reg, (gfx_meta_pop_t){.kind = GFX_META_POP_STRUCT, .a = parsed, .name = desc->name});
	uint32_t key_slot = start + 1;
	for (uint32_t i = 0; i < desc->field_count && result == GFX_OK; i++) {
		if (res[i].kind != R_HEADER && res[i].kind != R_PAD)
			result = emit(reg, (gfx_meta_pop_t){.kind = GFX_META_POP_KEY, .name = desc->fields[i].name});
	}
	for (uint32_t i = 0; i < desc->field_count && result == GFX_OK; i++) {
		const gfx_meta_field_t *f = &desc->fields[i];
		if (res[i].kind == R_HEADER || res[i].kind == R_PAD)
			continue;
		reg->program[key_slot++].a = reg->program_count - start;
		if (f->count > 1)
			result = emit(reg, (gfx_meta_pop_t){.kind = GFX_META_POP_REPEAT, .a = f->count, .b = res[i].size});
		if (result != GFX_OK)
			break;
		if (res[i].kind == R_STRUCT)
			result = emit_inner_block(reg, &reg->types[res[i].type], f->offset);
		else {
			result = emit_leaf(reg, f, &res[i]);
			if (result == GFX_OK && res[i].kind == R_DATA)
				reg->program[reg->program_count - 1].a = f->ref ? (uint32_t)find_type(reg, f->ref) + 1 : 0;
		}
	}
	if (result != GFX_OK) {
		reg->program_count = start;
		return result;
	}
	reg->program[start].b = reg->program_count - start;
	reg->types[reg->type_count++] = (gfx_meta_type_t){
		.name = desc->name, .kind = GFX_META_TYPE_STRUCT, .has_header = has_header, .size = desc->size,
		.prog_start = start, .prog_count = reg->program_count - start};
	return GFX_OK;
}

gfx_result_t gfx_meta_register_op(gfx_meta_registry_t *reg, uint16_t opcode, const char *name, const char *struct_name)
{
	int32_t type = -1;
	if (!reg || !name || !*name)
		return GFX_ERROR_INVALID_ARGUMENT;
	if (struct_name) {
		type = find_type(reg, struct_name);
		if (type < 0 || reg->types[type].kind != GFX_META_TYPE_STRUCT)
			return GFX_ERROR_UNKNOWN_TYPE;
		if (!reg->types[type].has_header)
			return GFX_ERROR_INVALID_LAYOUT;
	}
	if (gfx_meta_op_by_opcode(reg, opcode) || gfx_meta_op_by_name(reg, name))
		return GFX_ERROR_INVALID_ARGUMENT;
	if (reg->op_count >= reg->op_capacity)
		return GFX_ERROR_CAPACITY_EXCEEDED;
	reg->ops[reg->op_count++] = (gfx_meta_op_t){opcode, name, type};
	return GFX_OK;
}

const gfx_meta_op_t *gfx_meta_op_by_opcode(const gfx_meta_registry_t *reg, uint16_t opcode)
{
	for (uint32_t i = 0; reg && i < reg->op_count; i++)
		if (reg->ops[i].opcode == opcode)
			return &reg->ops[i];
	return NULL;
}

const gfx_meta_op_t *gfx_meta_op_by_name(const gfx_meta_registry_t *reg, const char *name)
{
	for (uint32_t i = 0; reg && name && i < reg->op_count; i++)
		if (!strcmp(reg->ops[i].name, name))
			return &reg->ops[i];
	return NULL;
}

uint32_t gfx_meta_op_count(const gfx_meta_registry_t *reg)
{
	return reg ? reg->op_count : 0;
}

const gfx_meta_op_t *gfx_meta_op_at(const gfx_meta_registry_t *reg, uint32_t index)
{
	return reg && index < reg->op_count ? &reg->ops[index] : NULL;
}
