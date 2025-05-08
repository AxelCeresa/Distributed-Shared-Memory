#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <unistd.h>
#include "network.h"


/* Safe-read function waiting for exactly 'count'
 * bytes read before returning */
size_t full_read(int fd, void *buf, size_t count) {
	size_t n, temp;

	n = 0;
	while(n < count) {
		if((temp = read(fd, buf + n, count - n)) < 0)
			return temp;

		n += temp;
	}
	return n;
}


/* Safe-write function waiting for exactly 'count'
 * bytes written before returning */
size_t full_write(int fd, void *buf, size_t count) {
	size_t n, temp;

	n = 0;
	while(n < count) {
		if((temp = write(fd, buf + n, count - n)) < 0)
			return temp;

		n += temp;
	}
	return n;
}


int init_accept_socket(int port) {
	int fd;
	struct sockaddr_in sa_server = {
		.sin_family = AF_INET,
		.sin_port = htons(port),
		.sin_addr.s_addr = INADDR_ANY
	};

	if((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
		perror("socket");
		return -1;
	}

	if(bind(fd, (struct sockaddr *) &sa_server, sizeof(sa_server)) < 0) {
		close(fd);
		perror("bind");
		return -1;
	}

	if(listen(fd, MAX_WAITING) < 0) {
		close(fd);
		perror("listen");
		return -1;
	}

	return fd;
}


int init_communication_socket(u_long ip_addr, u_short port) {
	int fd;
	struct sockaddr_in sa_serveur = {
		.sin_family = AF_INET,
		.sin_port = htons(port),
		.sin_addr.s_addr = htonl(ip_addr),
	};

	if((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
		perror("socket");
		return -1;
	}

	/* Multiple attempts to connect to the server if it
	 * isn't fully initialized yet */
	int attempts = 5;
	while (attempts > 0) {
		if (connect(fd, (struct sockaddr*) &sa_serveur, sizeof(sa_serveur)) == 0) {
			break;
		}
		attempts--;
		sleep(1);
	}

	/* Can't connect to the server */
	if(attempts == 0) {
		close(fd);
		perror("connect");
		return -1;
	}

	/* Nagle effect prevention */
	int flag = 1;
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *) &flag, sizeof(int));

	return fd;
}
