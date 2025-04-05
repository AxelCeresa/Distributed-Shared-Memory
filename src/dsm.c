/* Library + handler & page management */
#include "dsm.h"
#include "data_dsm.h"
#include "message_send.h"
#include "thread_fn.h"
#include <bits/pthreadtypes.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <signal.h>

/*********************************GLOBAL VARIABLES************************************/

int SIZE_PAGE; // initialisation impossible statiquement

int pfd_thread[2];
uint64_t my_clock;
struct _dsm my_dsm;
struct _page_infos page_infos;
int fd_site[MAX_USER];
struct sockaddr_in sockaddr_list[MAX_USER];
int nb_sites;
bool end = false;

// Riccard-Aggrawala
uint8_t state;
int wait_list[MAX_USER] = {0};
int nb_answer;

pthread_mutex_t mutex;
pthread_cond_t condition_critical_section;
pthread_cond_t condition_page;
pthread_cond_t condition_init;
pthread_t thread_accept;
pthread_t thread_message;
struct _sig_infos sig_infos = {false, false, false, -1};



/************************************Signals' Handler********************************/

// VErifier l'interaction avec les lock - unlock 
static void handler_sigsegv(int sig, siginfo_t *si, void *unused){
	void* addr = si->si_addr;

	// si end == true on peut aussi lever un SIGKILL
	if ((addr < my_dsm.dsm_requested[0]) || (addr > my_dsm.dsm_requested[1]) || (end == true)){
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
	int val = send_req_page(fd_site[page_infos.owner[id_page]], id_page);
	if (val < 0) end = true;
	pthread_cond_wait(&condition_page, &mutex);

	// set the page owner
	if (my_dsm.access_mode == MODE_WRITE){
		for (int i = my_dsm.id_page_begin; i <= my_dsm.id_page_end; i++){
			page_infos.owner[i] = 0;
		}
	}
	pthread_mutex_unlock(&mutex);
}


static void handler_sigint(int sig){
	end = true;
}

/********************************UTILITARIES FUNCTIONS*****************************/

static int initialisation(char* ip, unsigned short port){
	int val;
	
	state = NOT_REQUESTING;
	my_clock = 0;
	nb_sites = 1;

	// Network
	struct in_addr inaddr;
	val = inet_aton(ip, &inaddr);
	if (val == 0){
		return -3;
	}
	// A mettre sous format reseau ou non
	sockaddr_list[0].sin_family = AF_INET;
	sockaddr_list[0].sin_port = port;
	sockaddr_list[0].sin_addr = inaddr;


	// Implementation of the SIGSEGV's handler
	struct sigaction sa = {0};
	sa.sa_flags = SA_SIGINFO;
	sigfillset(&sa.sa_mask); // A verifier
	sa.sa_sigaction = handler_sigsegv;
	if (sigaction(SIGSEGV, &sa, NULL) == -1){
		perror("sigaction");
		return -2;
	}

	// Communication between threads
	val = pipe(pfd_thread);
	if (val == -1){
		perror("pipe");
		return -1;
	}

	// Block SIGINT, SIGUSR1, SIGUSR2 and SIGSEGV for all threads
	sigset_t signal_set;
    sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGINT);
	sigaddset(&signal_set, SIGUSR1);
	sigaddset(&signal_set, SIGUSR2);
	sigaddset(&signal_set, SIGSEGV);
    pthread_sigmask(SIG_BLOCK, &signal_set, NULL);


	// Creation of the threads' ressources
	pthread_mutex_init(&mutex, NULL);
	pthread_cond_init(&condition_init, NULL);
	pthread_cond_init(&condition_critical_section, NULL);
	pthread_cond_init(&condition_page, NULL);

	// Creation of the threads
	val = pthread_create(&thread_accept, NULL, thread_fn_accept, &port);
	if (val != 0){
		perror("pthread_create");
		return val;
	}
	val = pthread_create(&thread_message, NULL, thread_fn_message, NULL);
	if (val != 0){
		perror("pthread_create");
		return val;
	}

	// Implementation of the SIGINT's handler
    sa.sa_handler = handler_sigint;
	sa.sa_flags = 0;
	if (sigaction(SIGINT, &sa, NULL) == -1){
		perror("sigaction");
		return -2;
	}

    // Unmask SIGINT and SIGSEGV in the principal thread
	sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGINT);
	sigaddset(&signal_set, SIGSEGV);
    pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL);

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
	for (i = 0; i < nb_sites; i++){
		shutdown(fd_site[i], SHUT_RDWR);
		close(fd_site[i]);
	}

	// free page_infos.owner and page_infos.clock
	free(page_infos.owner);
	free(page_infos.clock);

	// unmmap the DSM
	munmap(my_dsm.addr, my_dsm.size);
}



/**************************************DSM API**************************************/

// Voir page qui n'appartient à personne
void *init_dsm(char* ip, unsigned short port, size_t size){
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

	int val = initialisation(ip, port);
	if (val != 0){
		clean(true, sig_infos.fd);
		return NULL;
	}

	return my_dsm.addr;
}


void *connect_dsm(char* ip, unsigned short port){
	SIZE_PAGE = getpagesize();

	int val = initialisation(ip, port);
	if (val != 0){
		return NULL;
	}

	pthread_mutex_lock(&mutex);
	int fd = send_req_connection(sockaddr_list[0].sin_addr.s_addr, port);
	if (fd < 0){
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
int lock_dsm(void *addr, int mode, uint64_t size){
	int val;

	// check if end
	if (end == true){
		clean(true, sig_infos.fd);
		exit(1);
	}

	if ((addr < my_dsm.addr) || ((addr+size) > (my_dsm.addr+my_dsm.size))){
		return -1;
	}

	pthread_mutex_lock(&mutex);
	state = REQUESTING;
	nb_answer = nb_sites-1;
	my_dsm.access_mode = mode;
	my_dsm.dsm_requested[0] = addr;
	my_dsm.dsm_requested[1] = addr+size;

	uint64_t offset = (addr - my_dsm.addr);
	val = send_req_mutex(mode, offset, size);
	if (val < 0){
		pthread_mutex_unlock(&mutex);
		clean(true, sig_infos.fd);
		return val;
	}

	pthread_cond_wait(&condition_critical_section, &mutex);

	state = IN_CS;
	// Set the clock of the reserved pages
	if (mode == MODE_WRITE){
		my_dsm.id_page_begin = (addr - my_dsm.addr) / SIZE_PAGE;
		my_dsm.id_page_end = (addr + size - my_dsm.addr) / SIZE_PAGE;
		for (int i = my_dsm.id_page_begin; i <= my_dsm.id_page_end; i++){
			page_infos.clock[i]++;
		}
	}

	pthread_mutex_unlock(&mutex);
	return 0;
}

// A faire : gestion appel unlock_dsm sans initialisation ou lock_dsm préalable
int unlock_dsm(){
	int val;
	int nb = wait_list[0];

	// check if end
	if (end == true){
		clean(true, sig_infos.fd);
		exit(1);
	}

	pthread_mutex_lock(&mutex);
	state = NOT_REQUESTING;
	for (int i = 1; i < nb; i++){
		my_clock++;
		val = send_rep_mutex(wait_list[i]);
		if (val < 0) return val;
		wait_list[0] = 0;
	}
	pthread_mutex_unlock(&mutex);
	return 0;
}


void finalize_dsm(){

	// check if end
	if (end == true){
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
