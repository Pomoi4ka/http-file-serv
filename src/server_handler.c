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
    struct polls polls;
    struct handlers handlers_to_remove;
    Map(fd, struct handler) handlers;
};

struct server_handler {
    int sock;
    struct connections cons;
};

server_handler sh_new(void)
{
    struct server_handler *sh, csh = {0};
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

int cmp_handler(void *h1, void *h2)
{
    return ((struct handler*)h1)->fd - ((struct handler*)h2)->fd;
}

struct pollfd *cons_add_fd(struct connections *c, int fd, int events)
{
    struct pollfd pfd = {0};
    pfd.fd = fd;
    pfd.events = events;

    da_append(&c->polls, pfd);
    return &c->polls.items[c->polls.count - 1];
}

void add_handler(struct connections *c, struct handler hlr, int events)
{
    struct handler *hp = rbtree_insert(c->handlers, &hlr);
    if (hp == NULL) {
        assert(0 && "handler for fd is already in the table");
    }
    hp->pfd = cons_add_fd(c, hlr.fd, events);
    hp->cons = c;
    if (hp->type == HT_TASK) {
        *hp->as.task.handler = hp;
        co_switch(hp->as.task.exec_ctx);
    }
}

void del_handler(Map(int, struct handler) handlers, struct handler *hnd)
{
    if (hnd->type == HT_TASK) {
        co_delete(hnd->as.task.exec_ctx);
    }
    rbtree_delete(handlers, hnd);
}

void polls_remove_fd(struct polls *polls, int fd)
{
    size_t i;
    struct pollfd *pfd = NULL;
    for (i = 0; i < polls->count; ++i) {
        pfd = &polls->items[i];
        if (pfd->fd == fd) break;
    }
    assert(pfd);
    memmove(pfd, pfd + 1, (--polls->count - (pfd - polls->items))*sizeof(*pfd));
}

struct handler *get_handler(struct connections *c, struct pollfd *pfd)
{
    struct handler *r, h = {0};
    h.fd = pfd->fd;

    r = rbtree_get(c->handlers, &h);
    r->pfd = pfd;
    return r;
}

struct handler function_handler(int fd, void (*routine)(struct handler *hnd))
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

void accept_connection(struct handler *hnd)
{
    char buf[32];
    struct sockaddr_in6 ain;
    socklen_t len = sizeof ain;
    int csock = accept(hnd->pfd->fd, (struct sockaddr*)&ain, &len);
    hnd->pfd->revents = 0;

    if (csock < 0) {
        fprintf(stderr, "ERROR: could not accept: %s\n",
                strerror(errno));
        return;
    }

    if (inet_ntop(ain.sin6_family, ain.sin6_family == AF_INET ?
                  (void*)&((struct sockaddr_in *)&ain)->sin_addr :
                  (void*)&((struct sockaddr_in6 *)&ain)->sin6_addr,
                  buf, sizeof buf) == NULL) {
        fprintf(stderr, "WARN: could not render address: %s\n",
                strerror(errno));
    } else {
        printf("Accepted connection from %s:%d\n", buf,
               ntohs(ain.sin6_family == AF_INET ?
                  ((struct sockaddr_in *)&ain)->sin_port :
                  ((struct sockaddr_in6 *)&ain)->sin6_port));
    }

    add_handler(hnd->cons, client_handler(csock), 0);
}

void invoke_handler(struct handler *hnd)
{
    switch (hnd->type) {
    case HT_ROUTINE:
        hnd->as.routine(hnd);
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
    for (i = 0; i < cs->handlers_to_remove.count; ++i) {
        struct handler *hnd = cs->handlers_to_remove.items[i];
        polls_remove_fd(&cs->polls, hnd->fd);
        del_handler(cs->handlers, hnd);
    }
    cs->handlers_to_remove.count = 0;
}

void poll_fds(struct connections *cs)
{
    size_t i, k;
    int n = poll(cs->polls.items, cs->polls.count, -1);
    if (n < 0) {
        fprintf(stderr, "ERROR: poll failed\n");
        assert(0 && "unexpected");
    }
    printf("\r");
    for (i = 0, k = 0; i < cs->polls.count && k < (size_t)n; ++i) {
        struct pollfd *cpfd = &cs->polls.items[i];
        if (cpfd->fd == 0 && !cpfd->revents) cpfd->events = POLLOUT;
        if (!cpfd->revents) continue;
        ++k;

        invoke_handler(get_handler(cs, cpfd));
    }
    purge_fds(cs);
}

void print_connections(void *_c, void *_data)
{
    struct handler *handler = _c;
    (void) _data;

    printf("    Fd: %d\n", handler->fd);
    printf("    Type: %s\n", handler->type == HT_ROUTINE ? "routine" :
           handler->type == HT_TASK ? "task" : "uknown");
}

void prompting(struct handler *hnd)
{
    char command[64];
    if (hnd->pfd->events == POLLOUT) {
        hnd->pfd->events = POLLIN;
        goto prompt;
    } else scanf("%s", command);

    if (strcmp(command, "connections") == 0) {
        rbtree_traverse(hnd->cons->handlers, NULL, print_connections);
    } else if (strcmp(command, "halt") == 0) {
        hnd->cons->halt_server = 1;
    } else {
        printf("Unknown command: %s\n", command);
    }

 prompt:
    printf("> ");
    fflush(stdout);
}

void terminate_coroutines(void *_h, void *data)
{
    struct handler *h = _h;
    (void) data;

    remove_handler(h);
}

int sh_listen_connections(server_handler sh, int port)
{
    int opt = 1;
    struct sockaddr_in bind_addr;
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

    sh->cons.handlers = rbtree_new(struct handler);
    rbtree_set_compar(sh->cons.handlers, cmp_handler);

    add_handler(&sh->cons, function_handler(sh->sock, accept_connection), POLLIN);
    add_handler(&sh->cons, function_handler(0, prompting), POLLOUT);
    while (!sh->cons.halt_server) {
        poll_fds(&sh->cons);
    }
    rbtree_traverse(sh->cons.handlers, NULL, terminate_coroutines);
    purge_fds(&sh->cons);

    rbtree_destroy(sh->cons.handlers);
    free(sh->cons.handlers_to_remove.items);
    free(sh->cons.polls.items);

    return 0;
}

void remove_handler(struct handler *h)
{
    da_append(&h->cons->handlers_to_remove, h);
    close(h->fd);
}
