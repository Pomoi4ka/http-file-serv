#include "connection.h"
#include <assert.h>
#include <stdio.h>

#define STACK_SIZE 65536

static struct handler ***handler_ref;
static cothread_t main;

static void socket_connection(struct handler *handler)
{
    printf("Created new socket connection with fd: %d!\n", handler->fd);
    printf("Waiting input...\n");
    co_switch(handler->as.task.interup_ctx);
}

static void task_wrapper(void)
{
    struct handler *handler;
    *handler_ref = &handler;
    co_switch(main);

    socket_connection(handler);

    remove_handler(handler);

    co_switch(handler->as.task.interup_ctx);
    assert(0 && "unexpected switch on complete task");
}

cothread_t connection_task_new(struct handler ***handler)
{
    cothread_t thr = co_create(STACK_SIZE, task_wrapper);
    handler_ref = handler;
    main = co_active();
    co_switch(thr);
    return thr;
}
