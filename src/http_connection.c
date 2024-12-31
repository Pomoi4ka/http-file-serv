#include "bufio.h"
#include "sv.h"
#include "da.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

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

void set_timeout(void *handler);

static int parse_http_request(struct http_request *hr)
{
    sv request = sv_from_parts(hr->request_data, hr->request_size);
    const char line_end[] = "\r\n";
    const size_t line_end_len = sizeof(line_end) - 1;
    hr->request_line = sv_chop_by_cstr(&request, line_end);
    sv_chop(&request, line_end_len);
    for (;;) {
        struct http_header hdr;
        sv header = sv_chop_by_cstr(&request, line_end);
        sv_chop(&request, line_end_len);
        if (header.count == 0) break;
        hdr.header = sv_trim(sv_chop_by_delim(&header, ':'));
        sv_chop(&header, 1);
        hdr.value = sv_trim(header);
        da_append(&hr->headers, hdr);
    }

    return 1;
}

void http_connection(struct bufio *bio)
{
    struct http_request request = {0};
    int n;

    set_timeout(bio->handler);
    n = bio_read_until(bio, request.request_data, "\r\n\r\n", sizeof request.request_data);
    if (n < 0) return;
    request.request_size = n;

    parse_http_request(&request);

    free(request.headers.items);
}
