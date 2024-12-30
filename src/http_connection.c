#include "bufio.h"

#include <string.h>

void http_connection(struct bufio *bio)
{
    const char *msg = "HTTP/1.1 200\r\n"
        "Connection: close\r\n\r\n"
        "Jokdoedk!";

    bio_send(bio, msg, strlen(msg));
    bio_flush(bio);
}
