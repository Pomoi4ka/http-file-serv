#define _DEFAULT_SOURCE
#define _GNU_SOURCE

#define _FILE_OFFSET_BITS 64

#include <sys/stat.h>
#include <poll.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/syscall.h>

#include "connection.h"

#define getdents64(fd, buf, count) syscall(SYS_getdents64, fd, buf, count)

static struct file_meta filemeta_from_stat(const struct stat *stat)
{
    struct file_meta meta;

    meta.is_dir = (stat->st_mode & S_IFMT) == S_IFDIR;
    meta.size = stat->st_size;
    meta.mod_time = stat->st_mtim.tv_sec;

    return meta;
}

struct file *hopen_file(struct handler *h, sv path_sv, int mode)
{
    char *path;
    int fls = O_RDONLY;
    struct file f = {0}, *cf;
    struct stat stat;
    f.hnd = h;

    if (path_sv.count == 0) {
        path = ".";
    } else {
        path = sv_to_cstr(path_sv, h);
    }

    if (mode == HF_WRITE) {
        fls = O_WRONLY;
    }

    f.fd = open(path, fls);
    hfree(h, path);
    if (f.fd < 0) {
        switch (errno) {
        case EACCES: return HFE_NOACCESS;
        case ENOENT: return HFE_NOTEXISTS;

        default: return HFE_GENERAL_ERROR;
        }
    }

    fstat(f.fd, &stat);
    f.meta = filemeta_from_stat(&stat);

    cf = table_insert(h->cons, TABLE_CONS_FILES, &f);
    table_insert(&h->as.task, TABLE_TASK_FILES, &cf);

    return cf;
}

int his_dir(struct file *file)
{
    return file->meta.is_dir;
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
    if (f->meta.is_dir) {
        ret_size = getdents64(f->fd, buf, size);
    } else {
        ret_size = read(f->fd, buf, size);
    }
    return ret_size;
}

int hfilemeta_at(struct file *f, const char *name, struct file_meta *meta)
{
    struct stat stat;
    int ret;
    if (!f->meta.is_dir) return -1;
    ret = fstatat(f->fd, name, &stat, 0);

    if (ret < 0) return -1;
    *meta = filemeta_from_stat(&stat);
    return 0;
}

int htest_dir(struct handler *h, sv path_sv)
{
    char *path;
    struct stat stat_st;

    if (path_sv.count == 0) {
        path = ".";
    } else {
        path = sv_to_cstr(path_sv, h);
    }

    if (stat(path, &stat_st) < 0) return -1;
    hfree(h, path);

    return (stat_st.st_mode & S_IFMT) == S_IFDIR;
}
