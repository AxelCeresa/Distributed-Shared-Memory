#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdbool.h>
#include "dsm_data.h"
#include "message.h"
#include "message_receive.h"
#include "message_send.h"
#include "network.h"


static inline uint64_t max(uint64_t a, uint64_t b) {
	return (a > b) ? a : b;
}


/************************************Thread Message*********************************/

static int (*msg_handler[MAX_MSG_T+1])(int fd) = {
	recv_req_connection, recv_rep_connection,
	recv_req_connection_owners, recv_rep_connection_owners, NULL,
	recv_rep_mutex, recv_req_page,
	recv_rep_page, recv_invalidate,
	recv_wait, recv_end, NULL
};

void *thread_fn_message(void *arg){
	int i, retval, check;
	struct pollfd poll_list[MAX_USER];
	int size_poll_list;

	// Just the main thread has to execute the handler of SIGSEGV
	sigset_t signal_set;
    sigemptyset(&signal_set);
	sigaddset(&signal_set, SIGSEGV);
    pthread_sigmask(SIG_BLOCK, &signal_set, NULL);

	
	pthread_mutex_lock(&threads.mutex);
	poll_list[0].fd = threads.pipe_message[0];
	poll_list[0].events = POLLIN;
	for (i = 1; i < dsm.nb_sites; i++){
		poll_list[i].fd = dsm.fd_list[i];
		poll_list[i].events = POLLIN;
	}
	size_poll_list = dsm.nb_sites;
	pthread_mutex_unlock(&threads.mutex);

	while(end == false) {

		retval = poll(poll_list, size_poll_list, -1);
		if (retval == -1){
			perror("poll");
			goto error_message;
		}

		if (poll_list[0].revents & POLLIN){
			char buf;
			if (read(poll_list[0].fd, &buf, 1) < 1){
				goto error_message;
			}
			if (buf == 'U'){
				/* Update the list of file descriptor */
				pthread_mutex_lock(&threads.mutex);
				poll_list[0].fd = threads.pipe_message[0];
				poll_list[0].events = POLLIN;
				for(i = 1; i < dsm.nb_sites; i++) {
					poll_list[i].fd = dsm.fd_list[i];
					poll_list[i].events = POLLIN;
				}
				size_poll_list = dsm.nb_sites;
				pthread_mutex_unlock(&threads.mutex);
			}
			continue;
		}

		i = 1;
		while(retval > 0) {
			if(poll_list[i].revents & POLLIN) {
				msg_t msg;
				uint64_t received_clock;

				pthread_mutex_lock(&threads.mutex);
				//printf("Mutex pris %d pour %d\n", dsm.addr_list[0].sin_port, dsm.addr_list[i].sin_port);

				check = read(dsm.fd_list[i], &msg, sizeof(msg_t));
				if (check < 0){
					pthread_mutex_unlock(&threads.mutex);
					goto error_message;
				}
				if (check == 0){
					pthread_mutex_unlock(&threads.mutex);
					retval--;
					i++;
					continue;
				}
				if(full_read(dsm.fd_list[i], &received_clock, sizeof(uint64_t)) < 0){
					pthread_mutex_unlock(&threads.mutex);
					goto error_message;
				}

				/* Clock update */
				dsm.clock = max(dsm.clock, received_clock) + 1;
				retval--;

				/* checks if the message tag is correct */
				if(msg > MAX_MSG_T){
					pthread_mutex_unlock(&threads.mutex);
					goto error_message;
				}

				switch(msg) {

					case PANIC:
						threads.received_panic = true;
						pthread_mutex_unlock(&threads.mutex);
						goto error_message;

					case REQ_MUTEX:
						check = recv_req_mutex(dsm.fd_list[i], received_clock);
						if (check < 0) {
							pthread_mutex_unlock(&threads.mutex);
							goto error_message;
						}
						break;

					default:			/* by default, calls a function dedicated to the msg tag */
						check = msg_handler[msg](dsm.fd_list[i]);
						if (check < 0) {
							pthread_mutex_unlock(&threads.mutex);
							goto error_message;
						}
				}
				pthread_mutex_unlock(&threads.mutex);
			} 
			i++;
		}
	}
	return NULL;

error_message: /* Error handler : cleanup & exit() */
	pthread_mutex_lock(&threads.mutex);
	end = true;
	
	// Wake up the main thread if necessary
	pthread_cond_signal(&threads.init_cond);
	pthread_cond_signal(&threads.connection_in_progress_cond);
	pthread_cond_signal(&dsm_mutex.access_cond);
	pthread_cond_signal(&page_infos.page_cond);
	pthread_cond_signal(&barrier.wait_cond);
	pthread_cond_signal(&barrier.finalize_cond);

	pthread_mutex_unlock(&threads.mutex);
	return NULL;
}


