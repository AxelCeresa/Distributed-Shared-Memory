/* Library + handler & page management */
#include <signal.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdlib.h>
#include "dsm.h"
#include "dsm_data.h"
#include "message_send.h"
#include "network.h"
#include "thread_fn.h"

static void clean(bool panic);

/*******************************************************************************
								Global Structures
*******************************************************************************/

struct _dsm dsm;
struct _page_infos page_infos;
struct _mutex dsm_mutex;
struct _threads threads;
struct _sig_infos sig_infos = {false, false, false, -1};

bool end = false;

/*******************************************************************************
							SIGSEGV & SIGINT Handlers
*******************************************************************************/


// Verifier l'interaction avec les lock - unlock

/* This handler is used to ask*/
/* REGARDER AVEC LES SEND PAGE ET LES LOCK DE DSM POUR SAVOIR QUI FAIT QUOI */
static void handler_sigsegv(int sig, siginfo_t *si, void *unused){
	void *addr = si->si_addr;

	/* This checks if the SIGSEGV is from the DSM or if an error has occurred */
	void* addr_begin = dsm.addr + dsm_mutex.dsm_requested[0];
	void* addr_end = dsm.addr + dsm_mutex.dsm_requested[1];
	if((addr < addr_begin) || (addr > addr_end) || (end == true)) {

		if (end == true){
			clean(true);
		}

		// Throw a new SIGSEGV
		struct sigaction sa;
		sa.sa_flags = 0;
		sigemptyset(&sa.sa_mask);
		sa.sa_handler = SIG_DFL;
		if (sigaction(SIGSEGV, &sa, NULL) == -1){
			end = true;
			return;
		}
	}

	int id_page = ((addr - dsm.addr) / page_infos.PAGE_SIZE);
	
	pthread_mutex_lock(&threads.mutex);
	dsm.clock++;
	if(send_req_page(dsm.fd_list[page_infos.owners[id_page]], id_page) < 0)
		end = true;

	/* Wait for the page */
	pthread_cond_wait(&(page_infos.page_cond), &(threads.mutex));

	/*  */
	if(dsm_mutex.access_mode == MODE_WRITE) {
		for(int i = dsm_mutex.id_page_begin; i <= dsm_mutex.id_page_end; i++) {
			page_infos.owners[i] = 0;
		}
	}
	pthread_mutex_unlock(&threads.mutex);
}



/*******************************************************************************
						Structures initialization & cleanup
*******************************************************************************/

static int initialisation(char *ip, unsigned short port) {
	int check;
	struct in_addr inaddr;

	/* Get the inet address from string */
	check = inet_aton(ip, &inaddr);
	if(check == 0) return -3;

	/* Check the network format */
	dsm.addr_list[0].sin_family = AF_INET;
	dsm.addr_list[0].sin_port = port;
	dsm.addr_list[0].sin_addr = inaddr;

	/* put SIGSEGV handler */
	struct sigaction sa = {0};
	sa.sa_flags = SA_SIGINFO;
	sigfillset(&sa.sa_mask); // A verifier
	sa.sa_sigaction = handler_sigsegv;
	if(sigaction(SIGSEGV, &sa, NULL) == -1) {
		perror("sigaction");
		return -2;
	}

	// Communication between threads
	check = pipe(threads.pipe_message);
	if(check == -1) {
		perror("pipe");
		return -1;
	}
	check = pipe(threads.pipe_accept);
	if(check == -1) {
		perror("pipe");
		return -1;
	}

	/* Initialization of struct _dsm dsm */
	dsm.clock = 0;
	dsm.nb_sites = 1;

	dsm_mutex.status = NOT_REQUESTING;

	// Initialization of the threads' ressources
	pthread_mutex_init(&threads.mutex, NULL);
	pthread_cond_init(&threads.init_cond, NULL);
	pthread_cond_init(&dsm_mutex.access_cond, NULL);
	pthread_cond_init(&page_infos.page_cond, NULL);
	sem_init(&threads.connection_sem, 1, 0);

	// Creation of the threads
	check = pthread_create(&threads.accept, NULL, thread_fn_accept, &port);
	if(check != 0) {
		perror("pthread_create");
		return check;
	}
	check = pthread_create(&threads.message, NULL, thread_fn_message, NULL);
	if(check != 0) {
		perror("pthread_create");
		return check;
	}

	return 0;
}


