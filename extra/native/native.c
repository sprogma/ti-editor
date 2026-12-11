#include <api.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>

#define STB_DS_IMPLEMENTATION
#include "..\..\deps\stb_ds.h"

#ifdef _WIN32
    #define API __declspec(dllexport)
#else
    #define API
#endif

#define AnchorBegin 1
#define AnchorEnd 2
#define AbobaOpType 0xAB0BA
#define TextOpType 179
#define AddAnchorOpType 57
#define AddTextOpType 58
#define GetTextStatType 0xBAD
#define ResolveAnchorStatType 0xF00D

typedef void AbobaOp;

i64 aboba_resolve_anchor(void *ptr_data, AnchorId base, AnchorId request) {
    AbobaOp *self = ptr_data;
    if (base == request) {
        return 0;
    } else {
        return base == AnchorBegin ? 5 : -5;
    }
}

i64 aboba_get_pos(Position pos) {
    if (pos.anchor == AnchorBegin) {
        return pos.offset;
    }
    if (pos.anchor == AnchorEnd) {
        return 5 + pos.offset;
    }
    return -1;
}

u64 aboba_decompose(void *ptr_data, const Range *range, RangeTask *items, u64 max_items) {
    AbobaOp *self = ptr_data;
    assert(max_items > 0);
    i64 l = aboba_get_pos(range->l), r = aboba_get_pos(range->r);
    if (l >= r || l < 0 || r < 0) {
        return 0;
    }
    items[0].op = InvalidOperation;
    items[0].seg.data = ((const byte *)"aboba") + l;
    items[0].seg.size = r - l;
    return 1;
}

void aboba_unref(void *ptr_data, Segment *segments, u64 count) {
    AbobaOp *self = ptr_data;
    (void)self;
}

u64 aboba_get_deps(void *ptr_data, OperationId *parents, u64 max_count) {
    AbobaOp *self = ptr_data;
    (void)self;
    return 0;
}

u64 aboba_serialize(void *ptr_data, byte *out, u64 max_size) {
    AbobaOp *self = ptr_data;
    (void)self;
    return 0;
}

void aboba_deserialize(Operation *out, byte *data, u64 size) {
    out->type = AbobaOpType;
}

void aboba_create(Operation *out, void *args, u64 args_size) {
    out->type = AbobaOpType;
}

void aboba_destroy(void *ptr_data) {
    AbobaOp *self = ptr_data;
    (void)self;
}

IOperation aboba_operation = {
    .module = 0xAB0BA,
    .resolve_anchor = aboba_resolve_anchor,
    .decompose = aboba_decompose,
    .unref = aboba_unref,
    .get_deps = aboba_get_deps,
    .serialize = aboba_serialize,
    .deserialize = aboba_deserialize,
    .create = aboba_create,
    .destroy = aboba_destroy,
    .global_state = NULL,
};









typedef void TextOp;

i64 text_resolve_anchor(void *ptr_data, AnchorId base, AnchorId request) {
    TextOp *self = ptr_data;
    if (base == request) {
        return 0;
    } else {
        return base == AnchorBegin ? strlen(self) : -strlen(self);
    }
}

i64 text_get_pos(TextOp *self, Position pos) {
    if (pos.anchor == AnchorBegin) {
        return pos.offset;
    }
    if (pos.anchor == AnchorEnd) {
        return strlen(self) + pos.offset;
    }
    return -1;
}

u64 text_decompose(void *ptr_data, const Range *range, RangeTask *items, u64 max_items) {
    TextOp *self = ptr_data;
    assert(max_items > 0);
    i64 l = text_get_pos(self, range->l), r = text_get_pos(self, range->r);
    u64 max_len = strlen(self);
    if (l >= r || l >= max_len || r < 0) {
        return 0;
    }
    if (r > max_len) { r = max_len; }
    if (l < 0) { l = 0; }
    items[0].op = InvalidOperation;
    items[0].seg.data = ((const byte *)(self)) + l;
    items[0].seg.size = r - l;
    return 1;
}

void text_unref(void *ptr_data, Segment *segments, u64 count) {
    TextOp *self = ptr_data;
    (void)self;
}

u64 text_get_deps(void *ptr_data, OperationId *parents, u64 max_count) {
    TextOp *self = ptr_data;
    (void)self;
    return 0;
}

