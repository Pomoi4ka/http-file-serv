#include <stdio.h>

#include "server_handler.h"

int main(void)
{
    int port = 8080;
    server_handler sh;

    sh = sh_new();
    if (sh_listen_connections(sh, port) < 0) {
        return 1;
    }
    sh_free(sh);

    return 0;
}
