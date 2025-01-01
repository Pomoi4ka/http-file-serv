#define _DEFAULT_SOURCE

#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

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
