#include "message.h"
#include "network.h"
#include <netinet/in.h>

int send_req_connection(u_long ip_addr, u_short port){
	int fd = init_communication_socket(ip_addr, port);
	if (fd < 0){
		return fd;
	}
	short message = REQ_CONNECTION;
	int val = full_write(fd, &message, sizeof(short)); // A voir comment on l'envoie (char, short ...)
	if (val < 0){
		return val;
	}
	return fd;
}

int send_rep_connection(int fd, unsigned long size_dsm, struct sockaddr_in* ips, int* owners, int nb_sites, unsigned long clock){
	int val;
	short message = REP_CONNECTION;

	val = full_write(fd, &message, sizeof(short));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(unsigned long));
	if (val < 0) return val;

	val = full_write(fd, &size_dsm, sizeof(unsigned long));
	if (val < 0) return val;

	val = full_write(fd, &nb_sites, sizeof(int));
	if (val < 0) return val;

	for (int i = 0; i < nb_sites; i++){
		val = full_write(fd, ips+i, sizeof(struct sockaddr_in));
		if (val < 0) return val;

		val = full_write(fd, owners+i, sizeof(int));
		if (val < 0) return val;
	}

	return 0;
}

// Decider si on met l'id du site actuel en parametre ou si on met -1 dans la case associee au site
int send_new_site(int* id_sites, int nb_sites, int id, unsigned long clock){
	int val;
	short message = NEW_SITE;

	for (int i = 0; i < nb_sites; i++){
		if (id_sites[i] != -1){
			val = full_write(id_sites[i], &message, sizeof(short));
			if (val < 0) return val;

			val = full_write(id_sites[i], &clock, sizeof(unsigned long));
			if (val < 0) return val;

			val = full_write(id_sites[i], &id, sizeof(int));
			if (val < 0) return val;
		}
	}

	return 0;
}

int send_hello(int fd, int id, unsigned long clock){
	int val;
	short message = HELLO;

	val = full_write(fd, &message, sizeof(short));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(unsigned long));
	if (val < 0) return val;

	val = full_write(fd, &id, sizeof(int));
	if (val < 0) return val;	

	return 0;
}

// Decider si on met l'id du site actuel en parametre ou si on met -1 dans la case associee au site
int send_req_mutex(int* id_sites, int nb_sites, short mode, unsigned long offset, unsigned long size, unsigned long clock){
	int val;
	short message = REQ_MUTEX;

	for (int i = 0; i < nb_sites; i++){
		if (id_sites[i] != -1){
			val = full_write(id_sites[i], &message, sizeof(short));
			if (val < 0) return val;

			val = full_write(id_sites[i], &clock, sizeof(unsigned long));
			if (val < 0) return val;

			val = full_write(id_sites[i], &mode, sizeof(short));
			if (val < 0) return val;

			val = full_write(id_sites[i], &offset, sizeof(unsigned long));
			if (val < 0) return val;

			val = full_write(id_sites[i], &size, sizeof(unsigned long));
			if (val < 0) return val;
		}
	}

	return 0;
}

int send_rep_mutex(int fd, unsigned long clock){
	int val;
	short message = REP_MUTEX;

	val = full_write(fd, &message, sizeof(short));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(unsigned long));
	if (val < 0) return val;

	return 0;
}

int send_req_page(int fd, int id_page, unsigned long clock){
	int val;
	short message = REQ_PAGE;

	val = full_write(fd, &message, sizeof(short));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(unsigned long));
	if (val < 0) return val;

	val = full_write(fd, &id_page, sizeof(int));
	if (val < 0) return val;	

	return 0;
}

int send_rep_page(int fd, int id_page, char* page, int size_page, unsigned long clock){
	int val;
	short message = REP_PAGE;

	val = full_write(fd, &message, sizeof(short));
	if (val < 0) return val;

	val = full_write(fd, &clock, sizeof(unsigned long));
	if (val < 0) return val;

	val = full_write(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	val = full_write(fd, page, size_page);
	if (val < 0) return val;	

	return 0;
}

// Decider si on met l'id du site actuel en parametre ou si on met -1 dans la case associee au site
int send_invalidate(int* id_sites, int nb_sites, int id_page, unsigned long clock){
	int val;
	short message = INVALIDATE;

	for (int i = 0; i < nb_sites; i++){
		if (id_sites[i] != -1){
			val = full_write(id_sites[i], &message, sizeof(short));
			if (val < 0) return val;

			val = full_write(id_sites[i], &clock, sizeof(unsigned long));
			if (val < 0) return val;

			val = full_write(id_sites[i], &id_page, sizeof(int));
			if (val < 0) return val;
		}
	}

	return 0;
}

// Decider si on met l'id du site actuel en parametre ou si on met -1 dans la case associee au site
int send_end(int* id_sites, int nb_sites, int nb_pages, int* id_pages, char** pages, int size_page, unsigned long clock){
	int val;
	short message = END;

	for (int i = 0; i < nb_sites; i++){
		if (id_sites[i] != -1){
			val = full_write(id_sites[i], &message, sizeof(short));
			if (val < 0) return val;

			val = full_write(id_sites[i], &clock, sizeof(unsigned long));
			if (val < 0) return val;

			for (int j = 0; j < nb_pages; j++){
				val = full_write(id_sites[i], id_pages+j, sizeof(int));
				if (val < 0) return val;

				val = full_write(id_sites[i], pages[j], size_page);
				if (val < 0) return val;
			}
		}
	}

	return 0;
}