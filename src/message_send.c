#include "dsm_data.h"
#include "message.h"
#include "network.h"


/* Send the message TAG and the clock */
static inline int send_header(msg_t msg, int fd) {
	int check;

	check = full_write(fd, &msg, sizeof(msg_t));
	if (check < 0) return check;
	
	check = full_write(fd, &(dsm.clock), sizeof(uint64_t));
	if (check < 0) return check;

	return 0;
}


int send_req_connection(int fd) {
	return send_header(fd, REQ_CONNECTION);
}


int send_rep_connection(int fd) {
	int check;
	uint16_t port;
	uint32_t ip;

	check = send_header(fd, REP_CONNECTION);
	if(check < 0) return check;

	check = full_write(fd, &(dsm.size), sizeof(uint64_t));
	if (check < 0) return check;

	check = full_write(fd, &(dsm.nb_sites), sizeof(int));
	if (check < 0) return check;

	for(int i = 0; i < dsm.nb_sites; i++) {
		port = htons(dsm.addr_list[i].sin_port);
        ip = htonl(dsm.addr_list[i].sin_addr.s_addr);

		check = full_write(fd, &port, sizeof(uint16_t));
		if (check < 0) return check;

		check = full_write(fd, &ip, sizeof(uint32_t));
		if (check < 0) return check;
	}

	check = full_write(fd, page_infos.owners, sizeof(int) * page_infos.nb_pages);
	if (check < 0) return check;

	check = full_write(fd, page_infos.clock, sizeof(int) * page_infos.nb_pages);
	if (check < 0) return check;

	return 0;
}

/* a changer, vu qu'on peut demander un req mutex a une personne cible
 * si la personne vient de se rajouter */
int send_req_mutex() {
	int check;

	for(int i = 1; i < dsm.nb_sites; i++) {
		check = send_header(dsm.fd_list[i], REQ_MUTEX);
		if(check < 0) return check;

		check = full_write(dsm.fd_list[i], &(dsm_mutex.access_mode), sizeof(char));
		if (check < 0) return check;

		check = full_write(dsm.fd_list[i], dsm_mutex.dsm_requested, 2 * sizeof(uint64_t));
		if (check < 0) return check;
	}

	return 0;
}


int send_rep_mutex(int fd) {
	return send_header(fd, REP_MUTEX);
}


int send_req_page(int fd, int id_page) {
	int check;

	check = send_header(fd, REQ_PAGE);
	if(check < 0) return check;

	check = full_write(fd, &id_page, sizeof(int));
	if(check < 0) return check;	

	return 0;
}


int send_rep_page(int fd, int id_page) {
	int check;
	void *addr = dsm.addr + (id_page * page_infos.PAGE_SIZE);

	check = send_header(fd, REP_PAGE);
	if(check < 0) return check;

	check = full_write(fd, &id_page, sizeof(int));
	if (check < 0) return check;

	check = full_write(fd, addr, page_infos.PAGE_SIZE);
	if (check < 0) return check;

	return 0;
}


int send_invalidate(int id_page) {
	int check;

	for(int i = 1; i < dsm.nb_sites; i++) {
		check = send_header(dsm.fd_list[i], INVALIDATE);
		if(check < 0) return check;

		check = full_write(dsm.fd_list[i], &id_page, sizeof(int));
		if(check < 0) return check;

		check = full_write(dsm.fd_list[i], &(page_infos.clock[id_page]), sizeof(int));
		if(check < 0) return check;
	}

	return 0;
}


/* A verif */
int send_end(int *id_pages, char **pages){
	int check;

	for(int i = 1; i < dsm.nb_sites; i++) {
		check = send_header(dsm.fd_list[i], END);
		if(check < 0) return check;

		check = full_write(dsm.fd_list[i], &page_infos.nb_pages, sizeof(int));
		if (check < 0) return check;

		for (int j = 0; j < page_infos.nb_pages; j++){
			check = full_write(dsm.fd_list[i], id_pages+j, sizeof(int));
			if (check < 0) return check;

			check = full_write(dsm.fd_list[i], pages[j], page_infos.PAGE_SIZE);
			if (check < 0) return check;
		}
	}

	return 0;
}


int send_thread_poll(int fd) {
	return send_header(fd, THREAD_POLL);
}


/* A verif */
int send_panic(int fd_banned){
	msg_t message = PANIC;
	int check;

	for(int i = 1; i < dsm.nb_sites; i++) {
		// Don't send back the PANIC message if received from a site
		if(fd_banned != dsm.fd_list[i]) {
			check = full_write(dsm.fd_list[i], &message, sizeof(msg_t));
			if (check < 0) return check;

			check = full_write(dsm.fd_list[i], &(dsm.clock), sizeof(uint64_t));
			if (check < 0) return check;
		}
	}

	return 0;
}