u64 text_serialize(void *ptr_data, byte *out, u64 max_size) {
    TextOp *self = ptr_data;
    if (strlen(self) <= max_size) {
        memcpy(out, self, strlen(self));
    }
    return strlen(self);
}

void text_deserialize(Operation *out, byte *data, u64 size) {
    out->type = TextOpType;
    out->self = malloc(size + 1);
    memcpy(out->self, data, size);
    ((byte *)out->self)[size] = 0;
}

void text_create(Operation *out, void *args, u64 args_size) {
    out->type = TextOpType;
    out->self = malloc(args_size + 1);
    memcpy(out->self, args, args_size);
    ((byte *)out->self)[args_size] = 0;
}

void text_destroy(void *ptr_data) {
    TextOp *self = ptr_data;
    free(self);
}

IOperation text_operation = {
    .module = 0xAB0BA,
    .resolve_anchor = text_resolve_anchor,
    .decompose = text_decompose,
    .unref = text_unref,
    .get_deps = text_get_deps,
    .serialize = text_serialize,
    .deserialize = text_deserialize,
    .create = text_create,
    .destroy = text_destroy,
    .global_state = NULL,
};






typedef struct {
    OperationId base;
    AnchorId base_anchor;
    i64 base_offset;
    AnchorId new_anchor;
} AddAnchorArgs;

typedef struct {
    AnchorId anchor;
    OperationId base;
    AnchorId base_anchor;
    i64 base_offset;
} AddAnchorOpBase;

typedef struct {
    AddAnchorOpBase;

    // useful cache
    const IOperation *base_iop;
    Operation base_op;
} AddAnchorOp;

void add_anchor_fill_cache(AddAnchorOp *self) {
    if (self->base_iop == NULL) {
        i32 res = fiber_get_operation(self->base, &self->base_op);
        assert(res == GET_OPERATION_SUCCESS);
        self->base_iop = get_operation_type(self->base_op.type);
        assert(self->base_iop);
    }
}

i64 add_anchor_resolve_anchor(void *ptr_data, AnchorId base, AnchorId request) {
    // TODO: add caching of queries
    if (base == request) {
        return 0;
    }

    AddAnchorOp *self = ptr_data;
    add_anchor_fill_cache(self);

    if (request == self->anchor) {
        i64 dist = 0;
        if (base != self->base_anchor) {
            dist = self->base_iop->resolve_anchor(self->base_op.self, base, self->base_anchor);
        }
        return dist + self->base_offset;
    }

    if (base == self->anchor) {
        i64 dist = 0;
        if (request != self->base_anchor) {
            dist = self->base_iop->resolve_anchor(self->base_op.self, self->base_anchor, request);
        }
        return dist - self->base_offset;
    }

    return self->base_iop->resolve_anchor(self->base_op.self, base, request);
}


void add_anchor_resolve_pos(AddAnchorOp *self, Position *pos) {
    if (pos->anchor == self->anchor) {
        pos->anchor = self->base_anchor;
        pos->offset += self->base_offset;
    }
}

u64 add_anchor_decompose(void *ptr_data, const Range *range, RangeTask *items, u64 max_items) {
    AddAnchorOp *self = ptr_data;

    Range new_range = *range;
    add_anchor_resolve_pos(self, &new_range.l);
    add_anchor_resolve_pos(self, &new_range.r);

    add_anchor_fill_cache(self);
    return self->base_iop->decompose(self->base_op.self, &new_range, items, max_items);
}

void add_anchor_unref(void *ptr_data, Segment *segments, u64 count) {
    AddAnchorOp *self = ptr_data;
    (void)self;
}

u64 add_anchor_get_deps(void *ptr_data, OperationId *parents, u64 max_count) {
    AddAnchorOp *self = ptr_data;

    if (max_count >= 1) {
        parents[0] = self->base;
    }
    return 1;
}

u64 add_anchor_serialize(void *ptr_data, byte *out, u64 max_size) {
    AddAnchorOp *self = ptr_data;

    if (max_size >= sizeof(AddAnchorOpBase)) {
        memcpy(out, self, sizeof(AddAnchorOpBase));
    }
    return sizeof(AddAnchorOpBase);
}

void add_anchor_deserialize(Operation *out, byte *data, u64 size) {
    out->type = AddAnchorOpType;
    AddAnchorOp *self = malloc(sizeof(*self));
    out->self = self;

    memcpy(self, data, size);
    self->base_op.type = 0;
    self->base_op.self = NULL;
    self->base_iop = NULL;
}

