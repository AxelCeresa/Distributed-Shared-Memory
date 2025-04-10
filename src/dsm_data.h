#ifndef __DSM_DATA_H__
#define __DSM_DATA_H__


#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/mman.h>
#include <stdio.h>


#define MAX_USER		10

/* Access Modes */
#define MODE_READ       0
#define MODE_WRITE      1

/* Ricart-Agrawala status */
#define REQUESTING		0
#define NOT_REQUESTING	1
#define IN_CS			2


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
    int pipe_message[2];                /* Pipe file descriptor */
    int pipe_accept[2];
    sem_t connection_sem;   /* Semaphore blocking the accept thread while initialisation is not completed*/
} threads;


/* Flags related to the signal transmission */
extern struct _sig_infos {
	bool sigint;			/* SIGINT received */
	bool sigusr1;		   	/* SIGUSR1 received */
	bool sigusr2;		   	/* SIGUSR2 received */
	int fd;				 	/* PANIC message received (stores the sender's file descriptor */
} sig_infos;


extern bool end;    /* --- */


#endif