// gérer si des ressources n'ont pas encore été ouvertes
// gérer la cas de panic == false (peut-être envoi de end)
static void clean(bool panic) {
	int i;

	// If panic -> alert the other sites
	if (panic == true){
		pthread_mutex_lock(&threads.mutex);
		send_panic();
		pthread_mutex_unlock(&threads.mutex);
	}
	
	// End of the threads

	// USE THE PIPES
	char buf = 'E';
	write(threads.pipe_message[1], &buf, 1);
	write(threads.pipe_accept[1], &buf, 1);
	pthread_join(threads.message, NULL);
	pthread_join(threads.accept, NULL);

	// free threads' ressources
	pthread_mutex_destroy(&threads.mutex);
	pthread_cond_destroy(&dsm_mutex.access_cond);
	pthread_cond_destroy(&page_infos.page_cond);
	pthread_cond_destroy(&threads.init_cond);
	sem_destroy(&threads.connection_sem);

	// close sockets and filedescriptors
	for(i = 0; i < dsm.nb_sites; i++) {
		shutdown(dsm.fd_list[i], SHUT_RDWR);
		close(dsm.fd_list[i]);
	}

	// free page_infos.owners and page_infos.clock
	free(page_infos.owners);
	free(page_infos.clock);

	// unmmap the DSM
	munmap(dsm.addr, dsm.size);
}



/*******************************************************************************
							DSM API (defined in dsm.h)
*******************************************************************************/


// Voir page qui n'appartient à personne -> COCO : on doit mettre à -1
void *init_dsm(char *ip, unsigned short port, size_t size){
	page_infos.PAGE_SIZE = getpagesize();

	// dsm initialisation
	dsm.addr = mmap(0, size, PROT_NONE, MAP_ANONYMOUS, -1, 0);
	if (dsm.addr == MAP_FAILED){
		perror("mmap");
		return NULL;
	}
	dsm.size = size;

	dsm_mutex.size_wait_list = 0;
	// Calculation of the number of pages
	page_infos.nb_pages = dsm.size / page_infos.PAGE_SIZE;
	page_infos.nb_pages += ((dsm.size % page_infos.PAGE_SIZE) > 0 ? 1 : 0);
	page_infos.owners = (int*) malloc(sizeof(int)*page_infos.nb_pages);
	page_infos.clock = (int*) malloc(sizeof(int)*page_infos.nb_pages);

	if (page_infos.owners == NULL){
		munmap(dsm.addr, dsm.size);
		return NULL;
	}
	if (page_infos.clock == NULL){
		free(page_infos.owners);
		munmap(dsm.addr, dsm.size);
		return NULL;
	}

	for (int i = 0; i < page_infos.nb_pages; i++){
		page_infos.owners[i] = -1;
		page_infos.clock[i] = 0;
	}

	int check = initialisation(ip, port);
	if(check != 0) {
		clean(true);
		return NULL;
	}

	// Unlock the accept thread
	sem_post(&threads.connection_sem);
	
	return dsm.addr;
}


void *connect_dsm(char* ip, unsigned short port){
	page_infos.PAGE_SIZE = getpagesize();

	if(initialisation(ip, port) != 0)
		return NULL;

	pthread_mutex_lock(&threads.mutex);
	int fd = init_communication_socket(dsm.addr_list[0].sin_addr.s_addr, port);

	if(fd < 0 || send_req_connection(fd) < 0) {
		clean(true);
		pthread_mutex_unlock(&threads.mutex);
		return NULL;
	}

	pthread_cond_wait(&threads.init_cond, &threads.mutex);
	if(end == true) {
		clean(false);
		pthread_mutex_unlock(&threads.mutex);
		return NULL;
	}

	pthread_mutex_unlock(&threads.mutex);
	
	return dsm.addr; 
}


