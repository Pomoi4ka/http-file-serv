#ifndef SV_H_
#define SV_H_

#include <stddef.h>
#include "sb.h"

typedef struct {
    const char *data;
    size_t count;
} sv;

#define SV_Fmt "%.*s"
#define SV_Arg(s) (int) (s).count, (s).data

sv sv_from_cstr(const char *);
sv sv_from_parts(const char *, size_t);
int sv_starts_with(sv, const char *);
int sv_starts_with_sv(sv this, sv that);
int sv_ends_with(sv, const char *);
int sv_ends_with_sv(sv this, sv that);
int sv_eq(sv, sv);
int sv_eq_cstr(sv, const char *);
sv sv_chop_by_cstr(sv *, const char *);
sv sv_chop(sv *this, size_t n);
int sv_find_cstr(sv this, const char *cstr);
sv sv_chop_by_delim(sv *, int delim);
sv sv_rchop_by_delim(sv *, int delim);
sv sv_trim_left(sv);
sv sv_trim_right(sv);
sv sv_trim(sv);
sv sv_strip_prefix(sv, const char *);
sv sv_from_sb(string_builder);

#endif
