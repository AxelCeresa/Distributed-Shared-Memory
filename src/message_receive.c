#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "dsm_data.h"
#include "message_receive.h"
#include "message_send.h"
#include "network.h"


/* Compares an internet address with our address,
 * returns 1 if we are priority, 0 otherwise */
static inline int addr_cmp(int fd) {
	struct sockaddr_in *other;

	/* get the sockaddr corresponding to the file descriptor */
	for(int i = 1; i < dsm.nb_sites; i++) {
		if(dsm.fd_list[i] == fd) {
			other = &dsm.addr_list[i];
			break;
		}
	}

	return ((dsm.addr_list->sin_port < other->sin_port) ||
			(dsm.addr_list->sin_port == other->sin_port && dsm.addr_list->sin_addr.s_addr <= other->sin_addr.s_addr)); 
}

/* Adapts the dsm.fd_list, dsm.addr_list and page_infos.owners tabs according to the end of fd */
static inline void update_tabs(int fd){
	bool found = false;
	for (int i = 1; i < dsm.nb_sites; i++){
		if (found == true){
			dsm.fd_list[i-1] = dsm.fd_list[i];
			dsm.addr_list[i-1] = dsm.addr_list[i];
			continue;
		}
        if (dsm.fd_list[i] == fd){
            found = true;
			for (int j = 0; j < page_infos.nb_pages; j++){
				if (page_infos.owners[j] > i){
					page_infos.owners[j]--;
				}
			}
        }
    }
    dsm.nb_sites--;
}

/* All these functions are only used in
 * the switch of thread_fn_message() */

 /* Must check all the threads.mutex !!! don't remove this comments
 unless the check is ENTIRELY done IN EACH FILE */

/*******************************************************************************
								NETWORK MESSAGES
*******************************************************************************/


/* check if the mutex must stay after the clock incrementation,
if not, unlock and just return send_rep_connection(fd) */
int recv_req_connection(int fd) {
	int check;

	pthread_mutex_lock(&(threads.mutex));
	dsm.clock++;
	check = send_rep_connection(fd);
	pthread_mutex_unlock(&(threads.mutex));

	return check;
}

// MUST CHECK HOW THE OWNERS ARE SENT
// Must be modified accordingly, COCO DIDN'T READ THIS FN
/*
*/
int recv_rep_connection(int fd) {
	int check, filedesc;

	pthread_mutex_lock(&(threads.mutex));

	check = full_read(fd, &dsm.size, sizeof(uint64_t));
	if (check < 0) return check;

	check = full_read(fd, &dsm.nb_sites, sizeof(int));
	if(check < 0) return check;

	/* Compute the total number of pages in the DSM */

	/* ERROR : if the addr start in end of a page, and if the memory is not divisible by PAGE_SIZE, 
	   we can end up with 2 pages more not only one */
	page_infos.nb_pages = dsm.size / page_infos.PAGE_SIZE;
	page_infos.nb_pages += ((dsm.size % page_infos.PAGE_SIZE) > 0 ? 1 : 0);
	page_infos.owners = malloc(sizeof(int) * page_infos.nb_pages);
	page_infos.clock = malloc(sizeof(int) * page_infos.nb_pages);

	if(page_infos.owners == NULL || page_infos.clock == NULL) {
		free(page_infos.owners);
		free(page_infos.clock);
		return -1;
	}

	// Initialisation of owners and clock to prevent some issues
	for (int i = 0; i < page_infos.nb_pages; i++){
		page_infos.owners[i] = -1;
		page_infos.clock[i] = 0;
	}

	// Fetch the networks' id of the other sites
	uint16_t port;
	uint32_t ip;
	for (int i = 0; i < dsm.nb_sites; i++){

		check = full_read(fd, &port, sizeof(uint16_t));
		if (check < 0) return check;

		check = full_read(fd, &ip, sizeof(uint32_t));
		if (check < 0) return check;

		dsm.addr_list[i+1].sin_family = AF_INET;
		dsm.addr_list[i+1].sin_port = ntohs(port);
        dsm.addr_list[i+1].sin_addr.s_addr = ntohl(ip);
		
	}

	dsm.nb_sites++;
	dsm.fd_list[1] = fd;
	
	dsm.addr = mmap(0, dsm.size, PROT_NONE, MAP_ANONYMOUS, -1, 0);
	if (dsm.addr == MAP_FAILED){
		perror("mmap");
		return -1;
	}


	// Open the communication with the other sites
	int i = 2;
	while (i < dsm.nb_sites){
		filedesc = init_communication_socket(dsm.addr_list[i].sin_addr.s_addr, dsm.addr_list[i].sin_port);
		if(filedesc == -1){
			// The site has probably end, so it is ignored
			for (int j = i; j < dsm.nb_sites-1; j++){
				dsm.addr_list[j].sin_port = dsm.addr_list[j+1].sin_port;
				dsm.addr_list[j].sin_addr = dsm.addr_list[j+1].sin_addr;
			}
			dsm.nb_sites--;
			continue;
		}
		dsm.fd_list[i] = filedesc;
		i++;
	}

	// Get the owners and clocks of the pages
	dsm.clock++;
	check = send_req_connection_owners(fd);
	if (check < 0) return check;

	pthread_mutex_unlock(&(threads.mutex));
	return 0;
}


