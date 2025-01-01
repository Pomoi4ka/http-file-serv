#define _POSIX_C_SOURCE 200112

#include "server_handler.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#include <sys/socket.h>
#include <arpa/inet.h>

#include "connection.h"

#include <libco.h>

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

int cmp_thandler(void *h1, void *h2)
{
    struct timespec ts1 = (*(struct handler**)h1)->timeout;
    struct timespec ts2 = (*(struct handler**)h2)->timeout;
    if (ts1.tv_sec == ts2.tv_sec) return ts1.tv_sec - ts2.tv_sec;
    return ts1.tv_nsec - ts2.tv_nsec;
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
    struct handler *hp = table_insert(c, TABLE_CONS_HANDLERS, &hlr);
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

void del_handler(struct connections *cons, struct handler *hnd)
{
    if (hnd->type == HT_TASK) {
        co_delete(hnd->as.task.exec_ctx);
    }

    table_delete(cons, TABLE_CONS_TIMED, &hnd);
    table_delete(cons, TABLE_CONS_HANDLERS, hnd);
}

struct pollfd *polls_find_fd(struct polls *polls, int fd)
{
    size_t i;
    struct pollfd *pfd = NULL;
    for (i = 0; i < polls->count; ++i) {
        pfd = &polls->items[i];
        if (pfd->fd == fd) break;
    }
    return pfd;
}

void polls_remove_fd(struct polls *polls, int fd)
{
    struct pollfd *pfd = polls_find_fd(polls, fd);
    assert(pfd);
    memmove(pfd, pfd + 1, (--polls->count - (pfd - polls->items))*sizeof(*pfd));
}

struct handler *get_handler(struct connections *c, struct pollfd *pfd)
{
    struct handler *r, h = {0};
    h.fd = pfd->fd;

    r = table_get(c, TABLE_CONS_HANDLERS, &h);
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

int cmp_voids(void *v1, void *v2)
{
    return (long)*(void**)v1 - (long)*(void**)v2;
}

int free_handler_allocs(void *alloc, void *_data)
{
    (void) _data;

    free(*(void**)alloc);

    return 1;
}

int client_close_files(void *_f, void *data)
{
    struct file *f = *(struct file**)_f;
    struct handler *h = data;
    (void) data;

    close(f->fd);
    table_delete(h->cons, TABLE_CONS_FILES, f);
    return 1;
}

void initialize_task_tables(struct table (*tables)[COUNT_TASK_TABLES])
{
    size_t i;

    /* The order should be same as enum table_type */
    static const size_t etable_sizes[COUNT_TASK_TABLES] = {
        sizeof (void *),
        sizeof (void *)
    };

    /* The order should be same as enum table_type */
    static int (*const table_cmps[COUNT_TASK_TABLES])(void *, void *) = {
        cmp_voids,
        cmp_voids
    };

    /* The order should be same as enum table_type */
    static int (*const table_destrs[COUNT_TASK_TABLES])(void *, void *) = {
        free_handler_allocs,
        client_close_files
    };

    for (i = 0; i < COUNT_TASK_TABLES; ++i) {
        (*tables)[i].table = rbtree_new__(etable_sizes[i]);
        rbtree_set_compar((*tables)[i].table, table_cmps[i]);
        (*tables)[i].destr = table_destrs[i];
    }
}

void destruct_task_tables(struct handler *h)
{
    size_t i = 0;
    for (i = 0; i < COUNT_TASK_TABLES; ++i) {
        struct table *t = &h->as.task.tables[i];
        rbtree_traverse(t->table, h, t->destr);
        rbtree_destroy(t->table);
    }
}

struct handler client_handler(int fd)
{
    struct handler hnd = {0};
    hnd.type = HT_TASK;
    hnd.fd = fd;
    hnd.as.task.interup_ctx = co_active();
    hnd.as.task.exec_ctx = connection_task_new(&hnd.as.task.handler);

    initialize_task_tables(&hnd.as.task.tables);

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
        table_delete(hnd->cons, TABLE_CONS_TIMED, &hnd);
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
        del_handler(cs, hnd);
    }
    cs->handlers_to_remove.count = 0;
}

int get_timed(void *handler, void *data)
{
    *(void**)data = *(void**)handler;
    return 0;
}

int timespec_diff_ms(struct timespec *ts)
{
    struct timespec now;
    double now_s, ts_s;
    int ms;
    if (ts->tv_sec == 0 && ts->tv_nsec == 0) return -1;
    clock_gettime(CLOCK_MONOTONIC, &now);
    now_s = now.tv_sec + now.tv_nsec/1e9;
    ts_s = ts->tv_sec + ts->tv_nsec/1e9;
    ms = (ts_s - now_s)*1000;
    return ms < 0 ? 0 : ms;
}

void update_yielded(struct connections *cs)
{
    size_t i = 0;
    struct handlers *hls = &cs->yield_buffers[cs->yield_buffer_index];
    cs->yield_buffer_index = !cs->yield_buffer_index;

    for (; i < hls->count; ++i) {
        co_switch(hls->items[i]->as.task.exec_ctx);
    }
    hls->count = 0;
}

void poll_fds(struct connections *cs)
{
    size_t i, k;
    struct handler *least_yielded = NULL;
    int n, timeout;

    rbtree_traverse(cs->tables[TABLE_CONS_TIMED].table,
                    &least_yielded, get_timed);

    if (cs->yield_buffers[cs->yield_buffer_index].count) {
        timeout = 0;
    } else if (least_yielded) {
        timeout = timespec_diff_ms(&least_yielded->timeout);
    } else {
        timeout = -1;
    }

    n = poll(cs->polls.items, cs->polls.count, timeout);

    assert(n >= 0 && "poll failed unexpectedly");

    if (n == 0 && least_yielded &&
        timespec_diff_ms(&least_yielded->timeout) <= 0) {
        remove_handler(least_yielded);
        goto clean;
    }

    update_yielded(cs);

    printf("\r");
    for (i = 0, k = 0; i < cs->polls.count && k < (size_t)n; ++i) {
        struct pollfd *cpfd = &cs->polls.items[i];
        if (cpfd->fd == 0 && !cpfd->revents) cpfd->events = POLLOUT;
        if (!cpfd->revents) continue;
        ++k;

        invoke_handler(get_handler(cs, cpfd));
    }
 clean:
    purge_fds(cs);
}

int print_connections(void *_c, void *_data)
{
    struct handler *handler = _c;
    (void) _data;

    printf("    Fd: %d\n", handler->fd);
    printf("    Type: %s\n", handler->type == HT_ROUTINE ? "routine" :
           handler->type == HT_TASK ? "task" : "uknown");
    return 1;
}

void prompting(struct handler *hnd)
{
    char command[64];
    if (hnd->pfd->events == POLLOUT) {
        hnd->pfd->events = POLLIN;
        goto prompt;
    } else scanf("%s", command);

    if (strcmp(command, "connections") == 0) {
        rbtree_traverse(hnd->cons->tables[TABLE_CONS_HANDLERS].table, NULL, print_connections);
    } else if (strcmp(command, "halt") == 0) {
        hnd->cons->halt_server = 1;
    } else {
        printf("Unknown command: %s\n", command);
    }

 prompt:
    printf("> ");
    fflush(stdout);
}

int terminate_coroutines(void *_h, void *data)
{
    struct handler *h = _h;
    (void) data;

    remove_handler(h);
    return 1;
}

int cmp_file(void *f1, void *f2)
{
    return ((struct file*)f1)->fd - ((struct file*)f2)->fd;
}

void initialize_tables(struct table (*tables)[COUNT_CONS_TABLE])
{
    size_t i;

    /* The order should be same as enum table_type */
    static const size_t etable_sizes[COUNT_CONS_TABLE] = {
        sizeof(struct handler),
        sizeof(struct file),
        sizeof(struct handler *)
    };

    /* The order should be same as enum table_type */
    static int (*const table_cmps[COUNT_CONS_TABLE])(void *, void *) = {
        cmp_handler,
        cmp_file,
        cmp_thandler
    };

    /* The order should be same as enum table_type */
    static int (*const tables_destr[COUNT_CONS_TABLE])(void *, void *) = {
        terminate_coroutines,
        /* it doesn't need to have destructor for files since handlers
           have closed them already in terminate_coroutines */
        NULL,
        NULL
    };

    for (i = 0; i < COUNT_CONS_TABLE; ++i) {
        (*tables)[i].table = rbtree_new__(etable_sizes[i]);
        (*tables)[i].destr = tables_destr[i];
        rbtree_set_compar((*tables)[i].table, table_cmps[i]);
    }
}

void destruct_tables(struct table (*tables)[COUNT_CONS_TABLE])
{
    size_t i;
    for (i = 0; i < COUNT_CONS_TABLE; ++i) {
        if ((*tables)[i].destr) {
            rbtree_traverse((*tables)[i].table, NULL, (*tables)[i].destr);
        }
        rbtree_destroy((*tables)[i].table);
    }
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

    initialize_tables(&sh->cons.tables);

    add_handler(&sh->cons, function_handler(sh->sock, accept_connection), POLLIN);
    add_handler(&sh->cons, function_handler(0, prompting), POLLOUT);
    while (!sh->cons.halt_server) {
        poll_fds(&sh->cons);
    }
    purge_fds(&sh->cons);

    destruct_tables(&sh->cons.tables);

    free(sh->cons.handlers_to_remove.items);
    free(sh->cons.polls.items);
    free(sh->cons.yield_buffers[0].items);
    free(sh->cons.yield_buffers[1].items);

    return 0;
}

void remove_handler(struct handler *h)
{
    da_append(&h->cons->handlers_to_remove, h);
    close(h->fd);
    if (h->type != HT_TASK) return;

    destruct_task_tables(h);
}

void sh_set_timeout(server_handler sh, int timeout)
{
    sh->cons.timeout = timeout;
}

/* TODO: file io should be done in the separate thread to minimize
   blocking situations */
struct file *hopen_file(struct handler *h, sv path, int mode)
{
    char buf[512];
    int fls = O_RDONLY;
    struct file f = {0}, *cf;
    f.hnd = h;
    if (sizeof buf <= path.count) return HFE_PATH_TOO_LONG;
    memcpy(buf, path.data, path.count);
    buf[path.count] = 0;

    if (mode == HF_WRITE) {
        fls = O_WRONLY;
    }

    f.fd = open(buf, fls);
    if (f.fd < 0) {
        switch (errno) {
        case EACCES: return HFE_NOACCESS;
        case ENOENT: return HFE_NOTEXISTS;

        default: return HFE_GENERAL_ERROR;
        }
    }

    cf = table_insert(h->cons, TABLE_CONS_FILES, &f);
    table_insert(&h->as.task, TABLE_TASK_FILES, &cf);

    return cf;
}
