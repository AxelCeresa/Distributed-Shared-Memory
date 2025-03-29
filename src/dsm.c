/* Library + handler & page management */
#include "dsm.h"
#include "data_dsm.h"
#include "message_send.h"
#include "thread_fn.h"
#include <unistd.h>
#include <signal.h>

/*********************************GLOBAL VARIABLES************************************/

int SIZE_PAGE; // initialisation impossible statiquement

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
	int val = send_req_page(pageOwner[id_page], id_page, my_clock);
	if (val < 0) error = true;
	pthread_cond_wait(&condition, &mutex);
	pthread_mutex_unlock(&mutex);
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


// A faire : gestion appel lock_dsm sans initialisation préalable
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

// A faire : gestion appel unlock_dsm sans initialisation ou lock_dsm préalable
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