void add_anchor_create(Operation *out, void *void_args, u64 args_size) {
    out->type = AddAnchorOpType;
    AddAnchorOp *self = malloc(sizeof(*self));
    out->self = self;

    AddAnchorArgs *args = void_args;
    self->base = args->base;
    self->base_anchor = args->base_anchor;
    self->base_offset = args->base_offset;
    self->anchor = args->new_anchor;

    self->base_op.type = 0;
    self->base_op.self = NULL;
    self->base_iop = NULL;
}

void add_anchor_destroy(void *ptr_data) {
    AddAnchorOp *self = ptr_data;
    free(self);
}

IOperation add_anchor_operation = {
    .module = 0xAB0BA,
    .resolve_anchor = add_anchor_resolve_anchor,
    .decompose = add_anchor_decompose,
    .unref = add_anchor_unref,
    .get_deps = add_anchor_get_deps,
    .serialize = add_anchor_serialize,
    .deserialize = add_anchor_deserialize,
    .create = add_anchor_create,
    .destroy = add_anchor_destroy,
    .global_state = NULL,
};






typedef struct {
    OperationId base;
    AnchorId base_anchor;
    i64 base_offset;
    const byte data[];
} AddTextArgs;

typedef struct {
    OperationId base;
    AnchorId base_anchor;
    i64 base_offset;
    u64 size;
} AddTextOpBase;

typedef struct {
    AddTextOpBase;

    // useful cache
    const IOperation *base_iop;
    Operation base_op;

    // data
    const byte data[];
} AddTextOp;

void add_text_fill_cache(AddTextOp *self) {
    if (self->base_iop == NULL) {
        i32 res = fiber_get_operation(self->base, &self->base_op);
        assert(res == GET_OPERATION_SUCCESS);
        self->base_iop = get_operation_type(self->base_op.type);
        assert(self->base_iop);
    }
}

i64 add_text_resolve_pos(AddTextOp *self, Position pos) {
    i64 anchor_rel = (pos.anchor == self->base_anchor)
        ? -self->base_offset
        : self->base_iop->resolve_anchor(self->base_op.self, self->base_anchor, pos.anchor) - self->base_offset;
    // move from insertion
    if (anchor_rel > 0) {
        anchor_rel += (i64)self->size;
    }
    // result domain
    return anchor_rel + pos.offset;
}

i64 add_text_resolve_anchor(void *ptr_data, AnchorId base, AnchorId request) {
    if (base == request) {
        return 0;
    }

    AddTextOp *self = ptr_data;
    add_text_fill_cache(self);

    i64 b = add_text_resolve_pos(self, (Position){base, 0});
    i64 r = add_text_resolve_pos(self, (Position){request, 0});
    return r - b;
}

u64 add_text_decompose(void *ptr_data, const Range *range, RangeTask *items, u64 max_items) {
    AddTextOp *self = ptr_data;
    add_text_fill_cache(self);

    i64 l = add_text_resolve_pos(self, range->l);
    i64 r = add_text_resolve_pos(self, range->r);
    if (l >= r) {
        return 0;
    }

    u64 count = 0;

    // before
    if (l < 0 && count < max_items) {
        items[count].ref = (ReferenceRange){
            .op = self->base,
            .range = {
                .l = range->l,
                .r = (r < 0) ? range->r : (Position){self->base_anchor, self->base_offset},
            },
        };
        count++;
    }

    // inserted
    i64 ins_l = l > 0 ? l : 0;
    i64 ins_r = r < (i64)self->size ? r : (i64)self->size;
    if (ins_l < ins_r && count < max_items) {
        items[count].op = InvalidOperation;
        items[count].seg.data = self->data + ins_l;
        items[count].seg.size = ins_r - ins_l;
        count++;
    }

    // after
    if (r > (i64)self->size && count < max_items) {
        items[count].ref = (ReferenceRange){
            .op = self->base,
            .range = {
                .l = (l > (i64)self->size)
                         ? (Position){self->base_anchor, self->base_offset + l - self->size}
                         : (Position){self->base_anchor, self->base_offset},
                .r = {self->base_anchor, self->base_offset + r - self->size},
            },
        };
        count++;
    }

    return count;
}


void add_text_unref(void *ptr_data, Segment *segments, u64 count) {
    AddTextOp *self = ptr_data;
    (void)self;
}

