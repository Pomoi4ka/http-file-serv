#include "bufio.h"
#include "sv.h"
#include "da.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define NO_TIMEOUT -2
#define DEFAULT_TIMEOUT -1

struct handler;

struct http_header {
    sv header;
    sv value;
};

struct http_headers {
    struct http_header *items;
    size_t count;
    size_t capacity;
};

struct http_request {
    char request_data[4096];
    size_t request_size;
    sv request_line;
    struct http_headers headers;
};

void set_timeout(void *handler, int);

static int read_line(struct http_request *hr, struct bufio *bio)
{
    int n;
    int avail = sizeof hr->request_data - hr->request_size;
    n = bio_read_until(bio, hr->request_data + hr->request_size, "\n", avail);
    if (n < 0) return -1;
    hr->request_size += n;
    return 0;
}

static int parse_http_request(struct http_request *hr, struct bufio *bio)
{
    sv request;
    char line_end = '\n';
    int line_end_len = sizeof line_end;

    if (read_line(hr, bio) < 0) return -1;
    request = sv_from_parts(hr->request_data, hr->request_size);

    hr->request_line = sv_chop_by_delim(&request, line_end);
    sv_chop(&request, line_end_len);

    for (;;) {
        struct http_header hdr;
        sv header;
        if (read_line(hr, bio) < 0) return -1;
        request.count = hr->request_size;

        header = sv_chop_by_delim(&request, line_end);
        sv_chop(&request, line_end_len);

        if (header.count == 0) break;

        hdr.header = sv_trim(sv_chop_by_delim(&header, ':'));
        sv_chop(&header, 1);

        hdr.value = sv_trim(header);
        da_append(&hr->headers, hdr);
    }

    return 1;
}

void http_connection(struct handler *handler, struct bufio *bio)
{
    struct http_request request = {0};

    set_timeout(handler, DEFAULT_TIMEOUT);
    if (parse_http_request(&request, bio) < 0) return;

    free(request.headers.items);
}
