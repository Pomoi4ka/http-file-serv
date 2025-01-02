#define _POSIX_C_SOURCE 200112
#include "connection.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include <time.h>
#include <ctype.h>

#include <sys/socket.h>
#include <poll.h>
#include <fcntl.h>

#include "bufio.h"
#include "sv.h"
#include "rb-tree.h"

#define STACK_SIZE 65536

void http_connection(struct handler *, struct bufio *);

static struct handler ***handler_ref;
static cothread_t main;

static void hbind(struct handler *handler, void *ptr)
{
    table_insert(&handler->as.task, TABLE_TASK_ALLOCS, &ptr);
}

static void hrelease(struct handler *handler, void *ptr)
{
    table_delete(&handler->as.task, TABLE_TASK_ALLOCS, &ptr);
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
    hrelease(handler, ptr);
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

static void interrupt(struct handler *handler)
{
    if (handler->timeout.tv_sec != 0 &&
        handler->timeout.tv_nsec != 0) {
        table_insert(handler->cons, TABLE_CONS_TIMED, &handler);
    }
    co_switch(handler->as.task.interup_ctx);
}

struct pollfd *polls_find_fd(struct polls *polls, int fd);

static void set_poll(struct handler *handler, int events)
{
    if (!handler->pfd) {
        handler->pfd = polls_find_fd(&handler->cons->polls, handler->fd);
    }
    handler->pfd->events = events;
}

static void wait_receive(struct handler *handler)
{
    set_poll(handler, POLLIN);
    interrupt(handler);
}

static void wait_hup(struct handler *handler)
{
    set_poll(handler, POLLHUP);
    interrupt(handler);
}

static void wait_trans(struct handler *handler)
{
    set_poll(handler, POLLOUT);
    interrupt(handler);
}

static int io_read(void *_handler, void *buf, int size)
{
    struct handler *handler = _handler;
    int n;

    if (!handler->as.task.ssl) {
        wait_receive(handler);
        n = read(handler->fd, buf, size);
        if (n > 0) return n;
        remove_handler(handler);
        interrupt(handler);
    }

    do {
        n = SSL_read(handler->as.task.ssl, buf, size);

        if (n == 0) {
            remove_handler(handler);
            interrupt(handler);
        }

        if (n > 0) return n;

        switch (SSL_get_error(handler->as.task.ssl, n)) {
        case SSL_ERROR_WANT_READ: wait_receive(handler); break;
        case SSL_ERROR_WANT_WRITE: wait_trans(handler); break;
        default:
            remove_handler(handler);
            interrupt(handler);
        }
    } while (1);
}

static void io_write(void *_handler, const void *buf, int size)
{
    struct handler *handler = _handler;

    int pos = 0;
    while (pos < size) {
        int n;
        if (!handler->as.task.ssl) {
            wait_trans(handler);
            n = write(handler->fd, (char*)buf + pos, size - pos);
            pos += n;
            continue;
        }

        n = SSL_write(handler->as.task.ssl, (char*)buf + pos, size - pos);
        if (n) {
            pos += n;
            continue;
        }

        switch (SSL_get_error(handler->as.task.ssl, n)) {
        case SSL_ERROR_WANT_READ: wait_receive(handler); break;
        case SSL_ERROR_WANT_WRITE: wait_trans(handler); break;
        default:
            printf("SSL unhandled error, bruh.\n");
            remove_handler(handler);
            interrupt(handler);
        }
    }
}


int ssl_shutdown(struct handler *handler)
{
    for (;;) {
        int n = SSL_shutdown(handler->as.task.ssl);
        if (n) return 0;

        switch (SSL_get_error(handler->as.task.ssl, n)) {
        case SSL_ERROR_WANT_READ: wait_receive(handler); break;
        case SSL_ERROR_WANT_WRITE: wait_trans(handler); break;
        default: return -1;
        }
    }
}

int ssl_accept(struct handler *handler)
{
    for (;;) {
        int n = SSL_accept(handler->as.task.ssl);
        if (n) return 0;

        switch (SSL_get_error(handler->as.task.ssl, n)) {
        case SSL_ERROR_WANT_READ: wait_receive(handler); break;
        case SSL_ERROR_WANT_WRITE: wait_trans(handler); break;
        default: return -1;
        }
    }
}

static void socket_connection(struct handler *handler)
{
    struct bufio bio;
    printf("Created new socket connection with fd: %d, stack: %p\n", handler->fd, (void*)&bio);

    if (handler->cons->ctx) {
        char buf[8];
        int n, i;
        int not_print = 0;
        n = recv(handler->fd, buf, sizeof buf, MSG_PEEK);
        for (i = 0; i < n && !not_print; ++i) {
            if (!isprint(buf[i])) not_print = 1;
        }

        if (not_print) {
            handler->as.task.ssl = SSL_new(handler->cons->ctx);
            SSL_set_fd(handler->as.task.ssl, handler->fd);
            fcntl(handler->fd, F_SETFL, O_NONBLOCK);
            if (ssl_accept(handler) < 0) return;
        }
    }

    bio_init(&bio, handler, io_read, io_write);

    http_connection(handler, &bio);
    bio_flush(&bio);

    if (handler->as.task.ssl) ssl_shutdown(handler);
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
