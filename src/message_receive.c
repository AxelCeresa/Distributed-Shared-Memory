#include "message_receive.h"
#include "network.h"
#include "message_send.h"
#include "data_dsm.h"
#include <pthread.h>


// Return 1 if I'm priority, 0 if fd is priority else -1
static inline uint8_t sockaddr_in_cmp(int fd){
	struct sockaddr_in* a, *b;
	a = &sockaddr_list[0];
	for (int i = 1; i < nb_sites; i++){
		if (fd_site[i] == fd){
			b = &sockaddr_list[i];
			break;
		}
	}

	if ((a->sin_port < b->sin_port) || 
		(a->sin_port == b->sin_port && a->sin_addr.s_addr < b->sin_addr.s_addr)){
		return 1;
	}
	if ((a->sin_port > b->sin_port) || 
		(a->sin_port == b->sin_port && a->sin_addr.s_addr > b->sin_addr.s_addr)){
		return 0;
	}
	return -1;
}


int recv_req_connection(int fd){
	int val;

	pthread_mutex_lock(&mutex);
	my_clock++;
	val = send_rep_connection(fd);
	pthread_mutex_unlock(&mutex);

	if (val < 0) return val;
	return 0;
}


int recv_rep_connection(int fd){
	int val, filedesc;

	pthread_mutex_lock(&mutex);

	// Fetch the size of the DSM
	val = full_read(fd, &my_dsm.size, sizeof(uint64_t));
	if (val < 0) return val;

	// Calculation of the number of pages
	my_dsm.nb_pages = my_dsm.size / SIZE_PAGE;
	my_dsm.nb_pages += ((my_dsm.size % SIZE_PAGE) > 0 ? 1 : 0);
	page_infos.owner = (int*) malloc(sizeof(int)*my_dsm.nb_pages);
	page_infos.clock = (int*) malloc(sizeof(int)*my_dsm.nb_pages);

	if (page_infos.owner == NULL) return -1;
	if (page_infos.clock == NULL) return -1;

	// Fetch the number of sites
	val = full_read(fd, &nb_sites, sizeof(int));
	if (val < 0) return val;

	// Fetch the networks' id of the other sites
	uint16_t port;
	uint32_t ip;
	for (int i = 0; i < nb_sites; i++){

		val = full_read(fd, &port, sizeof(uint16_t));
		if (val < 0) return val;

		val = full_read(fd, &ip, sizeof(uint32_t));
		if (val < 0) return val;

		sockaddr_list[i+1].sin_family = AF_INET;
		sockaddr_list[i+1].sin_port = ntohs(port);
        sockaddr_list[i+1].sin_addr.s_addr = ntohl(ip);
		
	}

	// Fetch owners of pages
	val = full_read(fd, page_infos.owner, sizeof(int)*my_dsm.nb_pages);
	if (val < 0) return val;

	// Fetch clocks of pages
	val = full_read(fd, page_infos.clock, sizeof(int)*my_dsm.nb_pages);
	if (val < 0) return val;

	// Il faut décaler les indices reçus de 1 car la première case de de fd_sites est réservée
	for (int i = 0; i < my_dsm.nb_pages; i++){
		page_infos.owner[i]++;
	}

	nb_sites++;
	fd_site[1] = fd;
	
	my_dsm.addr = mmap(0, my_dsm.size, PROT_NONE, MAP_ANONYMOUS, -1, 0);
	if (my_dsm.addr == MAP_FAILED){
		perror("mmap");
		return -1;
	}

	// Open the communication with the other sites
	for (int i = 2; i < nb_sites; i++){
		filedesc = init_communication_socket(sockaddr_list[i].sin_addr.s_addr, sockaddr_list[i].sin_port);
		if (filedesc == -1){
			return -1;
		}
		fd_site[i] = filedesc;
	}

	// Wakeup the main thread
	pthread_cond_signal(&condition_init);

	pthread_mutex_unlock(&mutex);
	return 0;
}

