PKG_CFLAGS=$(shell pkg-config --cflags openssl)
ARCHFLAGS=
CFLAGS=-Wall -Wextra -std=c89 -pedantic -pipe -ggdb
INCLUDES=-Isrc/libco
LIBS=$(shell pkg-config --libs openssl)

SOURCES= src/main.c src/server_handler.c src/rb-tree.c src/da.h \
		src/connection.c src/libco.o \
		src/bufio.c src/sv.c src/http_connection.c \
		src/file.c src/handler.c src/mime-types.c

http-serv: $(SOURCES)
	$(CC) $(ARCHFLAGS) $(CFLAGS) $(INCLUDES) -o $@ $(SOURCES) $(LIBS)

src/libco.o:
	$(CC) $(ARCHFLAGS) -c -o $@ src/libco/libco.c
