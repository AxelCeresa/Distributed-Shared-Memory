/* Library + handler & page management */
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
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
struct _barrier barrier;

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
	void* addr_begin = dsm.addr;   			// dsm.addr + dsm_mutex.dsm_requested[0];
	void* addr_end = dsm.addr + dsm.size;  	// dsm.addr + dsm_mutex.dsm_requested[1];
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
			exit(1);
		}

		return;
	}

	int id_page = ((addr - dsm.addr) / page_infos.PAGE_SIZE);
	
	pthread_mutex_lock(&threads.mutex);

	if (page_infos.owners[id_page] == 0 || page_infos.owners[id_page] == -1){
		void *addr = dsm.addr + (id_page * page_infos.PAGE_SIZE);
		int check = mprotect(addr, 20, PROT_READ | PROT_WRITE);
		page_infos.owners[id_page] = 0;
		pthread_mutex_unlock(&threads.mutex);
		if(check == -1) {
			end = true;
			return;
		}
		return;
	}

	dsm.clock++;
	if(send_req_page(dsm.fd_list[page_infos.owners[id_page]], id_page) < 0){
		end = true;
		return;
	}
	page_infos.requested_page = id_page;

	/* Wait for the page */
	pthread_cond_wait(&(page_infos.page_cond), &(threads.mutex));

	pthread_mutex_unlock(&threads.mutex);
}



/*******************************************************************************
						Structures initialization & cleanup
*******************************************************************************/

static int initialisation(char *ip, unsigned short port) {
	int check;
	struct in_addr inaddr;

	/* Get the inet address from string */
	check = inet_pton(AF_INET, ip, &inaddr);
	if(check != 1) return -1;

	/* Check the network format */

	dsm.addr_list[0].sin_family = AF_INET;
	dsm.addr_list[0].sin_port = port;
	dsm.addr_list[0].sin_addr.s_addr = ntohl(inaddr.s_addr);

	/* put SIGSEGV handler */
	struct sigaction sa = {0};
	sa.sa_flags = SA_SIGINFO;
	sigfillset(&sa.sa_mask); // A verifier
	sa.sa_sigaction = handler_sigsegv;
	if(sigaction(SIGSEGV, &sa, NULL) == -1) {
		perror("sigaction");
		return -1;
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
		goto error_initialisation1;
	}

	/* Initialization of struct _dsm dsm */
	dsm.clock = 0;
	dsm.nb_sites = 1;

	/* Initialization to facilitate the clean */
	for (int i = 0; i < MAX_USER; i++){
		dsm.fd_list[i] = -1;
	}

	/* Multiple Initialisations */
	dsm_mutex.status = NOT_REQUESTING;
	dsm.listening_port = port;
	threads.received_panic = false;
	threads.connection_in_progress = false;
	barrier.nb_waiting = 0;
	barrier.nb_finalized = 0;

	// Initialization of the threads' ressources
	// They never return an error code
	pthread_mutex_init(&threads.mutex, NULL);
	pthread_cond_init(&threads.init_cond, NULL);
	pthread_cond_init(&threads.connection_in_progress_cond, NULL);
	pthread_cond_init(&dsm_mutex.access_cond, NULL);
	pthread_cond_init(&page_infos.page_cond, NULL);
	pthread_cond_init(&barrier.wait_cond, NULL);
	pthread_cond_init(&barrier.finalize_cond, NULL);

	check = sem_init(&threads.connection_sem, 0, 0);
	if (check == -1) goto error_initialisation2;

	// Creation of the threads
	check = pthread_create(&threads.accept, NULL, thread_fn_accept, NULL);
	if(check != 0) {
		perror("pthread_create");
		goto error_initialisation3;
	}
	check = pthread_create(&threads.message, NULL, thread_fn_message, NULL);
	if(check != 0) {
		perror("pthread_create");
		goto error_initialisation3;
	}

	return 0;

error_initialisation3:
	sem_destroy(&threads.connection_sem);
error_initialisation2:
	pthread_mutex_destroy(&threads.mutex);
	pthread_cond_destroy(&threads.init_cond);
	pthread_cond_destroy(&threads.connection_in_progress_cond);
	pthread_cond_destroy(&dsm_mutex.access_cond);
	pthread_cond_destroy(&page_infos.page_cond);
	pthread_cond_destroy(&barrier.wait_cond);
	pthread_cond_destroy(&barrier.finalize_cond);
	close(threads.pipe_accept[0]);
	close(threads.pipe_accept[1]);
error_initialisation1:
	close(threads.pipe_message[0]);
	close(threads.pipe_message[1]);
	return -1;
}