// A refaire
int recv_req_mutex(int fd, uint64_t previous_clock, uint64_t received_clock){
	int val;
	uint8_t mode;
	uint64_t offset, size;

	val = full_read(fd, &mode, sizeof(uint8_t));
	if (val < 0) return val;

	val = full_read(fd, &offset, sizeof(uint64_t));
	if (val < 0) return val;

	val = full_read(fd, &size, sizeof(uint64_t));
	if (val < 0) return val;


	if ((state == NOT_REQUESTING) || 
		((state == REQUESTING) && (((offset+size) < (my_dsm.dsm_requested[0] - my_dsm.addr)) || (offset > (my_dsm.dsm_requested[1] - my_dsm.addr)))) ||
		((state == REQUESTING) && (my_dsm.access_mode == MODE_READ) && (mode == MODE_READ)) ||
		((state == REQUESTING) && (received_clock < previous_clock)) ||
		((state == REQUESTING) && ((received_clock == previous_clock) && (sockaddr_in_cmp(fd) == 0)))){
			pthread_mutex_lock(&mutex);
			my_clock++;
			val = send_rep_mutex(fd);
			pthread_mutex_unlock(&mutex);
			if (val < 0) return val;
	}
	else{
		pthread_mutex_lock(&mutex);
		int pos = wait_list[0]++;
		wait_list[pos] = fd;
		pthread_mutex_unlock(&mutex);
	}

	return 0;
}

/* Peut-on avoir un probleme si on envoi une demande de mutex à tous les sites
	puis avant de recevoir cette demande, un site recoit une initialisation d'un nouveau site
	et donc cette demande pourrait avoir une clock inférieure et pourtant elle ne sera pas prise en compte
	pour l'accès à la section critique car le site demandeur ne connaissait pas encore son existence
	et si ce nouveau site fait également une demande sur la même zone avec un mode opposé, je me demande
	si l'on n'aurait pas des problèmes */

// Peut-être qu'un message de chaque site permettant de mettre à jour la clock du nouveau site pourrait être intéressant
int recv_rep_mutex(int fd){
	pthread_mutex_lock(&mutex);
	nb_answer--;

	if (nb_answer == 0){
		pthread_cond_signal(&condition_critical_section);
	}

	pthread_mutex_unlock(&mutex);
	return 0;
}


int recv_req_page(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = my_dsm.addr + (id_page * SIZE_PAGE);
	char buf[SIZE_PAGE];
	memcpy(buf, addr, SIZE_PAGE);

	pthread_mutex_lock(&mutex);
	my_clock++;
	val = full_write(fd, buf, SIZE_PAGE);
	pthread_mutex_unlock(&mutex);
	if (val < 0) return val;

	return 0;
}

int recv_rep_page(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = my_dsm.addr + (id_page * SIZE_PAGE);
	val = mprotect(addr, 20, PROT_READ | PROT_WRITE);
	if (val == -1){
		perror("mprotect");
		return val;
	}

	char buf[SIZE_PAGE];
	val = full_read(fd, buf, SIZE_PAGE);
	if (val < 0) return val;

	pthread_mutex_lock(&mutex);
	memcpy(addr, buf, SIZE_PAGE);
	pthread_cond_signal(&condition_page);
	pthread_mutex_unlock(&mutex);

	return 0;
}


int recv_invalidate(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = my_dsm.addr + (id_page * SIZE_PAGE);
	val = mprotect(addr, 20, PROT_NONE);
	if (val == -1){
		perror("mprotect");
		return val;
	}

	return 0;
}


int recv_end(int fd){
	int val, nb_pages_received, id_page;
	void* addr;
	char page[SIZE_PAGE];

	val = full_read(fd, &nb_pages_received, sizeof(int));
	if (val < 0) return val;

	for (int i = 0; i < nb_pages_received; i++){
		val = full_write(fd, &id_page, sizeof(int));
		if (val < 0) return val;

		val = full_write(fd, page, SIZE_PAGE);
		if (val < 0) return val;

		addr = my_dsm.addr + (id_page * SIZE_PAGE);
		val = mprotect(addr, 20, PROT_READ | PROT_WRITE);
		if (val == -1){
			perror("mprotect");
			return val;
		}

		pthread_mutex_lock(&mutex);
		memcpy(addr, page, SIZE_PAGE);
		page_infos.owner[id_page] = 0;
		pthread_mutex_unlock(&mutex);
	}

	pthread_mutex_lock(&mutex);
	
	// Decalage des fd car simplifie TOUT le code
	bool found = false;
	for (int i = 1; i < nb_sites; i++){
		if (found == true){
			fd_site[i-1] = fd_site[i];
			sockaddr_list[i-1] = sockaddr_list[i];
			continue;
		}
        if (fd_site[i] == fd){
            found = true;
        }
    }
    nb_sites--;

	// Send an update for the poll_list
	val = send_thread_poll(pfd_thread[1]);
	if (val < 0) return val;

	pthread_mutex_unlock(&mutex);
	return 0;
}