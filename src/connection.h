#ifndef CONNECTION_H_
#define CONNECTION_H_

#include <libco.h>

enum handler_type {
    HT_ROUTINE,
    HT_TASK
};

struct task {
    struct handler **handler;
    cothread_t exec_ctx;
    cothread_t interup_ctx;
};

struct handler {
    enum handler_type type;
    int fd;
    struct connections *cons;
    struct pollfd *pfd;
    union {
        void (*routine)(struct connections *c, struct pollfd *pfd);
        struct task task;
    } as;
};

cothread_t connection_task_new(struct handler ***);
void remove_handler(struct handler *);

#endif
