#define _DEFAULT_SOURCE
#define _GNU_SOURCE

#define _FILE_OFFSET_BITS 64

#include <sys/stat.h>
#include <poll.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>

#include "connection.h"

/* TODO: file io should be done in the separate thread to minimize
   blocking situations */
struct file *hopen_file(struct handler *h, sv path, int mode)
{
    char buf[512];
    int fls = O_RDONLY;
    struct file f = {0}, *cf;
    struct stat stat;
    f.hnd = h;
    if (sizeof buf <= path.count) return HFE_PATH_TOO_LONG;
    memcpy(buf, path.data, path.count);
    buf[path.count] = 0;

    if (path.count == 0) {
        strcpy(buf, ".");
    }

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

    fstat(f.fd, &stat);
    f.is_dir = (stat.st_mode & S_IFMT) == S_IFDIR;

    cf = table_insert(h->cons, TABLE_CONS_FILES, &f);
    table_insert(&h->as.task, TABLE_TASK_FILES, &cf);

    return cf;
}

int his_dir(struct file *file)
{
    return file->is_dir;
}

void hclose_file(struct file *file)
{
    close(file->fd);

    table_delete(&file->hnd->as.task, TABLE_TASK_FILES, &file);
    table_delete(file->hnd->cons, TABLE_CONS_FILES, file);
}

int handle_file_func(void *f, void *data)
{
    struct file *file = f;
    (void)data;

    if (!file->data) return 1;

    switch (file->request) {
    case FRT_FSTATAT:
        file->retval = fstatat(file->fd, file->arg, file->data, 0);
        break;
    case FRT_READ:
        if (file->is_dir) {
            file->size = getdents64(file->fd, file->data, file->size);
        } else {
            file->size = read(file->fd, file->data, file->size);
        }
        break;
    default: assert(0 && "unreachable");
    }
    file->data = NULL;

    if (file->hnd->pfd) file->hnd->pfd->events = 0;
    file->hnd->pfd = NULL;
    da_append(&file->hnd->cons->yield_buffers[file->hnd->cons->yield_buffer_index], file->hnd);

    return 1;
}

void handle_files(struct connections *cs)
{
    /* TODO: make this a thread and don't forget to mutex cs
       since handle_file_func would modify cs to en-yield tasks */
    rbtree_traverse(cs->tables[TABLE_CONS_FILES].table, NULL, handle_file_func);
}

size_t hread_file(struct file *f, void *buf, size_t size)
{
    f->request = FRT_READ;
    f->data = buf;
    f->size = size;
    co_switch(f->hnd->as.task.interup_ctx);
    return f->size;
}

int his_dir_at(struct file *f, const char *name)
{
    struct stat stat;
    if (!f->is_dir) return -1;
    f->request = FRT_FSTATAT;
    f->data = &stat;
    f->arg = (void *)name;
    co_switch(f->hnd->as.task.interup_ctx);

    if (f->retval < 0) return -1;
    return (stat.st_mode & S_IFMT) == S_IFDIR;
}

int htest_dir(sv path)
{
    char buf[512];
    struct stat stat_st;

    memcpy(buf, path.data, path.count);
    buf[path.count] = 0;

    if (path.count == 0) {
        strcpy(buf, ".");
    }

    if (stat(buf, &stat_st) < 0) return -1;

    return (stat_st.st_mode & S_IFMT) == S_IFDIR;
}
