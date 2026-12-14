#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>
#include <sys/wait.h>

#define MAXBUF 1024
#define DEFAULT_PORT "12345"
#define DEFAULT_ADDR "0.0.0.0"
#define DEFAULT_LOGFILE "/tmp/lab2.log"

static volatile sig_atomic_t running = 1;
static volatile sig_atomic_t print_stats = 0;

static unsigned long success_count = 0;
static unsigned long error_count = 0;
static time_t start_time;

static FILE *logfile = NULL;
static int wait_seconds = 0;

int set_nonblocking(int sockfd) {
    int flags = fcntl(sockfd, F_GETFL, 0);
    if (flags == -1) return -1;
    return fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);
}

static void log_msg(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    if (logfile) {
        vfprintf(logfile, fmt, args);
        fflush(logfile);
    }
    va_end(args);

    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
}

static void sig_handler(int signo) {
    if (signo == SIGINT || signo == SIGTERM || signo == SIGQUIT) {
        running = 0;
    } else if (signo == SIGUSR1) {
        print_stats = 1;
    }
}

static void setup_signal_handlers(void) {
    struct sigaction sa;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sa.sa_handler = sig_handler;

    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGQUIT, &sa, NULL);
    sigaction(SIGUSR1, &sa, NULL);

    sa.sa_handler = SIG_IGN;
    sigaction(SIGCHLD, &sa, NULL);
}

static void print_statistics(void) {
    time_t now = time(NULL);
    double uptime = difftime(now, start_time);
    log_msg("=== Statistics ===\n");
    log_msg("Uptime: %.0f seconds\n", uptime);
    log_msg("Successful requests: %lu\n", success_count);
    log_msg("Errored requests: %lu\n", error_count);
    log_msg("==================\n");
}

static void handle_client(int sockfd, struct sockaddr_storage *client_addr, socklen_t client_len, char *buf, ssize_t len) {
    if (wait_seconds > 0) {
        sleep(wait_seconds);
    }

    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else {
        buf[len] = '\0';
    }

    char *hostname = buf;

    char host[NI_MAXHOST], service[NI_MAXSERV];
    if (getnameinfo((struct sockaddr *)client_addr, client_len,
                    host, sizeof(host),
                    service, sizeof(service),
                    NI_NUMERICHOST | NI_NUMERICSERV) == 0) {
        log_msg("Received request from %s:%s\n", host, service);
    }

    struct addrinfo hints, *res, *p;
    int gai_err;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    gai_err = getaddrinfo(hostname, NULL, &hints, &res);

    char sendbuf[MAXBUF + 4];
    if (gai_err != 0) {
        snprintf(sendbuf, sizeof(sendbuf), "ERROR %d\n", gai_err);
        error_count++;
    } else {
        char iplist[MAXBUF - 2] = "";
        char ipstr[INET6_ADDRSTRLEN];
        for (p = res; p != NULL; p = p->ai_next) {
            void *addr;
            if (p->ai_family == AF_INET) {
                struct sockaddr_in *ipv4 = (struct sockaddr_in *)p->ai_addr;
                addr = &(ipv4->sin_addr);
            } else if (p->ai_family == AF_INET6) {
                struct sockaddr_in6 *ipv6 = (struct sockaddr_in6 *)p->ai_addr;
                addr = &(ipv6->sin6_addr);
            } else {
                continue;
            }
            inet_ntop(p->ai_family, addr, ipstr, sizeof(ipstr));
            if (strlen(iplist) + strlen(ipstr) + 2 < sizeof(iplist)) {
                if (strlen(iplist) > 0) strcat(iplist, " ");
                strcat(iplist, ipstr);
            }
        }
        freeaddrinfo(res);
        snprintf(sendbuf, sizeof(sendbuf), "%s\n", iplist);
        success_count++;
    }

    sendto(sockfd, sendbuf, strlen(sendbuf), 0, (struct sockaddr *)client_addr, client_len);
}

int main(int argc, char *argv[]) {
    const char *addr = getenv("LAB2ADDR");
    if (!addr) addr = DEFAULT_ADDR;
    const char *port = getenv("LAB2PORT");
    if (!port) port = DEFAULT_PORT;
    const char *logpath = getenv("LAB2LOGFILE");
    if (!logpath) logpath = DEFAULT_LOGFILE;
    const char *env_wait = getenv("LAB2WAIT");
    if (env_wait) wait_seconds = atoi(env_wait);

    int opt;
    int daemon_mode = 0;

    while ((opt = getopt(argc, argv, "w:dhl:a:p:v")) != -1) {
        switch (opt) {
            case 'w':
                wait_seconds = atoi(optarg);
                break;
            case 'd':
                daemon_mode = 1;
                break;
            case 'l':
                logpath = optarg;
                break;
            case 'a':
                addr = optarg;
                break;
            case 'p':
                port = optarg;
                break;
            case 'v':
                printf("Server version 1.0\n");
                exit(0);
            case 'h':
            default:
                printf("Usage: %s [-w N] [-d] [-l logfile] [-a address] [-p port] [-v] [-h]\n", argv[0]);
                exit(0);
        }
    }

    logfile = fopen(logpath, "a");
    if (!logfile) {
        perror("fopen log file");
        logfile = stderr;
    }

    if (daemon_mode) {
        if (daemon(0, 0) < 0) {
            perror("daemon");
            exit(1);
        }
    }

    setup_signal_handlers();

    struct addrinfo hints, *res;
    int sockfd;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_flags = AI_PASSIVE;

    int err = getaddrinfo(addr, port, &hints, &res);
    if (err != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(err));
        exit(1);
    }

    sockfd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (sockfd < 0) {
        perror("socket");
        exit(1);
    }

    int optval = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        exit(1);
    }

    if (bind(sockfd, res->ai_addr, res->ai_addrlen) < 0) {
        perror("bind");
        exit(1);
    }

    if (set_nonblocking(sockfd) == -1) {
        perror("Failed to set non-blocking mode");
    }

    freeaddrinfo(res);
    start_time = time(NULL);

    log_msg("Server started on %s:%s\n", addr, port);

    while (running) {
        struct sockaddr_storage client_addr;
        socklen_t client_len = sizeof(client_addr);
        char buf[MAXBUF];
        ssize_t len = recvfrom(sockfd, buf, sizeof(buf) - 1, 0,
                               (struct sockaddr *)&client_addr, &client_len);
        if (len < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            if (errno == EINTR) {
                if (!running) break;
                else continue;
            }
            perror("recvfrom error");
            break;
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            continue;
        } else if (pid == 0) {
            handle_client(sockfd, &client_addr, client_len, buf, len);
            if (logfile && logfile != stderr) fclose(logfile);
            exit(0);
        }
    }

    if (print_stats) {
        print_statistics();
    }

    log_msg("\nServer shutting down\n");
    if (logfile && logfile != stderr) fclose(logfile);
    close(sockfd);
    return 0;
}
