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

size_t hread_file(struct file *f, void *buf, size_t size)
{
    size_t ret_size;
    if (f->is_dir) {
        ret_size = getdents64(f->fd, buf, size);
    } else {
        ret_size = read(f->fd, buf, size);
    }
    return ret_size;
}

int his_dir_at(struct file *f, const char *name)
{
    struct stat stat;
    int ret;
    if (!f->is_dir) return -1;
    ret = fstatat(f->fd, name, &stat, 0);

    if (ret < 0) return -1;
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
