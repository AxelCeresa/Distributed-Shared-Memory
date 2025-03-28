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


#define MAX_USER		10

// Mode
#define MODE_READ       0
#define MODE_WRITE      1

// State
#define REQUESTING		0
#define NOT_REQUESTING	1
#define IN_CS			2


extern int SIZE_PAGE; // initialisation impossible statiquement

extern int my_fd;
extern uint64_t my_clock;
extern uint8_t state;
extern int* pageOwner;
extern int fd_site[MAX_USER];
extern struct sockaddr_in sockaddr_list[MAX_USER];
extern int nb_sites;
extern bool error;
extern bool end;
extern void* addr_dsm;
extern uint64_t size_dsm;
extern void* dsm_requested[2]; // part of the dsm requested
extern uint8_t access_mode_dsm;
extern int qm;

// Riccard-Aggrawala
extern int wait_list[MAX_USER];
extern int nb_answer;

extern pthread_mutex_t mutex;
extern pthread_cond_t condition;
extern pthread_t thread_accept;
extern pthread_t thread_message;


#endif