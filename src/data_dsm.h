#ifndef __DATA_DSM_H__
#define __DATA_DSM_H__

#include <stdint.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdlib.h>
#include <pthread.h>
#include <sys/mman.h>
#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>


#define MAX_USER		10

// Mode
#define MODE_READ	   0
#define MODE_WRITE	  1

// State
#define REQUESTING		0
#define NOT_REQUESTING	1
#define IN_CS			2


struct _dsm {
	void* addr;				// Address of the beginning of the DSM
	uint64_t size;		  	// The size of it
	int nb_pages;		   	// The number of pages it takes
	void* dsm_requested[2]; // Part of the dsm requested
	uint8_t access_mode;	// Access mode (MODE_READ or MODE_WRITE)
	int id_page_begin;	  	// Id of the first page of the access
	int id_page_end;		// Id of the last page of the access
};

struct _page_infos {
	int* owner;			 	// Index in the fd_site array of the owners of the pages
	int* clock;			 	// Clock associated with the pages (incremented when access in MODE_WRITE)
};

struct _sig_infos {
	bool sigint;			// Has SIGINT been received
	bool sigusr1;		   	// Has SIGUSR1 been received
	bool sigusr2;		   	// Has SIGUSR2 been received
	int fd;				 	// If PANIC message received, fd of the sender
};


extern int SIZE_PAGE; // initialisation impossible statiquement

extern int pfd_thread[2];						   	// filedescriptors of the pipe
extern uint64_t my_clock;						   	// Scalar clock
extern struct _dsm my_dsm;		 		
extern struct _page_infos page_infos;

extern int fd_site[MAX_USER];						
extern struct sockaddr_in sockaddr_list[MAX_USER];
extern int nb_sites;
extern bool end;


// Riccard-Aggrawala
extern uint8_t state;
extern int wait_list[MAX_USER];
extern int nb_answer;

// Threads
extern pthread_mutex_t mutex;
extern pthread_cond_t condition_critical_section;
extern pthread_cond_t condition_page;
extern pthread_cond_t condition_init;
extern pthread_t thread_accept;
extern pthread_t thread_message;
extern struct _sig_infos sig_infos;


#endif