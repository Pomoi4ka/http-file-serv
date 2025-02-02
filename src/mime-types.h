#ifndef MIME_TYPES_H_
#define MIME_TYPES_H_

#include "sv.h"

const char *get_mime_type_for_ext(const char *ext);
const char *get_mime_type_for_ext_sv(sv);
void init_mime_types(void);
void deinit_mime_types(void);
void append_mime_types_from_file(const char *);

#endif
