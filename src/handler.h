#ifndef HANDLER_H_
#define HANDLER_H_

#include "sv.h"
#include <stdint.h>
#include <time.h>

struct handler;
struct file;
struct file_meta {
    uint64_t size;
    char is_dir;
    time_t mod_time;
};

#define NO_TIMEOUT      -2
#define DEFAULT_TIMEOUT -1

#define HF_READ  0
#define HF_WRITE 1

#define HFE_PATH_TOO_LONG (void*)-1L
#define HFE_NOACCESS      (void*)-2L
#define HFE_NOTEXISTS     (void*)-3L
#define HFE_GENERAL_ERROR (void*)-4L
#define HFE_ERROR(p)      ((long)(p) < 0 && (long)p > (long)HFE_GENERAL_ERROR)

struct file *hopen_file(struct handler *handler, sv path, int mode);
void *hmalloc(struct handler *handler, size_t size);
void hfree(struct handler *handler, void *ptr);
void *hrealloc(struct handler *handler, void *old, size_t new_size);
void set_timeout(struct handler *handler, int msec);
void yield(struct handler *);
int his_dir(struct file *);
int hfilemeta_at(struct file *, const char *, struct file_meta *);
size_t hread_file(struct file *, void *, size_t);
void hclose_file(struct file *);
int htest_dir(struct handler *, sv request_path);
char *sv_to_cstr(sv this, struct handler *h);

#endif
