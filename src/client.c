#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/socket.h>
#include <arpa/inet.h>

#define MAXBUF 1024
#define DEFAULT_ADDR "127.0.0.1"
#define DEFAULT_PORT "12345"

void usage(const char *prog) {
    printf("Usage: %s [-a address] [-p port] [-v] [-h] <hostname>\n", prog);
    printf("Options:\n");
    printf("  -a address  Server IP address (default %s)\n", DEFAULT_ADDR);
    printf("  -p port     Server port (default %s)\n", DEFAULT_PORT);
    printf("  -v          Show version\n");
    printf("  -h          Show this help\n");
}

int main(int argc, char *argv[]) {
    const char *addr = getenv("LAB2ADDR");
    if (!addr) addr = DEFAULT_ADDR;

    const char *port = getenv("LAB2PORT");
    if (!port) port = DEFAULT_PORT;

    int opt;
    while ((opt = getopt(argc, argv, "a:p:vh")) != -1) {
        switch (opt) {
            case 'a': addr = optarg; break;
            case 'p': port = optarg; break;
            case 'v':
                printf("Version 1.0\nAuthor: Shangina Elizaveta\nTask: 19 + UDP & fork\n");
                return 0;
            case 'h':
            default:
                usage(argv[0]);
                return 0;
        }
    }

    if (optind >= argc) {
        fprintf(stderr, "Error: hostname argument required\n");
        usage(argv[0]);
        return 1;
    }

    const char *hostname = argv[optind];

    struct addrinfo hints, *res;
    int sockfd;
    char buf[MAXBUF];
    ssize_t n;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;

    int err = getaddrinfo(addr, port, &hints, &res);
    if (err != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(err));
        return 1;
    }

    sockfd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (sockfd < 0) {
        perror("socket");
        freeaddrinfo(res);
        return 1;
    }

    snprintf(buf, sizeof(buf), "%s\n", hostname);
    n = sendto(sockfd, buf, strlen(buf), 0, res->ai_addr, res->ai_addrlen);
    if (n < 0) {
        perror("sendto");
        freeaddrinfo(res);
        close(sockfd);
        return 1;
    }

    struct sockaddr_storage src_addr;
    socklen_t src_len = sizeof(src_addr);
    n = recvfrom(sockfd, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&src_addr, &src_len);
    if (n < 0) {
        perror("recvfrom");
        freeaddrinfo(res);
        close(sockfd);
        return 1;
    }

    buf[n] = '\0';
    printf("%s", buf);

    freeaddrinfo(res);
    close(sockfd);
    return 0;
}