// gérer si des ressources n'ont pas encore été ouvertes
// gérer la cas de panic == false (peut-être envoi de end)
static void clean(bool panic) {
	int i;

	// End of the site
	end = true;

	// If panic -> alert the other sites
	if (panic == true){
		pthread_mutex_lock(&threads.mutex);
		dsm.clock++;
		send_panic();
		pthread_mutex_unlock(&threads.mutex);
	}
	
	// End of the threads

	// USE THE PIPES
	char buf = 'E';
	write(threads.pipe_message[1], &buf, 1);
	write(threads.pipe_accept[1], &buf, 1);
	sem_post(&threads.connection_sem); // In case the accept thread is blocked
	pthread_join(threads.message, NULL);
	pthread_join(threads.accept, NULL);

	// free threads' ressources
	pthread_mutex_destroy(&threads.mutex);
	pthread_cond_destroy(&threads.init_cond);
	pthread_cond_destroy(&threads.connection_in_progress_cond);
	pthread_cond_destroy(&dsm_mutex.access_cond);
	pthread_cond_destroy(&page_infos.page_cond);
	pthread_cond_destroy(&barrier.wait_cond);
	pthread_cond_destroy(&barrier.finalize_cond);
	sem_destroy(&threads.connection_sem);

	// close pipes
	close(threads.pipe_message[0]);
	close(threads.pipe_message[1]);
	close(threads.pipe_accept[0]);
	close(threads.pipe_accept[1]);

	// free page_infos.owners and page_infos.clock
	free(page_infos.owners);
	free(page_infos.clock);

	// unmmap the DSM
	if (dsm.addr == NULL) return;
	munmap(dsm.addr, dsm.size);

	// close sockets and filedescriptors
	for(i = 0; i < dsm.nb_sites; i++) {
		if (dsm.fd_list[i] != -1){
			shutdown(dsm.fd_list[i], SHUT_RDWR);
			close(dsm.fd_list[i]);
		}
	}
}



/*******************************************************************************
							DSM API (defined in dsm.h)
*******************************************************************************/


// Voir page qui n'appartient à personne -> COCO : on doit mettre à -1
void *init_dsm(char *ip, unsigned short port, size_t size){
	page_infos.PAGE_SIZE = getpagesize();

	// dsm initialisation
	dsm.addr = mmap(0, size, PROT_NONE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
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
		goto error_init_dsm1;
	}
	if (page_infos.clock == NULL){
		goto error_init_dsm2;
	}

	for (int i = 0; i < page_infos.nb_pages; i++){
		page_infos.owners[i] = -1;
		page_infos.clock[i] = 0;
	}

	int check = initialisation(ip, port);
	if(check == -1) {
		goto error_init_dsm3;
	}

	// Unlock the accept thread and initiate the semaphore for later
	sem_post(&threads.connection_sem);
	sem_post(&threads.connection_sem);
	
	return dsm.addr;

error_init_dsm3:
	free(page_infos.clock);
error_init_dsm2:
	free(page_infos.owners);
error_init_dsm1:
	munmap(dsm.addr, dsm.size);
	return NULL;
}


