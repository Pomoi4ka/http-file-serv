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

#define DA_REALLOC realloc

#endif
