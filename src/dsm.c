/* Library + handler & page management */
#include <signal.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include "dsm.h"
#include "dsm_data.h"
#include "message_receive.h"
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


/* Routine called by the SIGSEGV signal
 * it allows the thread user to check the validity of a page
 * and ask for its content on the network on first-access */
static void handler_sigsegv(int sig, siginfo_t *si, void *unused){
	void *addr = si->si_addr;

	/* This checks if the SIGSEGV is from the DSM or if an error has occurred */
	void *addr_begin = dsm.addr;
	void *addr_end = dsm.addr + dsm.size;
	if ((addr < addr_begin) || (addr > addr_end) || (end == true)) {

		if (end == true)
			clean(true);

		/* Throw a new SIGSEGV */ 
		struct sigaction sa;
		sa.sa_flags = 0;
		sigemptyset(&sa.sa_mask);
		sa.sa_handler = SIG_DFL;
		if (sigaction(SIGSEGV, &sa, NULL) == -1)
			exit(1);

		return;
	}

	int id_page = ((addr - dsm.addr) / page_infos.PAGE_SIZE);
	
	pthread_mutex_lock(&threads.mutex);

	/* checks if the page is currently owned by someone else; if not, we can
	 * access directly to the content of the page */
	if (page_infos.owners[id_page] == 0 || page_infos.owners[id_page] == -1){
		page_infos.owners[id_page] = 0;

		void *addr = dsm.addr + (id_page * page_infos.PAGE_SIZE);
		int check = mprotect(addr, page_infos.PAGE_SIZE, PROT_READ | PROT_WRITE);
		pthread_mutex_unlock(&threads.mutex);
		if(check == -1) {
			end = true;
			return;
		}
		return;
	}

	dsm.clock++;
	if(send_req_page(dsm.fd_list[page_infos.owners[id_page]], id_page) < 0) {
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


/* Function called by every site to initialize the
 * local structures and the 'mailbox' thread */
static int initialisation(char *ip, unsigned short port) {
	int check;
	struct in_addr inaddr;

	/* Get the inet address from string */
	check = inet_pton(AF_INET, ip, &inaddr);
	if(check != 1) return -1;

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

	// Initialization of the communication between threads
	check = pipe(threads.pipe_message);
	if(check == -1) {
		perror("pipe");
		return -1;
	}

	dsm_mutex.status = NOT_REQUESTING;
	dsm_mutex.size_wait_list = 0;
	barrier.nb_waiting = 0;
	barrier.nb_finalized = 0;

	// Initialization of the threads' ressources
	// They never return an error code
	pthread_mutex_init(&threads.mutex, NULL);
	pthread_cond_init(&dsm_mutex.access_cond, NULL);
	pthread_cond_init(&page_infos.page_cond, NULL);
	pthread_cond_init(&barrier.wait_cond, NULL);
	pthread_cond_init(&barrier.finalize_cond, NULL);


	check = pthread_create(&threads.message, NULL, thread_fn_message, NULL);
	if(check != 0) {
		perror("pthread_create");
		goto error_initialisation;
	}

	return 0;


error_initialisation:
	pthread_mutex_destroy(&threads.mutex);
	pthread_cond_destroy(&dsm_mutex.access_cond);
	pthread_cond_destroy(&page_infos.page_cond);
	pthread_cond_destroy(&barrier.wait_cond);
	pthread_cond_destroy(&barrier.finalize_cond);
	close(threads.pipe_message[0]);
	close(threads.pipe_message[1]);
	return -1;
}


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
	

	// Use of the pipes to make the threads end
	char buf = 'E';
	write(threads.pipe_message[1], &buf, 1);
	pthread_join(threads.message, NULL);

	// free threads' ressources
	pthread_mutex_destroy(&threads.mutex);
	pthread_cond_destroy(&dsm_mutex.access_cond);
	pthread_cond_destroy(&page_infos.page_cond);
	pthread_cond_destroy(&barrier.wait_cond);
	pthread_cond_destroy(&barrier.finalize_cond);

	// close pipe
	close(threads.pipe_message[0]);
	close(threads.pipe_message[1]);

	// free page_infos.owners and page_infos.clock
	free(page_infos.owners);
	free(page_infos.clock);

	// unmmap the DSM
	if (dsm.addr == NULL) return;
	munmap(dsm.addr, dsm.size);

	// close sockets and filedescriptors
	for(i = 0; i < dsm.nb_sites; i++) {
		if (dsm.fd_list[i] != -1) {
			shutdown(dsm.fd_list[i], SHUT_RDWR);
			close(dsm.fd_list[i]);
		}
	}
}



/*******************************************************************************
							DSM API (defined in dsm.h)
*******************************************************************************/


/* User-call initializing a brand new DSM, must be called 
 * only once per instance of shared memory */
void *init_dsm(char *ip, unsigned short port, size_t size){
	page_infos.PAGE_SIZE = getpagesize();

	// dsm initialisation
	dsm.addr = mmap(0, size, PROT_NONE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
	if (dsm.addr == MAP_FAILED) {
		perror("mmap");
		return NULL;
	}
	

	for (int i = 0; i < MAX_USER; i++)
		dsm.fd_list[i] = -1;

	dsm.size = size;
	dsm.clock = 0;
	dsm.nb_sites = 1;
	dsm.listening_port = port;


	// Calculation of the number of pages
	page_infos.nb_pages = dsm.size / page_infos.PAGE_SIZE;
	page_infos.nb_pages += ((dsm.size % page_infos.PAGE_SIZE) > 0 ? 1 : 0);
	page_infos.owners = (int*) malloc(sizeof(int)*page_infos.nb_pages);
	page_infos.clock = (int*) malloc(sizeof(int)*page_infos.nb_pages);

	if (page_infos.owners == NULL)
		goto error_init_dsm1;
	if (page_infos.clock == NULL)
		goto error_init_dsm2;

	for (int i = 0; i < page_infos.nb_pages; i++) {
		page_infos.owners[i] = -1;
		page_infos.clock[i] = 0;
	}

	/* Creation of the Server Socket */
	int fd_accept = init_accept_socket(dsm.listening_port);
	if (fd_accept == -1)
		return NULL;

	dsm.fd_list[0] = fd_accept;

	int check = initialisation(ip, port);
	if(check == -1)
		goto error_init_dsm3;
	
	return dsm.addr;

error_init_dsm3:
	free(page_infos.clock);
error_init_dsm2:
	free(page_infos.owners);
error_init_dsm1:
	munmap(dsm.addr, dsm.size);
	return NULL;
}


/* User-call requesting a connexion to a DSM
 * represented by the site whom address is passed in parameters.
 * The DSM must have been initialized prior to this call */
void *connect_dsm(char *local_ip, unsigned short local_port, char *remote_ip, unsigned short remote_port) {
	struct in_addr inaddr;
	page_infos.PAGE_SIZE = getpagesize();

	/* Get the inet address from string */
	int check = inet_pton(AF_INET, remote_ip, &inaddr);
	if(check != 1) return NULL;

	/* Some initializations */
	for (int i = 0; i < MAX_USER; i++)
		dsm.fd_list[i] = -1;

	dsm.addr = NULL;
	dsm.listening_port = local_port;
	dsm.clock = 0;
	page_infos.owners = NULL;
	page_infos.clock = NULL;
	
	/* Creation of the Server Socket */
	int fd_accept = init_accept_socket(dsm.listening_port);
	if (fd_accept == -1)
		return NULL;

	dsm.fd_list[0] = fd_accept;

	int fd = init_communication_socket(ntohl(inaddr.s_addr), remote_port);
	if (fd == -1)
		goto error_connect_dsm;
	
	dsm.fd_list[1] = fd;


	// Send the listening port
	dsm.clock++;
	check = send_initialisation(fd, 'N');
	if (check < 0) goto error_connect_dsm;

	check = recv_rep_connection(fd);
	if (check < 0) goto error_connect_dsm;

	check = initialisation(local_ip, local_port);
	if (check < 0) {
		clean(false);
		return NULL;
	}
	
	return dsm.addr;


error_connect_dsm:
	for (int i = 0; i < MAX_USER; i++) {
		if (dsm.fd_list[i] != -1) {
			shutdown(dsm.fd_list[i], 2);
			close(dsm.fd_list[i]);
		}
	}
	return NULL;
}


/* User-call requesting a lock on a given memory area
 * the call to the function can block the thread until
 * the request has been validated by the DSM */
int lock_dsm(void *addr, char mode, uint64_t size) {
	int check;
	uint64_t offset = addr - dsm.addr;

	/* check if an error has occured */
	if (end == true) {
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

	
	dsm.clock++;
	for(int i = 1; i < dsm.nb_sites; i++) {
		check = send_req_mutex(dsm.fd_list[i]);
		if(check < 0) {
			pthread_mutex_unlock(&threads.mutex);
			clean(true);
			return check;
		}
	}

	/* Wait until the agreement of the other sites */
	while (dsm_mutex.nb_answer != 0){
		pthread_cond_wait(&dsm_mutex.access_cond, &threads.mutex);
		if (end == true){
			pthread_mutex_unlock(&threads.mutex);
			clean(true);
			return -1;
		}
	}

	dsm_mutex.status = IN_CS;
	pthread_mutex_unlock(&threads.mutex);
	return 0;
}


/* User-call freeing the previously locked memory area */
int unlock_dsm() {
	if(dsm_mutex.status != IN_CS) return -1;
	int check;

	/* check if an error has occured */
	if (end == true) {
		clean(true);
		exit(1);
	}

	pthread_mutex_lock(&threads.mutex);

	/* If the page has been modified, send an invalidation
	 * to all the sites in the DSM*/
	if (dsm_mutex.access_mode == MODE_WRITE) {
		for (int i = dsm_mutex.id_page_begin; i <= dsm_mutex.id_page_end; i++) {

			// we haven't modified the page
			if (page_infos.owners[i] != 0)
				continue;

			dsm.clock++;
			page_infos.clock[i]++;
			for (int j = 1; j < dsm.nb_sites; j++) {
				check = send_invalidate(dsm.fd_list[j], i);
				if (check < 0) {
					clean(true);
					exit(1);
				}
			}
		}
	}


	/* Granting the lock request of
	 * everyone in the wait_list */
	dsm_mutex.status = NOT_REQUESTING;
	dsm.clock++;
	for (int i = 0; i < dsm_mutex.size_wait_list; i++) {
		check = send_rep_mutex(dsm_mutex.wait_list[i]);
		if(check < 0) return check;
	}
	dsm_mutex.size_wait_list = 0;
	
	pthread_mutex_unlock(&threads.mutex);
	return 0;
}


/* Synchronization feature allowing the current site
 * to wait for 'nb'-1 peers reaching the call to wait_dsm() */
int wait_dsm(unsigned int nb){
	int check;

	/* check if an error has occured */
	if (end == true) {
		clean(true);
		exit(1);
	}

	if (nb == 0)
		return -1;
	
	pthread_mutex_lock(&threads.mutex);

	dsm_mutex.status = WAITING;
	barrier.max_waiting = nb;
	barrier.nb_waiting++;
	dsm.clock++;
	for (int i = 1; i < dsm.nb_sites; i++){
		check = send_wait(dsm.fd_list[i]);
		if (check < 0){
			pthread_mutex_unlock(&threads.mutex);
			return check;
		}
	}

	/* Wait until every sites are waiting */
	while(barrier.nb_waiting != barrier.max_waiting) {
		pthread_cond_wait(&barrier.wait_cond, &threads.mutex);
		/* check if an error has occured */
		if (end == true) {
			clean(true);
			exit(1);
		}
	}
	barrier.nb_waiting = 0;

	pthread_mutex_unlock(&threads.mutex);
	return 0;
}


/* Implementation of the library-function 
 * finalize_dsm freeing all the allocated
 * memory and structures */
int finalize_dsm() {
	int check;

	/* check if an error has occured */
	if(end == true) {
		clean(true);
		exit(1);
	}

	/* Forward the end message in the DSM */
	pthread_mutex_lock(&threads.mutex);
	dsm_mutex.status = ENDED;
	barrier.nb_finalized++;
	dsm.clock++;
	for (int i = 1; i < dsm.nb_sites; i++) {
		check = send_end(dsm.fd_list[i]);
		if (check < 0) {
			pthread_mutex_unlock(&threads.mutex);
			return check;
		}
	}

	/* Wait until every sites' end */
	while(barrier.nb_finalized != dsm.nb_sites) {
		pthread_cond_wait(&barrier.finalize_cond, &threads.mutex);
		if(end == true) {
			clean(true);
			exit(1);
		}
	}

	pthread_mutex_unlock(&threads.mutex);

	clean(false);
	return 0;
}
