#include "sv.h"

#include <string.h>
#include <ctype.h>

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

int sv_starts_with_sv(sv this, sv that)
{
    size_t i;
    if (this.count < that.count) return 0;
    for (i = 0; i < that.count; ++i) {
        if (that.data[i] != this.data[i]) return 0;
    }

    return 1;
}

int sv_ends_with(sv this, const char *suffix)
{
    size_t n = strlen(suffix), i;
    if (n > this.count) return 0;

    for (i = 0; i < n; ++i) {
        if (this.data[this.count - n + i] != suffix[i]) return 0;
    }

    return 1;
}

int sv_ends_with_sv(sv this, sv suffix)
{
    size_t i;
    if (suffix.count > this.count) return 0;

    for (i = 0; i < suffix.count; ++i) {
        if (this.data[this.count - suffix.count + i] != suffix.data[i]) return 0;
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

int sv_find_cstr(sv this, const char *cstr)
{
    size_t clen = strlen(cstr), i = 0;
    if (clen > this.count) return -1;

    while (i < this.count && !sv_starts_with_sv(this, sv_from_parts(cstr, clen))) {
        sv_chop(&this, 1);
        i++;
    }

    return sv_starts_with_sv(this, sv_from_parts(cstr, clen)) ? (int) i : -1;
}

sv sv_chop(sv *this, size_t n)
{
    sv chopped;
    if (n > this->count) n = this->count;

    chopped.data = this->data;
    chopped.count = n;
    this->data += n;
    this->count -= n;

    return chopped;
}

sv sv_chop_by_cstr(sv *this, const char *cstr)
{
    int n = sv_find_cstr(*this, cstr);
    return sv_chop(this, n == -1 ? (int) this->count : n);
}

sv sv_chop_by_delim(sv *this, int delim)
{
    size_t i = 0;

    while (i < this->count && this->data[i] != delim) {
        i++;
    }

    return sv_chop(this, i);
}

sv sv_trim_left(sv this)
{
    size_t i = 0;

    while (i < this.count && isspace(this.data[i])) {
        i++;
    }

    return sv_chop(&this, i), this;
}

sv sv_trim_right(sv this)
{
    long i = this.count - 1;

    while (i >= 0 && isspace(this.data[i])) {
        i--;
    }

    return sv_chop(&this, i + 1);
}

sv sv_trim(sv this)
{
    return sv_trim_right(sv_trim_left(this));
}

int sv_eq_cstr(sv this, const char *cstr)
{
    size_t i;
    for (i = 0; i < this.count && *cstr; ++i) {
        if (*cstr++ != this.data[i]) return 0;
    }

    return *cstr == 0 && i == this.count;
}

sv sv_strip_prefix(sv this, const char *prefix)
{
    if (!sv_starts_with(this, prefix)) return this;

    sv_chop(&this, strlen(prefix));
    return this;
}

sv sv_rchop_by_delim(sv *this, int delim)
{
    sv chopped, result;
    size_t i = 0;

    while (i < this->count && this->data[this->count - i - 1] != delim) {
        i++;
    }

    chopped = sv_chop(this, this->count - i);
    result = *this;
    *this = chopped;

    return result;
}

sv sv_from_sb(string_builder sb)
{
    sv this;
    this.data = sb.items;
    this.count = sb.count;
    return this;
}