// Voir adresse IP
void *connect_dsm(char *local_ip, unsigned short local_port, char *remote_ip, unsigned short remote_port){
	struct in_addr inaddr;
	page_infos.PAGE_SIZE = getpagesize();

	/* Get the inet address from string */
	int check = inet_pton(AF_INET, remote_ip, &inaddr);
	if(check != 1) return NULL;

	if(initialisation(local_ip, local_port) == -1)
		return NULL;

	pthread_mutex_lock(&threads.mutex);

	/* Initialization to facilitate the clean */
	dsm.addr = NULL;
	page_infos.owners = NULL;
	page_infos.clock = NULL;

	int fd = init_communication_socket(ntohl(inaddr.s_addr), remote_port);
	if (fd == -1){
		pthread_mutex_unlock(&threads.mutex);
		clean(false);
		return NULL;
	}

	dsm.fd_list[1] = fd;
	dsm.nb_sites = 2;

	// Update of the thread message
	char buf = 'U';
	if (write(threads.pipe_message[1], &buf, 1) < 1){
		goto error_connect_dsm;
	}

	// Send the listening port
	if (send_initialisation(fd, 'N') < 0){
		goto error_connect_dsm;
	}

	dsm.clock++;
	if(fd < 0 || send_req_connection(fd) < 0) {
		goto error_connect_dsm;
	}

	pthread_cond_wait(&threads.init_cond, &threads.mutex);
	if(end == true) {
		goto error_connect_dsm;
	}

	pthread_mutex_unlock(&threads.mutex);

	// Unlock the accept thread and initiate the semaphore for later
	sem_post(&threads.connection_sem);
	sem_post(&threads.connection_sem);
	
	return dsm.addr; 

error_connect_dsm:
	pthread_mutex_unlock(&threads.mutex);
	clean(true);
	return NULL;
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
	dsm_mutex.request_clock = dsm.clock;
	dsm_mutex.dsm_requested[0] = offset;
	dsm_mutex.dsm_requested[1] = offset + size;
	dsm_mutex.nb_answer = dsm.nb_sites - 1;
	dsm_mutex.id_page_begin = offset / page_infos.PAGE_SIZE;
	dsm_mutex.id_page_end =  (offset + size ) / page_infos.PAGE_SIZE;

	printf("--- %d REQUESTING\n", dsm.addr_list[0].sin_port);

	// if alone
	if(dsm_mutex.nb_answer == 0){
		dsm_mutex.status = IN_CS;
		pthread_mutex_unlock(&threads.mutex);
		return 0;
	}

	dsm.clock++;
	for(int i = 1; i < dsm.nb_sites; i++) {
		check = send_req_mutex(dsm.fd_list[i]);
		if(check < 0) {
			pthread_mutex_unlock(&threads.mutex);
			clean(true);
			return check;
		}
	}

	pthread_cond_wait(&dsm_mutex.access_cond, &threads.mutex);
	if (end == true){
		pthread_mutex_unlock(&threads.mutex);
		clean(true);
		return -1;
	}

	printf("--- %d IN CS\n", dsm.addr_list[0].sin_port);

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
			dsm.clock++;
			page_infos.clock[i]++;
			check = send_invalidate(i);
			if (check < 0){
				clean(true);
				exit(1);
			}
		}
	}


	dsm_mutex.status = NOT_REQUESTING;
	dsm.clock++;
	for (int i = 0; i < dsm_mutex.size_wait_list; i++){
		check = send_rep_mutex(dsm_mutex.wait_list[i]);
		if(check < 0) return check;
	}
	dsm_mutex.size_wait_list = 0;
	pthread_mutex_unlock(&threads.mutex);
	return 0;
}

int wait_dsm(unsigned int nb){
	int check;

	// check if an error has occured
	if(end == true ) {
		clean(true);
		exit(1);
	}

	if (nb == 0){
		return -1;
	}
	
	pthread_mutex_lock(&threads.mutex);

	printf("@@@ %d WAITING\n", dsm.addr_list[0].sin_port);

	dsm_mutex.status = WAITING;
	while(threads.connection_in_progress == true){
		pthread_mutex_unlock(&threads.mutex);
		sleep(1);
		pthread_mutex_lock(&threads.mutex);
	}

	barrier.max_waiting = nb;
	barrier.nb_waiting++;
	dsm.clock++;
	for (int i = 1; i < dsm.nb_sites; i++){
		printf("Send wait %d\n", dsm.addr_list[i].sin_port);
		check = send_wait(dsm.fd_list[i]);
		if (check < 0){
			pthread_mutex_unlock(&threads.mutex);
			return check;
		}
	}

	while(barrier.nb_waiting != barrier.max_waiting){
		printf("%d blocage wait --> %d\n", dsm.addr_list[0].sin_port, barrier.nb_waiting);
		pthread_cond_wait(&barrier.wait_cond, &threads.mutex);
	}

	pthread_mutex_unlock(&threads.mutex);

	return 0;
}


int finalize_dsm() {
	int check;

	// check if an error has occured
	if(end == true) {
		clean(true);
		exit(1);
	}

	// Send message end
	pthread_mutex_lock(&threads.mutex);
	dsm_mutex.status = ENDED;

	// End of the thread accept
	char buf = 'E';
	if (write(threads.pipe_accept[1], &buf, 1) < 1){
		pthread_mutex_unlock(&threads.mutex);
		return -1;
	}

	while(threads.connection_in_progress == true){
		pthread_cond_wait(&threads.connection_in_progress_cond, &threads.mutex);
	}

	//printf("@@@ %d ENDING\n", dsm.addr_list[0].sin_port);

	barrier.nb_finalized++;
	dsm.clock++;
	for (int i = 1; i < dsm.nb_sites; i++){
		check = send_end(dsm.fd_list[i]);
		if (check < 0){
			pthread_mutex_unlock(&threads.mutex);
			return check;
		}
	}

	while(barrier.nb_finalized != dsm.nb_sites){
		//printf("%d blocage end --> %d\n", dsm.addr_list[0].sin_port, barrier.nb_finalized);
		pthread_cond_wait(&barrier.finalize_cond, &threads.mutex);
	}

	pthread_mutex_unlock(&threads.mutex);
	printf("@@@ %d ENDED\n", dsm.addr_list[0].sin_port);

	// No panic
	clean(false);
	return 0;
}
