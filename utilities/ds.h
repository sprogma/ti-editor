#ifndef DS_H
#define DS_H

#include <stb_ds.h>

#ifdef max
#undef max
#endif
#ifdef min
#undef min
#endif
#define max(a, b) ({            \
    __typeof__(a) _a = (a);     \
    __typeof__(b) _b = (b);     \
    _a > _b ? _a : _b;          \
})

#define min(a, b) ({            \
    __typeof__(a) _a = (a);     \
    __typeof__(b) _b = (b);     \
    _a < _b ? _a : _b;          \
})

#define ARRLEN(arr) ( \
    sizeof(arr) / sizeof((arr)[0]) + \
    sizeof(struct { \
        _Static_assert( \
            !__builtin_types_compatible_p(__typeof__(arr), __typeof__(&(arr)[0])), \
            "ARRLEN: expected a static array, not a pointer" \
        ); \
        int _; \
    }) * 0 \
)

    

#endif // DS_H
