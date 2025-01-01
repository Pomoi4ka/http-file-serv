#ifndef HANDLER_H_
#define HANDLER_H_

#include "sv.h"

struct handler;

#define NO_TIMEOUT -2
#define DEFAULT_TIMEOUT -1
#define HF_READ 0
#define HF_WRITE 1

struct handler *hopen_file(struct handler *handler, sv path, int mode);
void *hmalloc(struct handler *handler, size_t size);
void hfree(struct handler *handler, void *ptr);
void *hrealloc(struct handler *handler, void *old, size_t new_size);
void set_timeout(struct handler *handler, int msec);

#endif
