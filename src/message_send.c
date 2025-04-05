#include "message_send.h"
#include "network.h"
#include "message.h"
#include "data_dsm.h"


int send_req_connection(u_long ip_addr, u_short port){
	int fd = init_communication_socket(ip_addr, port);
	if (fd < 0){
		return fd;
	}
	msg_t message = REQ_CONNECTION;
	int val = full_write(fd, &message, sizeof(msg_t));
	if (val < 0) return val;

	uint64_t my_clock = 0;
	val = full_write(fd, &my_clock, sizeof(uint64_t));
	if (val < 0) return val;
	
	return fd;
}


int send_rep_connection(int fd){
	int val;
	msg_t message = REP_CONNECTION;

	val = full_write(fd, &message, sizeof(msg_t));
	if (val < 0) return val;

	val = full_write(fd, &my_clock, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &my_dsm.size, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &nb_sites, sizeof(int));
	if (val < 0) return val;

	uint16_t port;
	uint32_t ip;
	for (int i = 0; i < nb_sites; i++){
		port = htons(sockaddr_list[i].sin_port);
        ip = htonl(sockaddr_list[i].sin_addr.s_addr);

		val = full_write(fd, &port, sizeof(uint16_t));
		if (val < 0) return val;

		val = full_write(fd, &ip, sizeof(uint32_t));
		if (val < 0) return val;
	}

	val = full_write(fd, page_infos.owner, sizeof(int)*my_dsm.nb_pages);
	if (val < 0) return val;

	val = full_write(fd, page_infos.clock, sizeof(int)*my_dsm.nb_pages);
	if (val < 0) return val;

	return 0;
}


int send_req_mutex(uint8_t mode, uint64_t offset, uint64_t size){
	int val;
	msg_t message = REQ_MUTEX;

	for (int i = 1; i < nb_sites; i++){
		val = full_write(fd_site[i], &message, sizeof(msg_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &my_clock, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &mode, sizeof(msg_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &offset, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &size, sizeof(uint64_t));
		if (val < 0) return val;
	}

	return 0;
}


int send_rep_mutex(int fd){
	int val;
	msg_t message = REP_MUTEX;

	val = full_write(fd, &message, sizeof(msg_t));
	if (val < 0) return val;

	val = full_write(fd, &my_clock, sizeof(uint64_t));
	if (val < 0) return val;

	return 0;
}


int send_req_page(int fd, int id_page){
	int val;
	msg_t message = REQ_PAGE;

	val = full_write(fd, &message, sizeof(msg_t));
	if (val < 0) return val;

	val = full_write(fd, &my_clock, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &id_page, sizeof(int));
	if (val < 0) return val;	

	return 0;
}


int send_rep_page(int fd, int id_page, char* page){
	int val;
	msg_t message = REP_PAGE;

	val = full_write(fd, &message, sizeof(msg_t));
	if (val < 0) return val;

	val = full_write(fd, &my_clock, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_write(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	val = full_write(fd, page, SIZE_PAGE);
	if (val < 0) return val;	

	return 0;
}


int send_invalidate(int id_page){
	int val;
	msg_t message = INVALIDATE;

	for (int i = 1; i < nb_sites; i++){
		val = full_write(fd_site[i], &message, sizeof(msg_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &my_clock, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &id_page, sizeof(int));
		if (val < 0) return val;
	}

	return 0;
}


int send_end(int* id_pages, char** pages){
	int val;
	msg_t message = END;

	for (int i = 1; i < nb_sites; i++){
		val = full_write(fd_site[i], &message, sizeof(msg_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &my_clock, sizeof(uint64_t));
		if (val < 0) return val;

		val = full_write(fd_site[i], &my_dsm.nb_pages, sizeof(int));
		if (val < 0) return val;

		for (int j = 0; j < my_dsm.nb_pages; j++){
			val = full_write(fd_site[i], id_pages+j, sizeof(int));
			if (val < 0) return val;

			val = full_write(fd_site[i], pages[j], SIZE_PAGE);
			if (val < 0) return val;
		}
	}

	return 0;
}

int send_thread_poll(int fd){
	int val;
	msg_t message = THREAD_POLL;

	val = full_write(fd, &message, sizeof(msg_t));
	if (val < 0) return val;

	val = full_write(fd, &my_clock, sizeof(uint64_t));
	if (val < 0) return val;

	return 0;
}

int send_panic(int fd_banned){
	int val;
	msg_t message = PANIC;

	for (int i = 1; i < nb_sites; i++){
		// Don't send back the PANIC message if received from a site
		if (fd_banned != fd_site[i]){
			val = full_write(fd_site[i], &message, sizeof(msg_t));
			if (val < 0) return val;

			val = full_write(fd_site[i], &my_clock, sizeof(uint64_t));
			if (val < 0) return val;
		}
	}

	return 0;
}