/***********************************Thread accept***********************************/

void* thread_fn_accept(void* arg){
	int val, fd, retval;
	struct sockaddr_in sock;
	socklen_t size_sock = sizeof(struct sockaddr_in);

	// Just the main thread has to execute the handler of SIGSEGV
	sigset_t signal_set;
    sigemptyset(&signal_set);
	sigaddset(&signal_set, SIGSEGV);
    pthread_sigmask(SIG_BLOCK, &signal_set, NULL);
	

	val = init_accept_socket(dsm.listening_port);
	if (val == -1){
		goto error_accept;
	}
	dsm.fd_list[0] = val;

	// Can take the semaphore only if the initialisation is completed
	sem_wait(&threads.connection_sem);

	// Gérer l'ajout de la sockaddr (quelle ip ?)

	struct pollfd poll_list[MAX_USER];
	poll_list[0].fd = threads.pipe_accept[0];
	poll_list[0].events = POLLIN;
	poll_list[1].fd = dsm.fd_list[0];
	poll_list[1].events = POLLIN;

	while(dsm_mutex.status != ENDED){
		retval = poll(poll_list, 2, -1);
		if (retval == -1){
			perror("poll");
			goto error_accept;
		}

		if(poll_list[0].revents & POLLIN){
			char buf;
			read(poll_list[0].fd, &buf, 1);
			if (buf == 'E'){
				continue;
			}
		}
		else{
			// We block the entrance of an other site
			sem_wait(&threads.connection_sem);

			fd = accept(dsm.fd_list[0], (struct sockaddr*) &sock, &size_sock);
			if (fd == -1){
				goto error_accept;
			}
			int flag = 1;
    		setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *) &flag, sizeof(int));

			pthread_mutex_lock(&threads.mutex);

			// Get the listening port of the new site and the instruction
			unsigned short network_port;
			char instruction;
			if (recv_initialisation(fd, &network_port, &instruction) < 0){
				pthread_mutex_unlock(&threads.mutex);
				goto error_accept;
			}

			//printf("%d accept %d\n", dsm.addr_list[0].sin_port, network_port);

			dsm.fd_list[dsm.nb_sites] = fd;
			dsm.addr_list[dsm.nb_sites].sin_family = AF_INET;
			dsm.addr_list[dsm.nb_sites].sin_port = network_port;
			dsm.addr_list[dsm.nb_sites].sin_addr.s_addr = ntohl(sock.sin_addr.s_addr);
			dsm.nb_sites++;

			// Update of the thread message
			char buf = 'U';
			if (write(threads.pipe_message[1], &buf, 1) < 1){
				pthread_mutex_unlock(&threads.mutex);
				goto error_accept;
			}


			int check = 0;
			if (dsm_mutex.status == WAITING){
				check = send_wait(fd);
			}
			else if (dsm_mutex.status == ENDED){
				check = send_end(fd);
			}
			if (check < 0){
				pthread_mutex_unlock(&threads.mutex);
				goto error_accept;
			}

			// If the site is already connected -> unblock the semaphore
			if (instruction == 'E'){
				for (int i = 0; i < page_infos.nb_pages; i++){
					if (page_infos.owners[i] == 0){
						check = send_invalidate(fd, i);
						if (check < 0){
							pthread_mutex_unlock(&threads.mutex);
							goto error_accept;
						}
					}
				}

				sem_post(&threads.connection_sem);
			}
			else{
				threads.connection_in_progress = true;
			}

			if (dsm_mutex.status == REQUESTING){
				check = send_req_mutex(fd);
				if (check < 0){
					pthread_mutex_unlock(&threads.mutex);
					goto error_accept;
				}
				dsm_mutex.nb_answer++;
			}

			pthread_mutex_unlock(&threads.mutex);
		}
	}
	
	return NULL;


error_accept: /* Error handler : cleanup & exit() */
	pthread_mutex_lock(&threads.mutex);
	end = true;

	// Wake up the main thread if necessary
	pthread_cond_signal(&threads.init_cond);
	pthread_cond_signal(&threads.connection_in_progress_cond);
	pthread_cond_signal(&dsm_mutex.access_cond);
	pthread_cond_signal(&page_infos.page_cond);
	pthread_cond_signal(&barrier.wait_cond);
	pthread_cond_signal(&barrier.finalize_cond);
	

	pthread_mutex_unlock(&threads.mutex);
	return NULL;
}
