/* Library + handler & page management */
#include "dsm.h"
#include "network.h"
#include "message.h"
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>
#include <pthread.h>
#include <sys/mman.h>
#include <stdbool.h>
#include <signal.h>

/*********************************GLOBAL VARIABLES************************************/

static int SIZE_PAGE; // initialisation impossible statiquement

int my_fd;
uint64_t my_clock;
uint8_t state;
int* pageOwner;
int fd_site[MAX_USER];
struct sockaddr_in sockaddr_list[MAX_USER];
int nb_sites;
bool error = false;
bool end = false;
void* addr_dsm;
uint64_t size_dsm;
void* dsm_requested[2]; // part of the dsm requested
uint8_t access_mode_dsm;
int qm;

// Riccard-Aggrawala
int wait_list[MAX_USER] = {};
int nb_answer;

pthread_mutex_t mutex;
pthread_cond_t condition;
pthread_t thread_accept;
pthread_t thread_message;



/************************************Handler SIGSEGV********************************/
static void handler_sig(int sig, siginfo_t *si, void *unused){
	void* addr = si->si_addr;
	if ((addr < dsm_requested[0]) || (addr > dsm_requested[1])){
		// Throw a new SIGSEGV
		struct sigaction sa;
		sa.sa_flags = 0;
		sigemptyset(&sa.sa_mask);
		sa.sa_handler = SIG_DFL;
		if (sigaction(SIGSEGV, &sa, NULL) == -1){
			perror("sigaction");
			error = true;
			return;
		}
	}

	int id_page = ((addr - addr_dsm) / SIZE_PAGE);
	pthread_mutex_lock(&mutex);
	my_clock++;
	int val = send_req_page(fd_site[pageOwner[id_page]], id_page, my_clock);
	if (val < 0) error = true;
	pthread_cond_wait(&condition, &mutex);
	pthread_mutex_unlock(&mutex);
}



/************************************Thread Message*********************************/

static inline uint64_t max(uint64_t a, uint64_t b){
	uint64_t m = (a > b) ? a : b;
	return m;
}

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

// A voir ou verrouiller le mutex
// A definir

int recv_req_connection(int fd){
	int val, nb_pages;

	nb_pages = size_dsm / SIZE_PAGE;
	nb_pages += ((size_dsm % SIZE_PAGE) > 0 ? 1 : 0);

	pthread_mutex_lock(&mutex);
	my_clock++;
	val = send_rep_connection(fd, size_dsm, nb_sites, sockaddr_list, nb_pages, pageOwner, my_clock);
	fd_site[nb_sites] = fd;
	// sockaddr_list[nb_sites] = ... -> accept
	nb_sites++;
	pthread_mutex_unlock(&mutex);

	if (val < 0) return val;
	return 0;
}


int recv_rep_connection(int fd){
	int val, filedesc, nb_pages;

	pthread_mutex_lock(&mutex);

	val = full_read(fd, &size_dsm, sizeof(uint64_t));
	if (val < 0) return val;

	nb_pages = size_dsm / SIZE_PAGE;
	nb_pages += ((size_dsm % SIZE_PAGE) > 0 ? 1 : 0);
	pageOwner = (int*) malloc(sizeof(int)*nb_pages);
	if (pageOwner == NULL) return -1;

	val = full_read(fd, &nb_sites, sizeof(int));
	if (val < 0) return val;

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

	// A voir le &pageOwner
	val = full_read(fd, pageOwner, sizeof(int)*nb_pages);
	if (val < 0) return val;

	nb_sites++;
	fd_site[0] = -1;
	// sockaddr_list[0] -> rempli par le init listen socket
	addr_dsm = mmap(0, size_dsm, PROT_NONE, MAP_ANONYMOUS, -1, 0);
	if (addr_dsm == MAP_FAILED){
		perror("mmap");
		return -1;
	}

	for (int i = 2; i < nb_sites; i++){
		filedesc = init_communication_socket(sockaddr_list[i].sin_addr.s_addr, sockaddr_list[i].sin_port);
		if (filedesc == -1){
			return -1;
		}
		fd_site[i] = filedesc;
	}

	pthread_mutex_unlock(&mutex);
	return 0;
}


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

	uint64_t offset_dsm_requested[2];
	if (state == REQUESTING){
		offset_dsm_requested[0] = (dsm_requested[0] - addr_dsm);

	}

	if ((state == NOT_REQUESTING) || 
		((state == REQUESTING) && (((offset+size) < (dsm_requested[0] - addr_dsm)) || (offset > (dsm_requested[1] - addr_dsm)))) ||
		((state == REQUESTING) && (access_mode_dsm == MODE_READ) && (mode == MODE_READ)) ||
		((state == REQUESTING) && (received_clock < previous_clock)) ||
		((state == REQUESTING) && ((received_clock == previous_clock) && (sockaddr_in_cmp(fd) == 0)))){
			pthread_mutex_lock(&mutex);
			my_clock++;
			val = send_rep_mutex(fd, my_clock);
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
		pthread_cond_signal(&condition);
	}

	pthread_mutex_unlock(&mutex);
	return 0;
}


