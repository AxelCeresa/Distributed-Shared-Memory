#include <arpa/inet.h>
#include <unistd.h>
#include <sys/socket.h>

#include "network.h"



size_t full_read(int fd, char *buf, size_t count) {
    size_t n, temp;

    n = 0;
    while(n < count) {
        if((temp = read(fd, buf + n, count - n)) < 0)
            return temp;

        n += temp;
    }
    return n;
}



size_t full_write(int fd, char *buf, size_t count) {
    size_t n, temp;

    n = 0;
    while(n < count) {
        if((temp = write(fd, buf + n, count - n)) < 0)
            return temp;

        n += temp;
    }
    return n;
}



int init_listen_socket(int port) {
    int fd;
    struct sockaddr_in sa_server = { .sin_family = AF_INET,
                                     .sin_port = htons(port),
                                     .sin_addr.s_addr = INADDR_ANY };

    if((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("socket");
        exit(1);
    }

    if(bind(fd, (struct sockaddr *) sa_server, sizeof(sa_server)) < 0) {
        perror("bind");
        exit(2);
    }

    if(listen(fd, MAX_WAITING) < 0) {
        perror("listen");
        exit(3);
    }

    return fd;
}
