#include "server_handler.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <poll.h>

#include <sys/socket.h>
#include <arpa/inet.h>

#include "rb-tree.h"
#include "da.h"

#include <libco.h>

#define Map(k, v) RBTree /* Purely documentation macro */

struct server_handler {
    int sock;
};

server_handler sh_new(void)
{
    struct server_handler *sh, csh;
    csh.sock = socket(AF_INET, SOCK_STREAM, 0);
    if (csh.sock < 0) {
        fprintf(stderr, "ERROR: could not create socket: %s\n",
                strerror(errno));
        return NULL;
    }

    sh = malloc(sizeof *sh);
    memcpy(sh, &csh, sizeof *sh);

    return sh;
}

void sh_free(server_handler sh)
{
    free(sh);
}

struct polls {
    struct pollfd *items;
    size_t count;
    size_t capacity;
};

struct connections {
    int halt_server;
    struct polls polls;
    Map(fd, struct handler) handlers;
};

enum handler_type {
    HT_ROUTINE,
    HT_TASK
};

struct task {
    struct connections *c;
    struct pollfd *pfd;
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

int cmp_handler(void *h1, void *h2)
{
    return ((struct handler*)h1)->fd - ((struct handler*)h2)->fd;
}

void cons_add_fd(struct connections *c, int fd, int events)
{
    struct pollfd pfd = {0};
    pfd.fd = fd;
    pfd.events = events;

    da_append(&c->polls, pfd);
}

void add_handler(struct connections *c, struct handler hlr)
{
    if (rbtree_insert(c->handlers, &hlr) == NULL) {
        assert(0 && "handler for fd is already in the table");
    }
}

struct handler *get_handler(struct connections *c, struct pollfd *pfd)
{
    struct handler *r, h = {0};
    h.fd = pfd->fd;

    r = rbtree_get(c->handlers, &h);
    r->cons = c;
    r->pfd = pfd;
    return r;
}

struct handler function_handler(int fd, void (*routine)(struct connections *c, struct pollfd *pfd))
{
    struct handler hnlr = {0};
    hnlr.type = HT_ROUTINE;
    hnlr.fd = fd;
    hnlr.as.routine = routine;
    return hnlr;
}

void accept_connection(struct connections *c, struct pollfd *pfd)
{
    printf("Incoming connection!\n");
    abort();
}

void invoke_handler(struct handler *hnd)
{
    switch (hnd->type) {
    case HT_ROUTINE:
        hnd->as.routine(hnd->cons, hnd->pfd);
        break;
    case HT_TASK:
        assert(0 && "not implemented");
        break;
    default:
        assert(0 && "unreachable");
        break;
    }
}

void poll_fds(struct connections *cs)
{
    size_t i, k;
    int n = poll(cs->polls.items, cs->polls.count, -1);
    if (n < 0) {
        fprintf(stderr, "ERROR: poll failed\n");
        assert(0 && "unexpected");
    }
    for (i = 0, k = 0; i < cs->polls.count && k < (size_t)n; ++i) {
        struct pollfd *cpfd = &cs->polls.items[i];
        if (!cpfd->revents) continue;
        ++k;

        invoke_handler(get_handler(cs, cpfd));
    }
}

int sh_listen_connections(server_handler sh, int port)
{
    struct sockaddr_in bind_addr;
    struct connections cons = {0};
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(port);
    bind_addr.sin_addr.s_addr = 0;

    if (bind(sh->sock, (struct sockaddr*)&bind_addr, sizeof bind_addr) < 0) {
        fprintf(stderr, "ERROR: could not bind: %s\n",
                strerror(errno));
        return -1;
    }

    if (listen(sh->sock, 15) < 0) {
        fprintf(stderr, "ERROR: could not listen: %s\n",
                strerror(errno));
        return -1;
    }

    cons.handlers = rbtree_new(struct handler);
    rbtree_set_compar(cons.handlers, cmp_handler);

    cons_add_fd(&cons, sh->sock, POLLIN);
    add_handler(&cons, function_handler(sh->sock, accept_connection));
    while (!cons.halt_server) {
        poll_fds(&cons);
    }

    return 0;
}
