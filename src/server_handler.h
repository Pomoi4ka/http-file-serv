#ifndef SERVER_HANDLER_H_
#define SERVER_HANDLER_H_

typedef struct server_handler *server_handler;

server_handler sh_new(void);
int sh_listen_connections(server_handler, int port);
void sh_free(server_handler);
void sh_set_timeout(server_handler, int timeout);
void sh_set_cert_and_key(server_handler sh, const char *, const char *);

#endif
