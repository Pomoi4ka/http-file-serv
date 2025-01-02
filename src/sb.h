#ifndef SB_H_
#define SB_H_
#include <stddef.h>

typedef struct {
    char *items;
    size_t count;
    size_t capacity;
} string_builder;

#include "da.h"
#include "sv.h"

#define sb_append_cstr(sb, cstr) sb_append_sv(sb, sv_from_cstr(cstr))
#define sb_append_sv(sb, s) da_append_many(sb, (s).data, (s).count)

#endif
