#ifndef HANDLER_H_
#define HANDLER_H_

struct handler;

#define NO_TIMEOUT -2
#define DEFAULT_TIMEOUT -1

void *hmalloc(struct handler *handler, size_t size);
void hfree(struct handler *handler, void *ptr);
void *hrealloc(struct handler *handler, void *old, size_t new_size);
void set_timeout(struct handler *handler, int msec);

#endif