u64 add_text_get_deps(void *ptr_data, OperationId *parents, u64 max_count) {
    AddTextOp *self = ptr_data;

    if (max_count >= 1) {
        parents[0] = self->base;
    }
    return 1;
}

u64 add_text_serialize(void *ptr_data, byte *out, u64 max_size) {
    AddTextOp *self = ptr_data;
    u64 total_size = sizeof(AddTextOpBase) + self->size;

    if (max_size >= total_size) {
        memcpy(out, self, sizeof(AddTextOpBase));
        memcpy(out + sizeof(AddTextOpBase), self->data, self->size);
    }
    return total_size;
}

void add_text_deserialize(Operation *out, byte *data, u64 size) {
    AddTextOpBase *header = (AddTextOpBase *)data;
    assert(size == sizeof(AddTextOpBase) + header->size);

    out->type = AddTextOpType;
    AddTextOp *self = malloc(sizeof(AddTextOp) + header->size);
    out->self = self;

    memcpy(self, header, sizeof(AddTextOpBase));
    memcpy((byte *)self->data, data + sizeof(AddTextOpBase), header->size);

    self->base_op.type = 0;
    self->base_op.self = NULL;
    self->base_iop = NULL;
}

void add_text_create(Operation *out, void *void_args, u64 args_size) {
    AddTextArgs *args = void_args;

    u64 string_size = args_size - sizeof(AddTextArgs);

    out->type = AddTextOpType;
    AddTextOp *self = malloc(sizeof(AddTextOp) + string_size);
    out->self = self;

    self->base = args->base;
    self->base_anchor = args->base_anchor;
    self->base_offset = args->base_offset;
    self->size = string_size;

    memcpy((byte *)self->data, args->data, string_size);

    self->base_op.type = 0;
    self->base_op.self = NULL;
    self->base_iop = NULL;
}


void add_text_destroy(void *ptr_data) {
    AddTextOp *self = ptr_data;
    free(self);
}

IOperation add_text_operation = {
    .module = 0xAB0BA,
    .resolve_anchor = add_text_resolve_anchor,
    .decompose = add_text_decompose,
    .unref = add_text_unref,
    .get_deps = add_text_get_deps,
    .serialize = add_text_serialize,
    .deserialize = add_text_deserialize,
    .create = add_text_create,
    .destroy = add_text_destroy,
    .global_state = NULL,
};


STRUCT (ReqTask) {
    OperationId op_id;
    union {
        Range rg;
        Segment seg;
    };
    OperationId parent_op;
};

static void get_data_impl(OperationId init_op_id, Range *init_rg, ReferenceSegment **res_arr) {
    ReqTask *stack = NULL;
    ReqTask initial = { .op_id = init_op_id, .rg = *init_rg };
    arrput(stack, initial);

    while (arrlen(stack) > 0) {
        ReqTask curr = arrpop(stack);

        if (curr.op_id == InvalidOperation) {
            ReferenceSegment item = {
                .op = curr.parent_op,
                .seg = curr.seg,
            };
            arrput(*res_arr, item);
            continue;
        }

        Operation op;
        i32 res = fiber_get_operation(curr.op_id, &op);
        assert(res == GET_OPERATION_SUCCESS);
        const IOperation* iop = get_operation_type(op.type);
        assert(iop);

        RangeTask tmp[8];
        RangeTask *result = tmp;
        u64 count = iop->decompose(op.self, &curr.rg, tmp, sizeof(tmp) / sizeof(*tmp));

        if (count > 8) {
            RangeTask *big_tmp = malloc(sizeof(*big_tmp) * count);
            u64 new_count = iop->decompose(op.self, &curr.rg, big_tmp, count);
            assert(new_count == count);
            result = big_tmp;
        }

        for (u64 i = count; i > 0; --i) {
            u64 idx = i - 1;
            if (result[idx].op == InvalidOperation) {
                ReqTask leaf = {
                    .op_id = InvalidOperation,
                    .parent_op = curr.op_id,
                    .seg = result[idx].seg,
                };
                arrput(stack, leaf);
            } else {
                ReqTask next = {
                    .op_id = result[idx].op,
                    .rg = result[idx].ref.range,
                };
                arrput(stack, next);
            }
        }

        if (result != tmp) {
            free(result);
        }
    }

    arrfree(stack);
}



STRUCT (GetTextArgs) {
    OperationId op;
    Range range;
};

STRUCT (GetTextStat) {
    i64 data_count;
    ReferenceSegment data[];
};

