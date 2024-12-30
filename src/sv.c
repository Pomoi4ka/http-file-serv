#include "sv.h"

#include <string.h>

sv sv_from_cstr(const char *cstr)
{
    sv _sv;
    _sv.data = cstr;
    _sv.count = strlen(cstr);
    return _sv;
}

int sv_starts_with(sv this, const char *cstr)
{
    size_t n = strlen(cstr);
    size_t i;
    if (this.count < n) return 0;
    for (i = 0; i < n; ++i) {
        if (cstr[i] != this.data[i]) return 0;
    }

    return 1;
}

int sv_eq(sv s1, sv s2)
{
    size_t i;
    if (s1.count != s2.count) return 0;
    for (i = 0; i < s1.count; ++i) {
        if (s1.data[i] != s2.data[i]) return 0;
    }

    return 1;
}

sv sv_from_parts(const char *data, size_t count)
{
    sv this;
    this.data = data;
    this.count = count;
    return this;
}
