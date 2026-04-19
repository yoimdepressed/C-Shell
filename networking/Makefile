CC = gcc
CFLAGS = -Wall -g
TARGETS = client server

all: $(TARGETS)

client: client.c sham.h
	$(CC) $(CFLAGS) -o client client.c -lcrypto

server: server.c sham.h
	$(CC) $(CFLAGS) -o server server.c -lcrypto

clean:
	rm -f $(TARGETS) *.o