int recv_req_connection_owners(int fd){
	int check;

	pthread_mutex_lock(&(threads.mutex));
	dsm.clock++;
	check = send_rep_connection_owners(fd);
	pthread_mutex_unlock(&(threads.mutex));

	return check;
}


int recv_rep_connection_owners(int fd){
	int check;
	int owners[page_infos.nb_pages];
	int clock_page[page_infos.nb_pages];

	// Fetch owners of pages
	check = full_read(fd, owners, sizeof(int)*page_infos.nb_pages);
	if (check < 0) return check;

	// Fetch clocks of pages
	check = full_read(fd, clock_page, sizeof(int)*page_infos.nb_pages);
	if (check < 0) return check;

	pthread_mutex_lock(&threads.mutex);

	// Check if an invalidate has been received
	for (int i = 0; i < page_infos.nb_pages; i++){
		if (page_infos.clock[i] < clock_page[i]){
			page_infos.owners[i] = owners[i];
			page_infos.clock[i] = clock_page[i];
		}
	}

	// Il faut décaler les indices reçus de 1 car la première case de de dsm.fd_list est réservée
	for (int i = 0; i < page_infos.nb_pages; i++) {
		page_infos.owners[i]++;
	}

	// Wakeup the main thread
	pthread_cond_signal(&(threads.init_cond));
	pthread_mutex_unlock(&threads.mutex);

	// Unlock the accept thread signaling the end of the initialisation
	sem_post(&threads.connection_sem);

	return 0;
}


/*******************************************************************************
								MUTEX MESSAGES
*******************************************************************************/

/* Checks if the memory areas overlap or not
 * returns 0 if intersection == empty_set
 * mode : memory check (0) or page check (1)
 */
static inline int mem_overlap(int mode, uint64_t area[2]) {
	int left_bound_overlap, right_bound_overlap;
	if(mode) {
		/* get page on "area" and compare if intersection with 
		   the id_page_begin and id_page_end from dsm_mutex */
		int begin_page = area[0] / page_infos.PAGE_SIZE;
		int end_page = area[1] / page_infos.PAGE_SIZE;

		left_bound_overlap = begin_page >= dsm_mutex.id_page_begin && begin_page <= dsm_mutex.id_page_end;
		right_bound_overlap = end_page >= dsm_mutex.id_page_begin && end_page <= dsm_mutex.id_page_end;

		return left_bound_overlap || right_bound_overlap;

	} else {
		/* must compare directly area with 
		dsm_mutex.dsm_requested bounds */
		left_bound_overlap = (area[0] >= dsm_mutex.dsm_requested[0] && area[0] <= dsm_mutex.dsm_requested[1]);
		right_bound_overlap = (area[1] >= dsm_mutex.dsm_requested[0] && area[1] <= dsm_mutex.dsm_requested[1]);

		return left_bound_overlap || right_bound_overlap;
				
	}
}


/* Handle a ricart-agrawala lock request accordingly */
int recv_req_mutex(int fd, uint64_t request_clock) {
	int check, priority;
	char mode;
	uint64_t bounds[2];

	check = full_read(fd, &mode, sizeof(char));
	if(check < 0) return check;

	check = full_read(fd, bounds, sizeof(bounds));
	if(check < 0) return check;

	/* according to reader-writer problem, if the two sites are
	   requesting read-only area, answer yes */
	if(dsm_mutex.access_mode == MODE_READ && mode == MODE_READ) {
		dsm.clock++;
		return send_rep_mutex(fd);
	}

	switch(dsm_mutex.status) {
		case NOT_REQUESTING:
			dsm.clock++;
			return send_rep_mutex(fd);

		case REQUESTING:
			priority = (dsm.clock < request_clock ||
						(dsm.clock == request_clock && addr_cmp(fd)));

			if(!priority) {
				dsm.clock++;
				return send_rep_mutex(fd);
			}
				
			/* there is no (break) nor (return) because intended behavior
			 * at this point is the same as IN_CS: the switch follows */

		case IN_CS:
			if(mem_overlap((dsm_mutex.access_mode == mode), bounds)) {
				dsm_mutex.wait_list[dsm_mutex.size_wait_list] = fd;
				dsm_mutex.size_wait_list++;
				return 0;
			} else {
				dsm.clock++;
				return send_rep_mutex(fd);
			}
	}
	return -1;
}