int recv_req_page(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = addr_dsm + (id_page * SIZE_PAGE);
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

	void* addr = addr_dsm + (id_page * SIZE_PAGE);
	val = mprotect(addr, 20, PROT_READ | PROT_WRITE);
	if (val == -1){
		perror("mprotect");
		return val;
	}

	char buf[SIZE_PAGE];
	val = full_read(fd, buf, SIZE_PAGE);
	if (val < 0) return val;

	memcpy(addr, buf, SIZE_PAGE);

	pthread_mutex_lock(&mutex);
	pthread_cond_signal(&condition);
	pthread_mutex_unlock(&mutex);

	return 0;
}

int recv_invalidate(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = addr_dsm + (id_page * SIZE_PAGE);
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

		addr = addr_dsm + (id_page * SIZE_PAGE);
		val = mprotect(addr, 20, PROT_READ | PROT_WRITE);
		if (val == -1){
			perror("mprotect");
			return val;
		}

		pthread_mutex_lock(&mutex);
		memcpy(addr, page, SIZE_PAGE);
		pageOwner[id_page] = my_fd;
		pthread_mutex_unlock(&mutex);
	}

	pthread_mutex_lock(&mutex);
	nb_sites--;
	// Gérer les tableaux ainsi que les cases vides que cela entraine
	pthread_mutex_unlock(&mutex);
	return 0;
}



