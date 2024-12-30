#ifndef SV_H_
#define SV_H_

#include <stddef.h>

typedef struct {
    const char *data;
    size_t count;
} sv;

sv sv_from_cstr(const char *);
sv sv_from_parts(const char *, size_t);
int sv_starts_with(sv, const char *);
int sv_eq(sv, sv);

#endif
