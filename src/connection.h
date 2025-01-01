#ifndef CONNECTION_H_
#define CONNECTION_H_

#include <libco.h>
#include <openssl/ssl.h>
#include <time.h>

#include "rb-tree.h"
#include "da.h"

#define Map(k, v) RBTree /* Purely documentation macro */
#define Set(t) RBTree /* Purely documentation macro */

struct polls {
    struct pollfd *items;
    size_t count;
    size_t capacity;
};

struct handlers {
    struct handler **items;
    size_t count;
    size_t capacity;
};

struct connections {
    int halt_server;
    int timeout;
    struct polls polls;
    struct handlers handlers_to_remove;
    Map(struct timespec, struct handler*) timed;
    Map(int fd, struct handler) handlers;
    SSL_CTX *ctx;
};

enum handler_type {
    HT_ROUTINE,
    HT_TASK
};

struct task {
    struct handler **handler;
    cothread_t exec_ctx;
    cothread_t interup_ctx;
    SSL *ssl;
    Set(void*) allocs;
};

struct handler {
    enum handler_type type;
    int fd;
    struct connections *cons;
    struct pollfd *pfd;
    struct timespec timeout;
    union {
        void (*routine)(struct handler *hnd);
        struct task task;
    } as;
};

cothread_t connection_task_new(struct handler ***);
void remove_handler(struct handler *);

#endif