void* thread_fn_message(void* arg){
	struct pollfd poll_list[MAX_USER];
	int retval, i;

	for (i = 0; i < nb_sites; i++){
		// Si on choisi de mettre -1 dans la case i (Voir message.c)
		if (fd_site[i] != -1){
			poll_list[i].fd = fd_site[i];
			poll_list[i].events = POLLIN;
		}
	}

	while(1){ // Gerer la fin ou le deblocage
		retval = poll(poll_list, nb_sites-1, -1);
		if (retval == -1){
			perror("poll");
			goto tag_error;
		}

		i = -1;
		while(retval > 0){
			i++;
			if (poll_list[i].revents & POLLIN){
				int val;
				uint8_t message;
				uint64_t previous_clock, received_clock;

				val = full_read(fd_site[i], &message, sizeof(uint8_t));
				if (val < 0) goto tag_error;

				val = full_read(fd_site[i], &received_clock, sizeof(uint64_t));
				if (val < 0) goto tag_error;

				// Update clock
				previous_clock = my_clock;
				my_clock = max(my_clock, received_clock) + 1;
				retval--;

				switch(message){
					case REQ_CONNECTION:
						val = recv_req_connection(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_CONNECTION:
						val = recv_rep_connection(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_MUTEX:
						val = recv_req_mutex(fd_site[i], previous_clock, received_clock);
						if (val < 0) goto tag_error;
						break;
					case REP_MUTEX:
						val = recv_rep_mutex(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_PAGE:
						val = recv_req_page(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_PAGE:
						val = recv_rep_page(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case INVALIDATE:
						val = recv_invalidate(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case END:
						val = recv_end(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					default:
						goto tag_error;
				}
			}
		}
	}
	tag_error: // utilise pour detecter l'erreur en sortie de thread
		error = true;
		return NULL;
}


/***********************************Thread accept***********************************/

void* thread_fn_accept(void* arg){
	int val, fd;
	struct sockaddr_in sock;
	socklen_t size_sock = sizeof(struct sockaddr_in);
	int port = *((int *) arg);
	
	val = init_accept_socket(port);
	if (val == -1){
		error = true;
		return NULL;
	}
	my_fd = val;

	while(end == false){
		fd = accept(my_fd, (struct sockaddr*) &sock, &size_sock);
		if (fd == -1){
			error = true;
			return NULL;
		}

		pthread_mutex_lock(&mutex);
		nb_sites++;
		for (int i = 1; i < nb_sites; i++){
			if (fd_site[i] == -1){
				fd_site[i] = fd;
				sockaddr_list[i].sin_family = AF_INET;
				sockaddr_list[i].sin_port = ntohs(sock.sin_port);
				sockaddr_list[i].sin_addr.s_addr = ntohl(sock.sin_addr.s_addr);
			}
		}

		// Ici j'enverrai bien un message au nouveau site juste histoire de partager son horloge
		pthread_mutex_unlock(&mutex);
	}
	// Histoire de différencier d'un NULL en cas de gestion d'erreurs
	return &my_fd;
}




/**************************************DSM API**************************************/

int initialisation(int port){
	SIZE_PAGE = getpagesize();
	state = NOT_REQUESTING;

	struct sigaction sa;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	sa.sa_sigaction = handler_sig;
	if (sigaction(SIGSEGV, &sa, NULL) == -1){
		perror("sigaction");
		return -2;
	}

	pthread_mutex_init(&mutex, NULL);
	pthread_cond_init(&condition, NULL);
	pthread_create(&thread_accept, NULL, thread_fn_accept, &port);
	pthread_create(&thread_message, NULL, thread_fn_message, NULL);
	return 0;
}


void *init_dsm(size_t size, int port){
	int val = initialisation(port);
	if (val == -1) return NULL;
	if (val == -2){
		return NULL;
	}

	// Suite
	return NULL; // pour enlever les warning
}


size_t *connect_dsm(struct sockaddr_in addr, int port){
	int val = initialisation(port);
	if (val == -1) return NULL;
	if (val == -2){
		return NULL;
	}

	// Suite
	return NULL; // pour enlever les warning
}

int lock_dsm(void *addr, int mode, uint64_t size){
	int val;

	if ((addr < addr_dsm) || ((addr+size) > (addr_dsm+size_dsm))){
		return -1;
	}

	pthread_mutex_lock(&mutex);
	state = REQUESTING;
	nb_answer = nb_sites-1;
	access_mode_dsm = mode;
	dsm_requested[0] = addr;
	dsm_requested[1] = addr+size;

	uint64_t offset = (addr - addr_dsm);
	val = send_req_mutex(fd_site, nb_sites, mode, offset, size, my_clock);

	pthread_cond_wait(&condition, &mutex);
	pthread_mutex_unlock(&mutex);
	return 0;
}

int unlock_dsm(){
	int val;
	int nb = wait_list[0];

	pthread_mutex_lock(&mutex);
	state = NOT_REQUESTING;
	for (int i = 1; i < nb; i++){
		my_clock++;
		val = send_rep_mutex(wait_list[i], my_clock);
		if (val < 0) return val;
		wait_list[0] = 0;
	}
	pthread_mutex_unlock(&mutex);
	return 0;
}


/* On pourrait peut-être faire une fonction de libération propre de tout ce qui a été ouvert
	et cette fonction serait appelée dans finalize_dsm*/
void finalize_dsm(){
	// Gestion des erreurs et ce ce qui a été ouvert ou non
	// kill des threads
	// fermeture des filedescriptor
	// fermeture des socket
	// free de pageOwner
	// unmmap dsm
	// envoi de end avec des pages si besoin
	// destruction threads, mutex et condition
}