Stat *get_text_calc(void *void_args, u64 args_size) {
    GetTextArgs *args = void_args;

    OperationId op_id = args->op;
    Range rng = args->range;

    ReferenceSegment *res_arr = NULL;
    get_data_impl(op_id, &rng, &res_arr);

    GetTextStat *res = malloc(sizeof(*res) + sizeof(*res->data) * arrlen(res_arr));
    res->data_count = arrlen(res_arr);
    memcpy(res->data, res_arr, sizeof(*res->data) * res->data_count);

    arrfree(res_arr);
    return res;
}

u64 get_text_serialize(Stat *g_stat, byte *out, u64 max_size) {
    GetTextStat *stat = g_stat;

    u64 total_size = 0;
    for (i64 i = 0; i < stat->data_count; ++i) {
        total_size += stat->data[i].seg.size;
    }

    if (total_size <= max_size) {
        for (i64 i = 0; i < stat->data_count; ++i) {
            memcpy(out, stat->data[i].seg.data, stat->data[i].seg.size);
            out += stat->data[i].seg.size;
        }
    }

    return total_size;
}

Stat *get_text_deserialize(byte *data, u64 size) {
    GetTextStat *stat = malloc(sizeof(*stat) + sizeof(*stat->data) * 1);
    stat->data_count = 1;
    stat->data[0].op = InvalidOperation;
    stat->data[0].seg.data = malloc(size);
    stat->data[0].seg.size = size;
    memcpy((byte *)stat->data[0].seg.data, data, size);

    return stat;
}

void get_text_unref(Stat **stats, u64 count) {
    for (u64 i = 0; i < count; ++i) {
        GetTextStat *stat = stats[i];
        assert(stat);
        for (u64 t = 0; t < stat->data_count; ++t) {
            if (stat->data[t].op != InvalidOperation) {
                Operation op;
                i64 res = get_operation(stat->data[t].op, &op);

                // if this was remote operation we couldn't get this segment
                assert(res == GET_OPERATION_SUCCESS);

                const IOperation *iop = get_operation_type(op.type);
                assert(iop);
                iop->unref(op.self, &stat->data[t].seg, 1);
            } else {
                // deserialized value
                free((byte *)stat->data[t].seg.data);
            }
        }
        free(stat);
    }
}

IStatistic get_text_stat = {
    .module = 0xAB0BA,
    .calc = get_text_calc,
    .unref = get_text_unref,
    .serialize = get_text_serialize,
    .deserialize = get_text_deserialize,
    .global_state = NULL,
};




STRUCT (ResolveAnchorArgs) {
    OperationId op;
    AnchorId base;
    AnchorId request;
};

Stat *resolve_anchor_calc(void *void_args, u64 args_size) {
    ResolveAnchorArgs *args = void_args;

    Operation op;
    i64 res = fiber_get_operation(args->op, &op);
    assert(res == GET_OPERATION_SUCCESS);

    const  IOperation *iop = get_operation_type(op.type);
    assert(iop);

    return (Stat *)iop->resolve_anchor(op.self, args->base, args->request);
}

u64 resolve_anchor_serialize(Stat *stat, byte *out, u64 max_size) {
    if (max_size >= 8) {
        memcpy(out, &stat, 8);
    }
    return 8;
}

Stat *resolve_anchor_deserialize(byte *data, u64 size) {
    i64 offset;
    memcpy(&offset, data, 8);
    return (Stat *)offset;
}

void resolve_anchor_unref(Stat **, u64) { }

IStatistic resolve_anchor_stat = {
    .module = 0xAB0BA,
    .calc = resolve_anchor_calc,
    .unref = resolve_anchor_unref,
    .serialize = resolve_anchor_serialize,
    .deserialize = resolve_anchor_deserialize,
    .global_state = NULL,
};


API i64 load_module(Module *info) {
    info->id = 0xAB0BA;
    info->name = "aboba module I";
    info->version = (Version){3, 0, 1, 0};

    add_operation_type(AbobaOpType, &aboba_operation);
    add_operation_type(TextOpType, &text_operation);
    add_operation_type(AddAnchorOpType, &add_anchor_operation);
    add_operation_type(AddTextOpType, &add_text_operation);
    add_statistic_type(GetTextStatType, &get_text_stat);
    add_statistic_type(ResolveAnchorStatType, &resolve_anchor_stat);
    return 0;
}
