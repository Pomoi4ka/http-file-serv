#include "bufio.h"
#include "sv.h"
#include "da.h"

#include <stdio.h>
#include <string.h>

#include "handler.h"

#undef DA_REALLOC
#define DA_REALLOC(p, new_size) hrealloc(h, p, new_size)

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

static int read_line(struct http_request *hr, struct bufio *bio)
{
    int n;
    int avail = sizeof hr->request_data - hr->request_size;
    n = bio_read_until(bio, hr->request_data + hr->request_size, "\n", avail);
    if (n < 0) return -1;
    hr->request_size += n;
    return 0;
}

static int parse_http_request(struct handler *h, struct http_request *hr, struct bufio *bio)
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

        header = sv_trim(sv_chop_by_delim(&request, line_end));
        sv_chop(&request, line_end_len);

        if (header.count == 0) break;

        hdr.header = sv_trim(sv_chop_by_delim(&header, ':'));
        sv_chop(&header, 1);

        hdr.value = sv_trim(header);
        da_append(&hr->headers, hdr);
    }

    return 1;
}

static void parse_request_line(sv reql, sv *method, sv *path, sv *query)
{
    sv path_and_query;

    *method = sv_chop_by_delim(&reql, ' ');
    sv_chop(&reql, 1);

    path_and_query = sv_chop_by_delim(&reql, ' ');
    *path = sv_chop_by_delim(&path_and_query, '?');
    memset(query, 0, sizeof *query);
    if (path_and_query.count == 0) return;
    sv_chop(&path_and_query, 1);
    *query = path_and_query;
}

void http_connection(struct handler *h, struct bufio *bio)
{
    struct http_request request = {0};
    sv method, requested_path, query;

    set_timeout(h, DEFAULT_TIMEOUT);
    if (parse_http_request(h, &request, bio) < 0) return;

    parse_request_line(request.request_line,
                       &method, &requested_path, &query);

    printf("Method: "SV_Fmt"\n", SV_Arg(method));
    printf("Path: "SV_Fmt"\n", SV_Arg(requested_path));
    printf("Query: "SV_Fmt"\n", SV_Arg(query));
}
