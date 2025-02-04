#include <stdio.h>
#include <string.h>

#include "sv.h"

#include "server_handler.h"
#include "mime-types.h"

#define shift_args(argc, argv) __shift_args(&argc, &argv)
const char *__shift_args(int *argc, const char ***argv)
{
    if (*argc == 0) return NULL;
    (*argc)--;
    return *(*argv)++;
}

int main(int argc, const char *argv[])
{
    int port = 8080;
    server_handler sh;
    const char *arg;
    const char *cert = NULL, *key = NULL;

    init_mime_types();

    shift_args(argc, argv);
    for (;;) {
        arg = shift_args(argc, argv);
        if (arg == NULL) break;
        if (strcmp(arg, "-C") == 0) {
            arg = shift_args(argc, argv);
            cert = arg;
            if (arg == NULL) {
                fprintf(stderr, "ERROR: file expected\n");
                return 1;
            }
        } else if (strcmp(arg, "-K") == 0) {
            arg = shift_args(argc, argv);
            key = arg;
            if (arg == NULL) {
                fprintf(stderr, "ERROR: file expected\n");
                return 1;
            }
        } else if (strcmp(arg, "-p") == 0) {
            arg = shift_args(argc, argv);
            if (arg == NULL) {
                fprintf(stderr, "ERROR: port number expected\n");
                return 1;
            }
            port = atoi(arg);
        } else {
            fprintf(stderr, "ERROR: unknown argument: %s\n", arg);
            return 1;
        }
    }

    sh = sh_new();
    if (cert && key) {
        sh_set_cert_and_key(sh, cert, key);
    }

    sh_set_timeout(sh, 30000);
    if (sh_listen_connections(sh, port) < 0) {
        return 1;
    }
    sh_free(sh);
    deinit_mime_types();

    return 0;
}
