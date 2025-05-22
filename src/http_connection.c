#define _POSIX_C_SOURCE 3

#include "bufio.h"
#include "sb.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>

#include "handler.h"

#include "mime-types.h"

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

struct linux_dirent64 {
    int64_t        d_ino;    /* 64-bit inode number */
    int64_t        d_off;    /* Not an offset; see getdents() */
    unsigned short d_reclen; /* Size of this dirent */
    unsigned char  d_type;   /* File type */
    char           d_name[256]; /* Filename (null-terminated) */
};

static string_builder uri_decode(struct handler *h, sv string)
{
    string_builder sb = {0};
    size_t i;

    for (i = 0; i < string.count; ++i) {
        int c = string.data[i];
        if (string.data[i] == '%') {
            char b[3];
            memcpy(b, &string.data[i + 1], 2);
            b[2] = 0;
            c = strtol(b, NULL, 16);
            i += 2;
        }
        da_append(&sb, c);
    }
    return sb;
}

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

static void parse_request_line(struct handler *h, sv reql, sv *method, sv *path, sv *query)
{
    sv path_and_query;

    *method = sv_chop_by_delim(&reql, ' ');
    sv_chop(&reql, 1);

    path_and_query = sv_chop_by_delim(&reql, ' ');
    *path = sv_from_sb(uri_decode(h, sv_chop_by_delim(&path_and_query, '?')));
    memset(query, 0, sizeof *query);
    if (path_and_query.count == 0) return;
    sv_chop(&path_and_query, 1);
    *query = path_and_query;
}

static void send_cstr(struct bufio *bio, const char *cstr)
{
    bio_send(bio, cstr, strlen(cstr));
}

static void send_sv(struct bufio *bio, sv string)
{
    bio_send(bio, string.data, string.count);
}

static void throw_400(struct bufio *bio)
{
    const char *msg =
        "HTTP/1.1 400 Bad request\r\n"
        "Content-Type: text/html\r\n"
        "Connection: close\r\n"
        "\r\n"
        "<html>"
        "<head><title>400 Bad Request</title></head>"
        "<body><h1>400 Bad Request</h1></body>"
        "</html>";

    send_cstr(bio, msg);
}

static void throw_404(struct bufio *bio)
{
    const char *msg =
        "HTTP/1.1 404 Not Found\r\n"
        "Content-Type: text/html\r\n"
        "Connection: close\r\n"
        "\r\n"
        "<html>"
        "<head><title>404 Not Found</title></head>"
        "<body><h1>404 Not Found</h1></body>"
        "</html>";

    send_cstr(bio, msg);
}

static void throw_403(struct bufio *bio)
{
    const char *msg =
        "HTTP/1.1 403 Forbidden\r\n"
        "Content-Type: text/html\r\n"
        "Connection: close\r\n"
        "\r\n"
        "<html>"
        "<head><title>403 Forbidden</title></head>"
        "<body><h1>403 Forbidden</h1></body>"
        "</html>";

    send_cstr(bio, msg);
}

static void begin_200(struct bufio *bio, sv path, const char *forced_ct)
{
    const char *mime_type;
    const char *msg =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: ";
    send_cstr(bio, msg);
    if (forced_ct) mime_type = forced_ct;
    else {
        mime_type = get_mime_type_for_ext_sv(sv_rchop_by_delim(&path, '.'));
    }

    send_cstr(bio, mime_type ? mime_type : "application/octet-stream");

    msg = "\r\n"
        "Connection: close\r\n"
        "\r\n";
    send_cstr(bio, msg);
}

char *hstrdup(struct handler *h, const char *cstr)
{
    int n = strlen(cstr) + 1;
    return memcpy(hmalloc(h, n), cstr, n);
}

struct entry {
    const char *name;
    struct file_meta meta;
    char has_meta;
};

int compare_entries(const void *_e1, const void *_e2)
{
    const struct entry *e1 = _e1, *e2 = _e2;

    if (e1->meta.is_dir == e2->meta.is_dir) {
        return strcmp(e1->name, e2->name);
    } else {
        return e2->meta.is_dir - e1->meta.is_dir;
    }
}

