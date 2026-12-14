CC = gcc
CFLAGS = -Wall -Wextra -O2 -Werror

all: server client

server: src/server.c
	$(CC) $(CFLAGS) -o udp_dns_server src/server.c

client: src/client.c
	$(CC) $(CFLAGS) -o udp_dns_client src/client.c

clean:
	rm -f udp_dns_server udp_dns_client
