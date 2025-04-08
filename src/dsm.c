/* Library + handler & page management */
#include <bits/pthreadtypes.h>
#include <pthread.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include "dsm.h"
#include "dsm_data.h"
#include "message_send.h"
#include "thread_fn.h"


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

	// si end == true on peut aussi lever un SIGKILL
	/* This checks if the SIGSEGV is from the DSM */
	if((addr < my_dsm.dsm_requested[0]) || (addr > my_dsm.dsm_requested[1]) || (end == true)) {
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

	int id_page = ((addr - my_dsm.addr) / SIZE_PAGE);
	pthread_mutex_lock(&mutex);
	my_clock++;
	int check = send_req_page(fd_site[page_infos.owner[id_page]], id_page);
	if (check < 0) end = true;

	/* Wait for the page */
	pthread_cond_wait(&(page_infos.page_cond), &(threads.mutex));

	/*  */
	if (my_dsm.access_mode == MODE_WRITE){
		for (int i = my_dsm.id_page_begin; i <= my_dsm.id_page_end; i++){
			page_infos.owner[i] = 0;
		}
	}
	pthread_mutex_unlock(&mutex);
}


static void handler_sigint(int sig) {
	end = true;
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
	sockaddr_list[0].sin_family = AF_INET;
	sockaddr_list[0].sin_port = port;
	sockaddr_list[0].sin_addr = inaddr;


	/* put SIGSEGV handler */
	struct sigaction sa = {0};
	sa.sa_flags = SA_SIGINFO;
	sigfillset(&sa.sa_mask); // A verifier
	sa.sa_sigaction = handler_sigsegv;
	if(sigaction(SIGSEGV, &sa, NULL) == -1) {
		perror("sigaction");
		return -2;
	}

	sigset_t signal_set;
    sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGINT);
	sigaddset(&signal_set, SIGUSR1);
	sigaddset(&signal_set, SIGUSR2);
	sigaddset(&signal_set, SIGSEGV);
    pthread_sigmask(SIG_BLOCK, &signal_set, NULL);

	/* put SIGINT handler */
    sa.sa_handler = handler_sigint;
	sa.sa_flags = 0;
	if (sigaction(SIGINT, &sa, NULL) == -1){
		perror("sigaction");
		return -2;
	}

    // Unmask SIGINT and SIGSEGV in the principal thread
	/* pourquoi tu masques puis demasques ? */
	sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGINT);
	sigaddset(&signal_set, SIGSEGV);
    pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL);

	// Communication between threads
	check = pipe(pfd_thread);
	if(check == -1) {
		perror("pipe");
		return -1;
	}


	/* Initialization of struct _dsm dsm */
	dsm.clock = 0;
	dsm.nb_sites = 1;


	dsm_mutex.status = NOT_REQUESTING;



	pthread_mutex_init(&mutex, NULL);
	pthread_cond_init(&condition_init, NULL);
	pthread_cond_init(&condition_critical_section, NULL);
	pthread_cond_init(&condition_page, NULL);

	// Creation of the threads
	check = pthread_create(&thread_accept, NULL, thread_fn_accept, &port);
	if(check != 0) {
		perror("pthread_create");
		return check;
	}
	check = pthread_create(&thread_message, NULL, thread_fn_message, NULL);
	if(check != 0) {
		perror("pthread_create");
		return check;
	}



	return 0;
}


// gérer si des ressources n'ont pas encore été ouvertes
// gérer la cas de panic == false (peut-être envoi de end)
static void clean(bool panic, int fd_banned){
	int i;

	// If panic -> alert the other sites
	if (panic == true){
		pthread_mutex_lock(&mutex);
		send_panic(fd_banned);
		pthread_mutex_unlock(&mutex);
	}
	
	// End of the threads
	if (sig_infos.sigusr1 == false){
		kill(getpid(), SIGUSR1);
		sig_infos.sigusr1 = true;
	}
	if (sig_infos.sigusr2 == false){
		kill(getpid(), SIGUSR2);
		sig_infos.sigusr2 = true;
	}
	pthread_join(thread_message, NULL);
	pthread_join(thread_accept, NULL);

	// free threads' ressources
	pthread_mutex_destroy(&mutex);
	pthread_cond_destroy(&condition_critical_section);
	pthread_cond_destroy(&condition_page);
	pthread_cond_destroy(&condition_init);

	// close sockets and filedescriptors
	for(i = 0; i < nb_sites; i++) {
		shutdown(fd_site[i], SHUT_RDWR);
		close(fd_site[i]);
	}

	// free page_infos.owner and page_infos.clock
	free(page_infos.owner);
	free(page_infos.clock);

	// unmmap the DSM
	munmap(my_dsm.addr, my_dsm.size);
}



/*******************************************************************************
							DSM API (defined in dsm.h)
*******************************************************************************/