/* Called if a foreign site accepted our request of critical section
 * checks & update the counting variable of "request granted" */
int recv_rep_mutex(int fd) {
	pthread_mutex_lock(&(threads.mutex));
	dsm_mutex.nb_answer--;

	if(dsm_mutex.nb_answer == 0)
		pthread_cond_signal(&(dsm_mutex.access_cond));

	pthread_mutex_unlock(&(threads.mutex));
	return 0;
}


/*******************************************************************************
								PAGE MESSAGES
*******************************************************************************/


/* Send the content of a (self-owned) page to someone else */
int recv_req_page(int fd) {
	int check, id_page;

	check = full_read(fd, &id_page, sizeof(int));
	if(check < 0) return check;

	pthread_mutex_lock(&(threads.mutex));
	dsm.clock++;
	check = send_rep_page(fd, id_page);
	pthread_mutex_unlock(&(threads.mutex));

	return (check < 0) ? check : 0;
}


/* Receive the content of a page owned by someone else */
int recv_rep_page(int fd) {
	int id_page, check;

	check = full_read(fd, &id_page, sizeof(int));
	if (check < 0) return check;

	void *addr = dsm.addr + (id_page * page_infos.PAGE_SIZE);
	check = mprotect(addr, 20, PROT_READ | PROT_WRITE);
	if(check == -1) {
		perror("mprotect");
		return check;
	}

	pthread_mutex_lock(&(threads.mutex));
	check = full_read(fd, addr, page_infos.PAGE_SIZE);
	page_infos.owners[id_page] = 0;
	pthread_cond_signal(&(page_infos.page_cond));
	pthread_mutex_unlock(&(threads.mutex));

	return check;
}


/* Update (if needed) the owners list and the rights on the page */
int recv_invalidate(int fd) {
	int check, id_page, invalidation_clock;

	check = full_read(fd, &id_page, sizeof(int));
	if(check < 0) return check;

	check = full_read(fd, &invalidation_clock, sizeof(int));
	if(check < 0) return check;

	/* The owners are updated only if the page clock is greater than actual clock
	 * this mecanism prevents errors due to the network not being causally ordered */
	if(invalidation_clock > page_infos.clock[id_page]) {
		page_infos.clock[id_page] = invalidation_clock;
		void* addr = dsm.addr + (id_page * page_infos.PAGE_SIZE);
		check = mprotect(addr, 20, PROT_NONE);
		if(check == -1) {
			perror("mprotect");
			return check;
		}
	}

	return 0;
}



/*******************************************************************************
								CONTROL MESSAGES
*******************************************************************************/


int recv_end(int fd) {
	int check, nb_pages_received, id_page;
	void *addr;
	char page[page_infos.PAGE_SIZE];

	check = full_read(fd, &nb_pages_received, sizeof(int));
	if (check < 0) return check;

	for (int i = 0; i < nb_pages_received; i++){
		check = full_read(fd, &id_page, sizeof(int));
		if (check < 0) return check;

		check = full_read(fd, page, page_infos.PAGE_SIZE);
		if (check < 0) return check;

		addr = dsm.addr + (id_page * page_infos.PAGE_SIZE);
		check = mprotect(addr, 20, PROT_READ | PROT_WRITE);
		if (check == -1){
			perror("mprotect");
			return check;
		}

		pthread_mutex_lock(&(threads.mutex));
		memcpy(addr, page, page_infos.PAGE_SIZE);
		page_infos.owners[id_page] = 0;
		pthread_mutex_unlock(&(threads.mutex));
	}

	pthread_mutex_lock(&(threads.mutex));
	
	// Decalage des fd car simplifie TOUT le code
	update_tabs(fd);

	// Send an update for the poll_list
	char buf = 'U';
	check = write(threads.pipe_message[1], &buf, 1);
	if (check < 0) return check;

	pthread_mutex_unlock(&(threads.mutex));
	return 0;
}
