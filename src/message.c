#include "message.h"
#include "network.h"
#include <netinet/in.h>
#include <stdint.h>

int send_req_connection(u_long ip_addr, u_short port){
	int fd = init_communication_socket(ip_addr, port);
	if (fd < 0){
		return fd;
	}
	uint8_t message = REQ_CONNECTION;
	int val = full_write(fd, &message, sizeof(uint8_t));
	if (val < 0) return val;

	uint64_t clock = 0;
	val = full_write(fd, &clock, sizeof(uint64_t));
	if (val < 0) return val;
	
	return fd;
}

int send_rep_connection(int fd, uint64_t size_dsm, int nb_sites, struct sockaddr_in* ips, int nb_pages, int* owners, uint64_t clock){
	int val;
	uint8_t message = REP_CONNECTION;

	val = full_write(fd, &message, sizeof(uint8_t));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &size_dsm, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &nb_sites, sizeof(int));
	if (val < 0) return val;

	uint16_t port;
	uint32_t ip;
	for (int i = 0; i < nb_sites; i++){
		port = htons(ips[i].sin_port);
        ip = htonl(ips[i].sin_addr.s_addr);

		val = full_write(fd, &port, sizeof(uint16_t));
		if (val < 0) return val;

		val = full_write(fd, &ip, sizeof(uint32_t));
		if (val < 0) return val;
	}

	val = full_write(fd, owners, sizeof(int)*nb_pages);
	if (val < 0) return val;

	return 0;
}

/*
int send_new_site(int* id_sites, int nb_sites, int id, uint64_t clock){
	int val;
	uint8_t message = NEW_SITE;

	for (int i = 1; i < nb_sites; i++){
		val = full_write(id_sites[i], &message, sizeof(uint8_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &clock, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &id, sizeof(int));
		if (val < 0) return val;
	}

	return 0;
}

int send_hello(int fd, int id, uint64_t clock){
	int val;
	uint8_t message = HELLO;

	val = full_write(fd, &message, sizeof(uint8_t));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &id, sizeof(int));
	if (val < 0) return val;	

	return 0;
}
*/

// Decider si on met l'id du site actuel en parametre ou si on met -1 dans la case associee au site
int send_req_mutex(int* id_sites, int nb_sites, uint8_t mode, uint64_t offset, uint64_t size, uint64_t clock){
	int val;
	uint8_t message = REQ_MUTEX;

	for (int i = 1; i < nb_sites; i++){
		val = full_write(id_sites[i], &message, sizeof(uint8_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &clock, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &mode, sizeof(uint8_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &offset, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &size, sizeof(uint64_t));
		if (val < 0) return val;
	}

	return 0;
}

int send_rep_mutex(int fd, uint64_t clock){
	int val;
	uint8_t message = REP_MUTEX;

	val = full_write(fd, &message, sizeof(uint8_t));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(uint64_t));
	if (val < 0) return val;

	return 0;
}

int send_req_page(int fd, int id_page, uint64_t clock){
	int val;
	uint8_t message = REQ_PAGE;

	val = full_write(fd, &message, sizeof(uint8_t));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &id_page, sizeof(int));
	if (val < 0) return val;	

	return 0;
}

int send_rep_page(int fd, int id_page, char* page, int size_page, uint64_t clock){
	int val;
	uint8_t message = REP_PAGE;

	val = full_write(fd, &message, sizeof(uint8_t));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	val = full_write(fd, page, size_page);
	if (val < 0) return val;	

	return 0;
}

// Decider si on met l'id du site actuel en parametre ou si on met -1 dans la case associee au site
int send_invalidate(int* id_sites, int nb_sites, int id_page, uint64_t clock){
	int val;
	uint8_t message = INVALIDATE;

	for (int i = 1; i < nb_sites; i++){
		val = full_write(id_sites[i], &message, sizeof(uint8_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &clock, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &id_page, sizeof(int));
		if (val < 0) return val;
	}

	return 0;
}

// Decider si on met l'id du site actuel en parametre ou si on met -1 dans la case associee au site
int send_end(int* id_sites, int nb_sites, int nb_pages, int* id_pages, char** pages, int size_page, uint64_t clock){
	int val;
	uint8_t message = END;

	for (int i = 1; i < nb_sites; i++){
		val = full_write(id_sites[i], &message, sizeof(uint8_t));
		if (val < 0) return val;

		val = full_write(id_sites[i], &clock, sizeof(uint64_t));
		if (val < 0) return val;

		for (int j = 0; j < nb_pages; j++){
			val = full_write(id_sites[i], id_pages+j, sizeof(int));
			if (val < 0) return val;

			val = full_write(id_sites[i], pages[j], size_page);
			if (val < 0) return val;
		}
	}

	return 0;
}