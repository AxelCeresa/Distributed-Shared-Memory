#ifndef __DSM_DATA_H__
#define __DSM_DATA_H__


#include <arpa/inet.h>
#include <bits/pthreadtypes.h>
#include <pthread.h>
#include <semaphore.h>


#define MAX_USER		10

/* Access Modes */
#define MODE_READ       0
#define MODE_WRITE      1

/* Ricart-Agrawala status */
#define NOT_REQUESTING	0
#define REQUESTING		1
#define IN_CS			2
#define WAITING         3
#define ENDED             4


/* Informations related to the DSM management */
extern struct _dsm {
	void *addr;				        /* Address pointing to the beginning of the DSM */
	uint64_t size;		  	        /* Size of the DSM (in bytes) */
    unsigned int nb_sites;          /* Number of users currently connected to the DSM */

    /* Informations related to the peers : { file descriptor, IP, PORT }
     * For i > 0, fd_list[i] is the file descriptor linked to the addr_list[i] 
     * internet address */
    int fd_list[MAX_USER];
    struct sockaddr_in addr_list[MAX_USER];
    unsigned short listening_port;

    uint64_t clock;      /* Local Lamport clock*/
} dsm;


/* Informations related to the pages management
 * each array is 'page_infos.nb_pages' long */
extern struct _page_infos {
    int PAGE_SIZE;              /* Constant initialized during runtime */
	int nb_pages;		   	    /* Total number of memory pages concerned by the DSM */
    int *owners;                /* Gives the index of the owner's file descriptor for each page */
	int *clock;			 	    /* Clock holding last write-access date to each page */
    pthread_cond_t page_cond;   /* Wait the sending of a foreign page */
    int requested_page;         /* page that is requested by the handler of SIGSEGV */
} page_infos;


/* Informations related to the mutual exclusion management
 * based on the Ricart-Agrawala algorithm */
extern struct _mutex {
    char status;                        /* Current status of the site */
	char access_mode;                   /* Access mode : MODE_READ or MODE_WRITE */
	uint64_t dsm_requested[2];          /* Bounds of the requested memory area */
    uint64_t request_clock;             /* Snapshot of the clock at request time */

    int size_wait_list;                 /* Number of lock-request delayed */
    int wait_list[MAX_USER];            /* List of delayed access requests (by index) */
    int nb_answer;                      /* Number of ACK needed to access the critical section */

    /* Shortcut to compute pages intersection */
	unsigned int id_page_begin;         /* Index of the first page of the critical section */
	unsigned int id_page_end;           /* Index of the last page of the critical section */

    pthread_cond_t access_cond;         /* Wakeup use-thread when allowing access in CS */
} dsm_mutex;


/* Threads & Execution management */
extern struct _threads {
    pthread_t accept;           /* Thread dedicated to the reception of new peers */
    pthread_t message;          /* Thread dedicated to the reception of messages */
    pthread_mutex_t mutex;      /* Multi-thread lock for global variables */
    pthread_cond_t init_cond;   /* --- */
    int pipe_message[2];        /* Pipe file descriptor */
    int pipe_accept[2];
    sem_t connection_sem;       /* Semaphore blocking the accept thread while initialisation is not completed*/
    bool received_panic;
    bool connection_in_progress;
    pthread_cond_t connection_in_progress_cond;
} threads;


/* Barriers of the wait_dsm and finalize management */
extern struct _barrier {
    unsigned int max_waiting;
    unsigned int nb_waiting;
    unsigned int nb_finalized;
    pthread_cond_t wait_cond;
    pthread_cond_t finalize_cond;
} barrier;


extern bool end;    /* --- */


#endif
