#include "dsm_data.h"
#include "message.h"
#include "message_send.h"
#include "network.h"


/* Send the message's tag and the clock
 * header used in most of the following functions */
static inline int send_header(int fd, msg_t msg) {
	int check;

	check = full_write(fd, &msg, sizeof(msg_t));
	if (check < 0) return check;
	
	check = full_write(fd, &(dsm.clock), sizeof(uint64_t));
	if (check < 0) return check;

	return 0;
}


/*******************************************************************************
								NETWORK MESSAGES
*******************************************************************************/


/* Once the TCP connection is done, send the listening port
 * and 'N' if the site is new in the system (called in connect_dsm)
 * or 'E' if the site already exists in the system (called in recv_rep_connection) */
int send_initialisation(int fd, char instruction) {
	int check;

	unsigned short network_port = htons(dsm.listening_port);
	check = full_write(fd, &network_port, sizeof(short));
	if (check < 0) return check;

	check = full_write(fd, &instruction, sizeof(char));
	if (check < 0) return check;

	return 0;
}


/* Allow a new site in the network :
 * called only in recv_req_connection() */
int send_rep_connection(int fd) {
	int check;
	uint16_t port;
	uint32_t ip;

	check = full_write(fd, &(dsm.size), sizeof(uint64_t));
	if (check < 0) return check;

	check = full_write(fd, &(dsm.nb_sites), sizeof(int));
	if (check < 0) return check;

	for(int i = 0; i < dsm.nb_sites-1; i++) {
		port = htons(dsm.addr_list[i].sin_port);
        ip = htonl(dsm.addr_list[i].sin_addr.s_addr);

		check = full_write(fd, &port, sizeof(uint16_t));
		if (check < 0) return check;

		check = full_write(fd, &ip, sizeof(uint32_t));
		if (check < 0) return check;
	}

	return check;
}


/*******************************************************************************
								MUTEX MESSAGES
*******************************************************************************/


/* Send a mutex request :
 * called only in lock_dsm() or accept_new_site() */
int send_req_mutex(int fd) {
	int check;
	msg_t msg = REQ_MUTEX;

	check = full_write(fd, &msg, sizeof(msg_t));
	if (check < 0) return check;
	
	check = full_write(fd, &(dsm_mutex.request_clock), sizeof(uint64_t));
	if (check < 0) return check;

	check = full_write(fd, &dsm_mutex.access_mode, sizeof(char));
	if (check < 0) return check;

	check = full_write(fd, dsm_mutex.dsm_requested, 2 * sizeof(uint64_t));
	if (check < 0) return check;

	return 0;
}


/* Send an ack to a pending mutex request from the network :
 * called only in unlock_dsm() and recv_req_mutex()*/
int send_rep_mutex(int fd) {
	return send_header(fd, REP_MUTEX);
}


/*******************************************************************************
								PAGE MESSAGES
*******************************************************************************/


/* Send a page request if the page is not accessible
 * called only in handler_sigsegv() or recv_invalidate() */
int send_req_page(int fd, int id_page) {
	int check;

	check = send_header(fd, REQ_PAGE);
	if(check < 0) return check;

	check = full_write(fd, &id_page, sizeof(int));
	if(check < 0) return check;	

	return 0;
}


/* Send the content & clock of a page :
 * Called only in recv_req_page() */
int send_rep_page(int fd, int id_page) {
	int check;
	void *addr = dsm.addr + (id_page * page_infos.PAGE_SIZE);

	check = send_header(fd, REP_PAGE);
	if(check < 0) return check;

	check = full_write(fd, &id_page, sizeof(int));
	if (check < 0) return check;

	check = full_write(fd, &(page_infos.clock[id_page]), sizeof(int));
	if(check < 0) return check;

	check = full_write(fd, addr, page_infos.PAGE_SIZE);
	if (check < 0) return check;

	return 0;
}


/* Send the invalidation of a page to the site represented by fd
 * called only in unlock_dsm() and accept_new_site() */
int send_invalidate(int fd, int id_page) {
	int check;

	check = send_header(fd, INVALIDATE);
	if(check < 0) return check;

	check = full_write(fd, &id_page, sizeof(int));
	if(check < 0) return check;

	check = full_write(fd, &(page_infos.clock[id_page]), sizeof(int));
	if(check < 0) return check;

	return 0;
}


/*******************************************************************************
								CONTROL MESSAGES
*******************************************************************************/


/* Send the wait message to fd */
int send_wait(int fd){
	return send_header(fd,WAIT);
}


/* Inform fd that the local site has finished */
int send_end(int fd){
	return send_header(fd, END);
}

/* Spread PANIC in the DSM (broadcast crash)*/
int send_panic() {
	for(int i = 1; i < dsm.nb_sites; i++)
		send_header(dsm.fd_list[i], PANIC);
	return 0;
}
