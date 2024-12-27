#include "server_handler.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <poll.h>
#include <unistd.h>

#include <sys/socket.h>
#include <arpa/inet.h>

#include "rb-tree.h"
#include "da.h"

#include "connection.h"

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

struct fds {
    int *items;
    size_t count;
    size_t capacity;
};

struct connections {
    int halt_server;
    struct polls polls;
    struct fds fds_to_remove;
    Map(fd, struct handler) handlers;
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
    struct handler *hp = rbtree_insert(c->handlers, &hlr);
    if (hp == NULL) {
        assert(0 && "handler for fd is already in the table");
    }
    cons_add_fd(c, hlr.fd, POLLIN);
    if (hp->type == HT_TASK) {
        *hp->as.task.handler = hp;
    }
}

void del_handler(Map(int, struct handler) handlers, int fd)
{
    struct handler h;
    h.fd = fd;
    rbtree_delete(handlers, &h);
}

void polls_remove_fd(struct polls *polls, int fd)
{
    size_t i;
    struct pollfd *pfd;
    for (i = 0; i < polls->count; ++i) {
        pfd = &polls->items[i];
        if (pfd->fd == fd) break;
    }
    memmove(pfd, pfd + 1, (--polls->count - (pfd - polls->items))*sizeof(*pfd));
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

struct handler client_handler(int fd)
{
    struct handler hnd;
    hnd.type = HT_TASK;
    hnd.fd = fd;
    hnd.as.task.interup_ctx = co_active();
    hnd.as.task.exec_ctx = connection_task_new(&hnd.as.task.handler);
    return hnd;
}

void accept_connection(struct connections *c, struct pollfd *pfd)
{
    char buf[32];
    struct sockaddr ain;
    socklen_t len = sizeof ain;
    int csock = accept(pfd->fd, &ain, &len);
    pfd->revents = 0;

    if (csock < 0) {
        fprintf(stderr, "ERROR: could not accept: %s\n",
                strerror(errno));
        return;
    }

    if (inet_ntop(ain.sa_family, ain.sa_family == AF_INET ?
                  (void*)&((struct sockaddr_in *)&ain)->sin_addr :
                  (void*)&((struct sockaddr_in6 *)&ain)->sin6_addr,
                  buf, sizeof buf) == NULL) {
        fprintf(stderr, "WARN: could not render address: %s\n",
                strerror(errno));
    } else {
        printf("Accepted connection from %s:%d\n", buf,
               ntohs(ain.sa_family == AF_INET ?
                  ((struct sockaddr_in *)&ain)->sin_port :
                  ((struct sockaddr_in6 *)&ain)->sin6_port));
    }

    add_handler(c, client_handler(csock));
}

void invoke_handler(struct handler *hnd)
{
    switch (hnd->type) {
    case HT_ROUTINE:
        hnd->as.routine(hnd->cons, hnd->pfd);
        break;
    case HT_TASK:
        co_switch(hnd->as.task.exec_ctx);
        break;
    default:
        assert(0 && "unreachable");
        break;
    }
}

void purge_fds(struct connections *cs)
{
    size_t i;
    for (i = 0; i < cs->fds_to_remove.count; ++i) {
        int fd = cs->fds_to_remove.items[i];
        del_handler(cs->handlers, fd);
        polls_remove_fd(&cs->polls, fd);
    }
    cs->fds_to_remove.count = 0;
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
    purge_fds(cs);
}

int sh_listen_connections(server_handler sh, int port)
{
    int opt = 1;
    struct sockaddr_in bind_addr;
    struct connections cons = {0};
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(port);
    bind_addr.sin_addr.s_addr = 0;

    setsockopt(sh->sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof opt);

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

    add_handler(&cons, function_handler(sh->sock, accept_connection));
    while (!cons.halt_server) {
        poll_fds(&cons);
    }

    return 0;
}

void remove_handler(struct handler *h)
{
    da_append(&h->cons->fds_to_remove, h->fd);
    close(h->fd);
}
