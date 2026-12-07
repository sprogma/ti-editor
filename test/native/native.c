#include <api.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>

#define STB_DS_IMPLEMENTATION
#include "..\..\external\stb_ds.h"

#ifdef _WIN32
    #define API __declspec(dllexport)
#else
    #define API
#endif

#define AnchorBegin 1
#define AnchorEnd 2
#define AbobaOpType 0xAB0BA
#define TextOpType 179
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

void aboba_destory(void *ptr_data) {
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
    .destroy = aboba_destory,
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
    if (l >= r || l < 0 || r < 0) {
        return 0;
    }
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
    memcpy(out, self, strlen(self));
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

void text_destory(void *ptr_data) {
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
    .destroy = text_destory,
    .global_state = NULL,
};

static void get_data_req(OperationId op_id, Range *rg, ReferenceSegment **res_arr) {
    Operation op;
    i32 res = fiber_get_operation(op_id, &op);
    assert(res == GET_OPERATION_SUCCESS);
    const IOperation* iop = get_operation_type(op.type);
    assert(iop);

    RangeTask tmp[8];
    RangeTask *result = tmp;
    u64 count = iop->decompose(op.self, rg, tmp, sizeof(tmp)/sizeof(*tmp));
    if (count > 8) {
        RangeTask *big_tmp = malloc(sizeof(*big_tmp) * count);
        u64 new_count = iop->decompose(op.self, rg, tmp, count);
        assert(new_count == count);
        result = big_tmp;
    }

    for (u64 i = 0; i < count; ++i) {
        if (result[i].op == InvalidOperation) {
            ReferenceSegment item = {
                .op = op_id,
                .seg = result[i].seg,
            };
            arrput(*res_arr, item);
        } else {
            get_data_req(result[i].op, &result[i].ref.range, res_arr);
        }
    }

    if (result != tmp) {
        free(result);
    }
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

    printf("GETTING TEXT FOR : OP=%lld RANGE: %lld %lld : %lld %lld\n", op_id, rng.l.anchor, rng.l.offset, rng.r.anchor, rng.r.offset);
    ReferenceSegment *res_arr = NULL;
    get_data_req(op_id, &rng, &res_arr);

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
    info->version = (Version){2, 1, 0, 0};

    add_operation_type(AbobaOpType, &aboba_operation);
    add_operation_type(TextOpType, &text_operation);
    add_statistic_type(GetTextStatType, &get_text_stat);
    add_statistic_type(ResolveAnchorStatType, &resolve_anchor_stat);
    return 0;
}