// Voir page qui n'appartient à personne -> COCO : on doit mettre à -1
void *init_dsm(char *ip, unsigned short port, size_t size){
	SIZE_PAGE = getpagesize();

	// my_dsm initialisation
	my_dsm.addr = mmap(0, size, PROT_NONE, MAP_ANONYMOUS, -1, 0);
	if (my_dsm.addr == MAP_FAILED){
		perror("mmap");
		return NULL;
	}
	my_dsm.size = size;

	// Calculation of the number of pages
	my_dsm.nb_pages = my_dsm.size / SIZE_PAGE;
	my_dsm.nb_pages += ((my_dsm.size % SIZE_PAGE) > 0 ? 1 : 0);
	page_infos.owner = (int*) malloc(sizeof(int)*my_dsm.nb_pages);
	page_infos.clock = (int*) malloc(sizeof(int)*my_dsm.nb_pages);

	if (page_infos.owner == NULL){
		munmap(my_dsm.addr, my_dsm.size);
		return NULL;
	}
	if (page_infos.clock == NULL){
		free(page_infos.owner);
		munmap(my_dsm.addr, my_dsm.size);
		return NULL;
	}

	for (int i = 0; i < my_dsm.nb_pages; i++){
		page_infos.owner[i] = -1;
		page_infos.clock[i] = 0;
	}

	int check = initialisation(ip, port);
	if(check != 0) {
		clean(true, sig_infos.fd);
		return NULL;
	}

	return my_dsm.addr;
}


void *connect_dsm(char* ip, unsigned short port){
	SIZE_PAGE = getpagesize();

	int check = initialisation(ip, port);
	if (check != 0){
		return NULL;
	}

	pthread_mutex_lock(&mutex);
	int fd = init_communication_socket(dsm.addr_list[0].sin_addr.s_addr, port);
	if(fd < 0 || send_req_connection(fd) < 0) {
		clean(true, sig_infos.fd);
		pthread_mutex_unlock(&mutex);
		return NULL;
	}

	pthread_cond_wait(&condition_init, &mutex);
	if (end == true){
		clean(false, -1);
		pthread_mutex_unlock(&mutex);
		return NULL;
	}

	pthread_mutex_unlock(&mutex);
	
	return my_dsm.addr; 
}


// A faire : gestion appel lock_dsm sans initialisation préalable
int lock_dsm(void *addr, char mode, uint64_t size){
	int check;

	// check if end
	if (end == true){
		clean(true, sig_infos.fd);
		exit(1);
	}

	if ((addr < my_dsm.addr) || ((addr+size) > (my_dsm.addr+my_dsm.size))){
		return -1;
	}

	pthread_mutex_lock(&th_mutex);
	state = REQUESTING;
	nb_answer = nb_sites-1;
	my_dsm.access_mode = mode;
	my_dsm.dsm_requested[0] = addr;
	my_dsm.dsm_requested[1] = addr+size;

	uint64_t offset = (addr - my_dsm.addr);
	check = send_req_mutex(mode, offset, size);
	if (check < 0){
		pthread_mutex_unlock(&mutex);
		clean(true, sig_infos.fd);
		return check;
	}

	pthread_cond_wait(&mutex.wakeup, &th_mutex);

	mutex.status = IN_CS;
	// Set the clock of the reserved pages
	if (mode == MODE_WRITE){
		my_dsm.id_page_begin = (addr - my_dsm.addr) / SIZE_PAGE;
		my_dsm.id_page_end = (addr + size - my_dsm.addr) / SIZE_PAGE;
		for (int i = my_dsm.id_page_begin; i <= my_dsm.id_page_end; i++){
			page_infos.clock[i]++;
		}
	}

	pthread_mutex_unlock(&th_mutex);
	return 0;
}

// A faire : gestion appel unlock_dsm sans initialisation ou lock_dsm préalable
int unlock_dsm() {
	if(mutex.status != IN_CS)
	int check;
	int nb = wait_list[0];

	// check if end
	if (end == true){
		clean(true, sig_infos.fd);
		exit(1);
	}

	pthread_mutex_lock(&th_mutex);
	mutex.status = NOT_REQUESTING;
	for (int i = 1; i < nb; i++){
		my_clock++;
		check = send_rep_mutex(mutex.wait_list[i]);
		if(check < 0) return check;
		wait_list[0] = 0;
	}
	pthread_mutex_unlock(&th_mutex);
	return 0;
}


void finalize_dsm() {

	// check if end
	if(end == true ) {
		clean(true, sig_infos.fd);
		exit(1);
	}

	// Calculation of the pages I own
	int i;
	int nb_page_owned = 0;
	pthread_mutex_lock(&mutex);
	for (i = 0; i < my_dsm.nb_pages; i++){
		if (page_infos.owner[i] == 0){
			nb_page_owned++;
		}
	}
	int tab_page_id_owned[nb_page_owned];
	char* tab_page_owned[nb_page_owned];
	int j = 0;
	for (i = 0; i < my_dsm.nb_pages; i++){
		if (page_infos.owner[i] == 0){
			tab_page_id_owned[j] = i;
			char* page_addr = my_dsm.addr + (i * SIZE_PAGE);
			tab_page_owned[j] = malloc(SIZE_PAGE);
			memcpy(tab_page_owned[j], page_addr, SIZE_PAGE);
			j++;
		}
	}

	// Send message end
	for (i = 1; i < nb_sites; i++){
		send_end(tab_page_id_owned, tab_page_owned);
	}
	pthread_mutex_unlock(&mutex);

	// free ressources
	for (i = 0; i < nb_page_owned; i++){
		free(tab_page_owned[i]);
	}

	// No panic
	clean(true, sig_infos.fd);
}
