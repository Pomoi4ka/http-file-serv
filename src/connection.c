#define _XOPEN_SOURCE 500
#include "connection.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>

#include <sys/socket.h>
#include <poll.h>

#include "bufio.h"
#include "sv.h"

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

static int io_read(void *_handler, void *buf, int size)
{
    struct handler *handler = _handler;

    wait_receive(handler);
    if (handler->as.task.ssl) {
        return SSL_read(handler->as.task.ssl, buf, size);
    } else {
        return read(handler->fd, buf, size);
    }
}

static void io_write(void *_handler, const void *buf, int size)
{
    struct handler *handler = _handler;

    int pos = 0;
    while (pos < size) {
        int n;
        wait_trans(handler);
        if (handler->as.task.ssl) {
            n = SSL_write(handler->as.task.ssl, (char*)buf + pos, size - pos);
        } else {
            n = write(handler->fd, (char*)buf + pos, size - pos);
        }
        pos += n;
    }
}

static void socket_connection(struct handler *handler)
{
    struct bufio bio;
    int n;
    char buf[4096], *msg;

    printf("Created new socket connection with fd: %d, stack: %p\n", handler->fd, buf);

    if (handler->cons->ctx) {
        char buf[8];
        int n;
        n = recv(handler->fd, buf, sizeof buf, MSG_PEEK);
        /* TODO: check whether first 8 bytes is ascii
           since http request starts with method
         */
        if (!sv_starts_with(sv_from_parts(buf, n), "HTTP/")) {
            handler->as.task.ssl = SSL_new(handler->cons->ctx);
            SSL_set_fd(handler->as.task.ssl, handler->fd);
        }
    }

    bio_init(&bio, handler, io_read, io_write);

    n = bio_read_until(&bio, buf, "\r\n\r\n", sizeof buf);
    if (n < 0) return;

    printf("Got request: %.*s\n", n, buf);

    msg =
    "HTTP/1.1 200 OK\r\n"
    "Connection: close\r\n\r\n"
    "Pukeko!";
    bio_send(&bio, msg, strlen(msg));

    bio_flush(&bio);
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
