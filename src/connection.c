#define _XOPEN_SOURCE 500
#include "connection.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>

#include <sys/socket.h>
#include <poll.h>

#define STACK_SIZE 65536

static struct handler ***handler_ref;
static cothread_t main;

static void wait_receive(struct handler *handler)
{
    handler->pfd->events = POLLIN;
    co_switch(handler->as.task.interup_ctx);
}

static void wait_hup(struct handler *handler)
{
    handler->pfd->events = POLLHUP;
    co_switch(handler->as.task.interup_ctx);
}

static void wait_trans(struct handler *handler)
{
    handler->pfd->events = POLLOUT;
    co_switch(handler->as.task.interup_ctx);
}

static void socket_connection(struct handler *handler)
{
    char buf[64];
    char print_buf[64];
    int n;
    printf("Created new socket connection with fd: %d, stack: %p!\n", handler->fd, buf);
    printf("Waiting out...\n");

    wait_trans(handler);
    write(handler->fd, "Enter your name: ", 17);
    wait_receive(handler);

    n = read(handler->fd, buf, sizeof(buf));
    n = snprintf(print_buf, sizeof print_buf, "Hello %.*s!\n", n, buf);

    wait_trans(handler);
    write(handler->fd, print_buf, n);

    shutdown(handler->fd, SHUT_RDWR);
    wait_hup(handler);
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