// A faire : gestion appel lock_dsm sans initialisation préalable
int lock_dsm(void *addr, char mode, uint64_t size) {
	int check;
	uint64_t offset = addr - dsm.addr;

	/* Error handling : may changes in the future */
	if(end == true) {
		clean(true);
		exit(1);
	}
	/* If the requested address is out of bounds, returns -1 as an error
	 * The user holds the full responsability of handling the error */
	if((addr < dsm.addr) || ((addr+size) > (dsm.addr + dsm.size)))
		return -1;


	pthread_mutex_lock(&threads.mutex);
	dsm_mutex.status = REQUESTING;
	dsm_mutex.access_mode = mode;
	dsm_mutex.dsm_requested[0] = offset;
	dsm_mutex.dsm_requested[1] = offset + size;
	dsm_mutex.nb_answer = dsm.nb_sites - 1;
	dsm_mutex.id_page_begin = offset / page_infos.PAGE_SIZE;
	dsm_mutex.id_page_end =  (offset + size ) / page_infos.PAGE_SIZE;

	for(int i = 0; i < dsm.nb_sites; i++) {
		check = send_req_mutex(dsm.fd_list[i]);
		if(check < 0) {
			pthread_mutex_unlock(&threads.mutex);
			clean(true);
			return check;
		}
	}

	pthread_cond_wait(&dsm_mutex.access_cond, &threads.mutex);

	/* -> quitter l'attente user pour la section critique (reveil) */
	dsm_mutex.status = IN_CS;
	pthread_mutex_unlock(&threads.mutex);
	return 0;
}


// A faire : gestion appel unlock_dsm sans initialisation ou lock_dsm préalable
int unlock_dsm() {
	if(dsm_mutex.status != IN_CS) return -1;
	int check;

	// check if end
	if(end == true) {
		clean(true);
		exit(1);
	}

	pthread_mutex_lock(&threads.mutex);

	if (dsm_mutex.access_mode == MODE_WRITE){
		for (int i = dsm_mutex.id_page_begin; i <= dsm_mutex.id_page_end; i++){
			page_infos.clock[i]++;
			check = send_invalidate(i);
			if (check < 0){
				clean(true);
				exit(1);
			}
		}
	}


	dsm_mutex.status = NOT_REQUESTING;
	for (int i = 0; i < dsm_mutex.size_wait_list; i++){
		dsm.clock++;
		check = send_rep_mutex(dsm_mutex.wait_list[i]);
		if(check < 0) return check;
	}
	dsm_mutex.size_wait_list = 0;
	pthread_mutex_unlock(&threads.mutex);
	return 0;
}


void finalize_dsm() {

	// check if end
	if(end == true ) {
		clean(true);
		exit(1);
	}

	pthread_mutex_lock(&threads.mutex);

	// Check if site is not the last one in the dsm
	if(dsm.nb_sites > 1) {
		// Calculation of the pages I own
		int i;
		int nb_page_owned = 0;
		for (i = 0; i < page_infos.nb_pages; i++){
			if (page_infos.owners[i] == 0){
				nb_page_owned++;
			}
		}
		int tab_page_id_owned[nb_page_owned];
		char* tab_page_owned[nb_page_owned];
		int j = 0;
		for (i = 0; i < page_infos.nb_pages; i++){
			if (page_infos.owners[i] == 0){
				tab_page_id_owned[j] = i;
				char* page_addr = dsm.addr + (i * page_infos.PAGE_SIZE);
				tab_page_owned[j] = malloc(page_infos.PAGE_SIZE);
				memcpy(tab_page_owned[j], page_addr, page_infos.PAGE_SIZE);
				j++;
			}
		}

		// Send message end
		for (i = 1; i < dsm.nb_sites; i++){
			dsm.clock++;
			send_end(tab_page_id_owned, tab_page_owned);
		}

		// free ressources
		for (i = 0; i < nb_page_owned; i++){
			free(tab_page_owned[i]);
		}
	}

	pthread_mutex_unlock(&threads.mutex);

	// No panic
	clean(true);
}
