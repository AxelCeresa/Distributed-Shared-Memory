#include <stdlib.h>
#include <stdbool.h>
#include "dsm_data.h"
#include "message.h"
#include "network.h"

/* Send the message TAG and the clock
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
 * and 'N' if the site is new in the system -> called in connect_dsm
 * or 'E' if the site is already existing in the system -> called in recv_rep_connection */
int send_initialisation(int fd, char instruction){
	int check;

	unsigned short network_port = htons(dsm.listening_port);
	check = full_write(fd, &network_port, sizeof(short));
	if (check < 0) return check;

	check = full_write(fd, &instruction, sizeof(char));
	if (check < 0) return check;

	return check;
}


/* Connect to the specified site :
 * called only in connect_dsm() */
int send_req_connection(int fd) {
	return send_header(fd, REQ_CONNECTION);
}


/* TODO : check the validity of the sent data if an invalidation 
   is pending during the send, find a solution */
/* Allow a new site in the network :
 * called only in recv_req_connection() */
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

	for(int i = 0; i < dsm.nb_sites-1; i++) {
		port = htons(dsm.addr_list[i].sin_port);
        ip = htonl(dsm.addr_list[i].sin_addr.s_addr);

		check = full_write(fd, &port, sizeof(uint16_t));
		if (check < 0) return check;

		check = full_write(fd, &ip, sizeof(uint32_t));
		if (check < 0) return check;
	}

	/* read(ack) : find another solution because we need to leave the function */
	/* write(ack) : idem */

	return 0;
}


int send_req_connection_owners(int fd) {
	return send_header(fd, REQ_CONNECTION_OWNERS);
}

int send_rep_connection_owners(int fd){
	int check;

	check = send_header(fd, REP_CONNECTION_OWNERS);
	if (check < 0) return check;

	check = full_write(fd, page_infos.owners, sizeof(int) * page_infos.nb_pages);
	if (check < 0) return check;

	check = full_write(fd, page_infos.clock, sizeof(int) * page_infos.nb_pages);
	if (check < 0) return check;

	// End of the new connection, an other site can be accept
	sem_post(&threads.connection_sem);
	threads.connection_in_progress = false;

	return 0;
}


/*******************************************************************************
								MUTEX MESSAGES
*******************************************************************************/


/* Send a mutex request :
 * called only in lock_dsm() and thread_fn_accept() */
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
 * called only in handler_sigsegv() */
int send_req_page(int fd, int id_page) {
	int check;

	check = send_header(fd, REQ_PAGE);
	if(check < 0) return check;

	check = full_write(fd, &id_page, sizeof(int));
	if(check < 0) return check;	

	return 0;
}


/* Send the content of a page :
 * Called only in recv_req_page() */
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


/* Broadcast the invalidation of a page to everyone in the network
 * called only in unlock_dsm() */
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

/*******************************************************************************
								CONTROL MESSAGES
*******************************************************************************/
/* we need to check these ones, protocol & implementation */


int send_end(){
	int check;

	if (dsm.nb_sites == 1){
		return 0;
	}

	// Calculation of the pages I own
	int i, j = 0;
	int nb_page_owned = 0;
	char *page_addr;
	int *tab_page_id_owned = (int *) malloc(page_infos.nb_pages*sizeof(int));

	for (i = 0; i < page_infos.nb_pages; i++){
		if (page_infos.owners[i] == 0){
			nb_page_owned++;
			tab_page_id_owned[j] = i;
			j++;
		}
	}
	
	for(i = 1; i < dsm.nb_sites; i++) {
		check = send_header(dsm.fd_list[i], END);
		if(check < 0) goto error_message_send;

		check = full_write(dsm.fd_list[i], &nb_page_owned, sizeof(int));
		if (check < 0) goto error_message_send;

		for (int j = 0; j < nb_page_owned; j++){
			check = full_write(dsm.fd_list[i], tab_page_id_owned+j, sizeof(int));
			if (check < 0) goto error_message_send;

			page_addr = dsm.addr + (tab_page_id_owned[j] * page_infos.PAGE_SIZE);
			check = full_write(dsm.fd_list[i], page_addr, page_infos.PAGE_SIZE);
			if (check < 0) goto error_message_send;
		}
	}

	free(tab_page_id_owned);
	return 0;

error_message_send:
	free(tab_page_id_owned);
	return check;
}


int send_panic() {

	/* If PANIC received and someone is trying to connect to this site,
	 * just send an other PANIC to it 
	 * Else send panic to every sites */

	if (threads.received_panic == true){
		if (threads.connection_in_progress == true){
			send_header(dsm.fd_list[dsm.nb_sites-1], PANIC);
		}
	}
	else{
		for(int i = 1; i < dsm.nb_sites; i++) {
			send_header(dsm.fd_list[i], PANIC);
		}
	}

	return 0;
}
