#ifndef DA_H_
#define DA_H_

#include <assert.h>

#define da_append(da, x)                                                \
    do {                                                                \
        if ((da)->count >= (da)->capacity) {                            \
            (da)->capacity = (da)->capacity ? (da)->capacity*2 : 1;     \
            (da)->items = DA_REALLOC((da)->items, sizeof(*(da)->items)*(da)->capacity); \
            assert((da)->items && "Realloc failed");                    \
        }                                                               \
        (da)->items[(da)->count++] = x;                                 \
    } while (0)

#define da_append_many(da, xs, cnt)                                     \
    do {                                                                \
        assert(sizeof(*xs) == sizeof (*(da)->items));                   \
        while ((da)->count + cnt >= (da)->capacity) {                   \
            (da)->capacity = (da)->capacity ? (da)->capacity*2 : 1;     \
            (da)->items = DA_REALLOC((da)->items, sizeof(*(da)->items)*(da)->capacity); \
            assert((da)->items && "Realloc failed");                    \
        }                                                               \
        memcpy(&(da)->items[(da)->count], xs, (cnt)*sizeof(*(xs)));     \
        (da)->count += cnt;                                             \
    } while (0)

#define DA_REALLOC realloc

#endif
