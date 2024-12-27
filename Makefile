PKG_CFLAGS=$(shell pkg-config --cflags openssl)
CFLAGS=-Wall -Wextra -std=c89 -pedantic -pipe -ggdb
INCLUDES=-Isrc/libco
LIBS=$(shell pkg-config --libs openssl)

http-serv: src/main.c src/server_handler.c src/rb-tree.c src/da.h src/libco.o
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ src/main.c src/server_handler.c src/rb-tree.c $(LIBS) src/libco.o

src/libco.o:
	$(CC) -c -o $@ src/libco/libco.c
