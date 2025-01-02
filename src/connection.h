#ifndef CONNECTION_H_
#define CONNECTION_H_

#include <libco.h>
#include <openssl/ssl.h>
#include <time.h>

#include "rb-tree.h"
#include "da.h"

#include "handler.h"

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

enum file_request_type {
    FRT_READ = 0,
    FRT_FSTATAT
};

struct file {
    struct handler *hnd;
    enum file_request_type request;
    int fd;
    char is_dir;
    char retval;
    void *arg;
    void *data;
    size_t size;
};

enum table_type {
    TABLE_TASK_ALLOCS = 0, /* set<void*> */
    TABLE_TASK_FILES,      /* set<struct file *> */
    COUNT_TASK_TABLES,

    TABLE_CONS_HANDLERS = 0, /* map<int fd, struct handler> */
    TABLE_CONS_FILES,        /* map<int fd, struct file> */
    TABLE_CONS_TIMED,        /* map<struct timespec, struct handler *> */
    COUNT_CONS_TABLE
};

struct table {
    RBTree table;
    int (*destr)(void *, void *);
};

#define table_set_cmp(c, _table, cmp) rbtree_set_compar((c)->tables[_table].table, cmp)
#define table_get(c, _table, key) rbtree_get((c)->tables[_table].table, key)
#define table_insert(c, _table, key) rbtree_insert((c)->tables[_table].table, key)
#define table_delete(c, _table, key) rbtree_delete((c)->tables[_table].table, key)

struct connections {
    int halt_server;
    int timeout;
    int yield_buffer_index;
    struct polls polls;
    struct handlers handlers_to_remove;
    struct handlers yield_buffers[2];
    struct table tables[COUNT_CONS_TABLE];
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
    struct table tables[COUNT_TASK_TABLES];
};

struct handler {
    int fd;
    enum handler_type type;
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