void send_dir(struct handler *h, struct bufio *bio, struct file *f, sv path)
{

    struct directory_render {
        struct entry *items;
        size_t count;
        size_t capacity;
    } render = {0};

    char buf[1024];
    size_t n, i;

    do {
        char *dir;
        n = hread_file(f, buf, sizeof(buf));
        dir = buf;
        for (i = 0; i < n;) {
            struct linux_dirent64 *d = (struct linux_dirent64 *)(dir + i);
            struct entry e;
            i += d->d_reclen;

            if (strcmp(d->d_name, ".") == 0) continue;

            e.name = hstrdup(h, d->d_name);
            e.has_meta = !(hfilemeta_at(f, d->d_name, &e.meta) < 0);

            da_append(&render, e);
        }
    } while (n);

    qsort(render.items, render.count, sizeof *render.items,
          compare_entries);

    send_cstr(bio, "<html>");
    send_cstr(bio, "<head><meta charset=\"UTF-8\"><title>Index of ");
    bio_send(bio, path.data, path.count);
    send_cstr(bio, "</title><link rel=\""
              "stylesheet\" href=\""
              "/tree/style.css\"></head><body>"
              "<h1>Index of ");
    bio_send(bio, path.data, path.count);
    send_cstr(bio, "</h1><hr><div style=\"margin: auto; "
              "max-width: 900px;\"><table>");

    for (i = 0; i < render.count; ++i) {
        send_cstr(bio, "<tr>");
        if (render.items[i].meta.is_dir) {
            send_cstr(bio, "<td colspan=\"3\" style=\"color: cyan\"><a href=\"");
            send_cstr(bio, render.items[i].name);
            send_cstr(bio, "/\"><img src=\"/tree/dir.svg\" alt=\"[folder]\">");
            send_cstr(bio, render.items[i].name);
            send_cstr(bio, "/");
        } else {
            char buf[64];
            sv time_sv;
            struct tm tm;
            send_cstr(bio, "<td><a href=\"");
            send_cstr(bio, render.items[i].name);
            send_cstr(bio, "\">");
            send_cstr(bio, render.items[i].name);
            send_cstr(bio, "</a></td>");
            send_cstr(bio, "<td style=\"text-align: center;\" title=\"");
            time_sv.data = ctime(&render.items[i].meta.mod_time);
            time_sv.count = strlen(time_sv.data) - 1;
            send_sv(bio, time_sv);
            send_cstr(bio, "\">");
            localtime_r(&render.items[i].meta.mod_time, &tm);

            sprintf(buf, "%d-%02d-%02d",
                    tm.tm_year + 1900, tm.tm_mon + 1,
                    tm.tm_mday);
            send_cstr(bio, buf);
            send_cstr(bio, "</td>");
            send_cstr(bio, "<td style=\"text-align: right;\">");
            sprintf(buf, "%luB", render.items[i].meta.size);
            send_cstr(bio, buf);
        }
        send_cstr(bio, "</td></tr>");
    }

    send_cstr(bio, "</table></div></body><script>"
              "[...document.querySelectorAll(\"tr\")].forEach(elem => elem.addEventListener(\"click\", () => {"
              "    window.location.href = elem.querySelector(\"a\").getAttribute(\"href\");"
              "}));"
              "</script></html>");
}

void send_file(struct bufio *bio, struct file *f)
{
    char buf[4096];
    int n;
    do {
        n = hread_file(f, buf, sizeof(buf));
        assert(n >= 0 && "this should never happen");
        bio_send(bio, buf, n);
    } while (n);
}

static void redir_with_slash(struct bufio *bio, sv request_path)
{
    send_cstr(bio, "HTTP/1.1 301\r\n");
    send_cstr(bio, "Location: ");
    bio_send(bio, request_path.data, request_path.count);
    send_cstr(bio, "/\r\n\r\n");
}

static int path_depth(sv path)
{
    int depth = 0;
    while (path.count) {
        sv part = sv_chop_by_delim(&path, '/');
        sv_chop(&path, 1);
        if (part.count == 0) continue;
        if (sv_eq_cstr(part, ".")) continue;
        if (sv_eq_cstr(part, "..")) depth--;
        else depth++;
    }

    return depth;
}

static void get_method(struct handler *h, struct bufio *bio, sv request_path)
{
    struct file *f;
    if (!sv_starts_with(request_path, "/tree/")) {
        throw_403(bio);
        return;
    }

    if (path_depth(request_path) < 1) {
        throw_403(bio);
        return;
    }

    if (htest_dir(h, sv_strip_prefix(request_path, "/tree/")) > 0 &&
        request_path.data[request_path.count - 1] != '/') {
        redir_with_slash(bio, request_path);
        return;
    }

    f = hopen_file(h, sv_strip_prefix(request_path, "/tree/"), HF_READ);
    if (HFE_ERROR(f) || f == HFE_NOTEXISTS) {
        throw_404(bio);
        return;
    }

    if (his_dir(f)) {
        begin_200(bio, request_path, "text/html");
        send_dir(h, bio, f, request_path);
    } else {
        begin_200(bio, request_path, NULL);
        send_file(bio, f);
    }
}

void http_connection(struct handler *h, struct bufio *bio)
{
    struct http_request request = {0};
    sv method, requested_path, query;

    set_timeout(h, DEFAULT_TIMEOUT);
    if (parse_http_request(h, &request, bio) < 0) return;

    parse_request_line(h, request.request_line,
                       &method, &requested_path, &query);

    set_timeout(h, DEFAULT_TIMEOUT);
    if (sv_eq_cstr(method, "GET")) {
        get_method(h, bio, requested_path);
        return;
    }

    throw_400(bio);
}
