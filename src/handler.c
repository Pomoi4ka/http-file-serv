#define _XOPEN_SOURCE 500

#include "handler.h"
#include "connection.h"
#include <stdlib.h>
#include <string.h>
#include <poll.h>

char *sv_to_cstr(sv this, struct handler *h)
{
    char *cstr = hmalloc(h, this.count + 1);
    memcpy(cstr, this.data, this.count);
    cstr[this.count] = 0;

    return cstr;
}

static void hbind(struct handler *handler, void *ptr)
{
    table_insert(&handler->as.task, TABLE_TASK_ALLOCS, &ptr);
}

static int hrelease(struct handler *handler, void *ptr)
{
    return table_delete(&handler->as.task, TABLE_TASK_ALLOCS, &ptr);
}

void *hmalloc(struct handler *handler, size_t size)
{
    void *ptr = malloc(size);
    hbind(handler, ptr);
    return ptr;
}

void *hrealloc(struct handler *handler, void *old, size_t new_size)
{
    void *new;
    long oldp = (long) old;
    if (old == NULL) return hmalloc(handler, new_size);

    new = realloc(old, new_size);
    if (new == old) return new;
    hrelease(handler, (void*)oldp);
    hbind(handler, new);
    return new;
}

void hfree(struct handler *handler, void *ptr)
{
    if (hrelease(handler, ptr) < 0) return;
    free(ptr);
}

void set_timeout(struct handler *handler, int msec)
{
    struct timespec ts;
    double sec;

    if (msec == -2) {
        memset(&handler->timeout, 0, sizeof(handler->timeout));
        return;
    }
    clock_gettime(CLOCK_MONOTONIC, &ts);

    if (msec == -1) {
        sec = ts.tv_sec + ts.tv_nsec/1e9 + handler->cons->timeout/1000.f;
    } else {
        sec = ts.tv_sec + ts.tv_nsec/1e9 + msec/1000.f;
    }

    handler->timeout.tv_sec = sec;
    handler->timeout.tv_nsec = (sec - (long)(sec))*1e9;
}

void yield(struct handler *handler)
{
    if (handler->pfd) handler->pfd->events = 0;
    handler->pfd = NULL;
    da_append(&handler->cons->yield_buffers[handler->cons->yield_buffer_index], handler);
    co_switch(handler->as.task.interup_ctx);
}
