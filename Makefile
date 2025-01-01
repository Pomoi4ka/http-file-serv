PKG_CFLAGS=$(shell pkg-config --cflags openssl)
CFLAGS=-Wall -Wextra -std=c89 -pedantic -pipe -ggdb -m32
INCLUDES=-Isrc/libco
LIBS=$(shell pkg-config --libs openssl)

http-serv: src/main.c src/server_handler.c src/rb-tree.c src/da.h \
		src/connection.c src/libco.o \
		src/bufio.c src/sv.c src/http_connection.c \
		src/file.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ src/file.c src/http_connection.c src/sv.c src/bufio.c src/main.c src/server_handler.c src/rb-tree.c src/connection.c $(LIBS) src/libco.o

src/libco.o:
	$(CC) -m32 -c -o $@ src/libco/libco.c
