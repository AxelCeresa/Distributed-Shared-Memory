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

static int accept_new_site(){
	int fd, check;
	struct sockaddr_in sock;
	socklen_t size_sock = sizeof(struct sockaddr_in);


	fd = accept(dsm.fd_list[0], (struct sockaddr*) &sock, &size_sock);
	if (fd == -1){
		return -1;
	}
	int flag = 1;
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *) &flag, sizeof(int));

	// Get the listening port of the new site and the instruction
	unsigned short network_port;
	char instruction;
	if (recv_initialisation(fd, &network_port, &instruction) < 0){
		return -1;
	}

	dsm.fd_list[dsm.nb_sites] = fd;
	dsm.addr_list[dsm.nb_sites].sin_family = AF_INET;
	dsm.addr_list[dsm.nb_sites].sin_port = network_port;
	dsm.addr_list[dsm.nb_sites].sin_addr.s_addr = ntohl(sock.sin_addr.s_addr);
	dsm.nb_sites++;


	/*	If the site is new -> send rep_connection */
	if (instruction == 'N'){
		check = send_rep_connection(fd);
		if (check < 0) return check;
	}

	// Send the pages this site owns
	for (int i = 0; i < page_infos.nb_pages; i++){
		if (page_infos.owners[i] == 0){
			check = send_invalidate(fd, i);
			if (check < 0) return check;
		}
	}

	// check the status and act in consequence
	if (dsm_mutex.status == REQUESTING){
		check = send_req_mutex(fd);
		if (check < 0) return check;
		dsm_mutex.nb_answer++;
	}
	else if (dsm_mutex.status == WAITING){
		check = send_wait(fd);
		if (check < 0) return check;
	}
	else if (dsm_mutex.status == ENDED){
		check = send_end(fd);
		if (check < 0) return check;
	}

	return 0;
}



/************************************Thread Message*********************************/

static int (*msg_handler[MAX_MSG_T+1])(int fd) = {
	NULL,recv_rep_mutex, 
	recv_req_page,recv_rep_page, 
	recv_invalidate,
	recv_wait, recv_end, NULL
};

void *thread_fn_message(void *arg){
	int i, retval, check;
	struct pollfd poll_list[MAX_USER+1];
	int size_poll_list;

	// Just the main thread has to execute the handler of SIGSEGV
	sigset_t signal_set;
    sigemptyset(&signal_set);
	sigaddset(&signal_set, SIGSEGV);
    pthread_sigmask(SIG_BLOCK, &signal_set, NULL);

	
	/* Creation of the poll list */
	pthread_mutex_lock(&threads.mutex);
	poll_list[0].fd = threads.pipe_message[0];
	poll_list[0].events = POLLIN;
	poll_list[1].fd = dsm.fd_list[0];
	poll_list[1].events = POLLIN;
	for (i = 1; i < dsm.nb_sites; i++){
		poll_list[i+1].fd = dsm.fd_list[i];
		poll_list[i+1].events = POLLIN;
	}
	size_poll_list = dsm.nb_sites+1;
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
			if (buf == 'E'){
				/* End the message thread */
				return NULL;
			}
		}

		if (poll_list[1].revents & POLLIN){
			/* Connection request received from a site */
			pthread_mutex_lock(&threads.mutex);
			check = accept_new_site();
			if (check < 0){
				pthread_mutex_unlock(&threads.mutex);
				goto error_message;
			}

			/* Update the poll list */
			for (i = 1; i < dsm.nb_sites; i++){
				poll_list[i+1].fd = dsm.fd_list[i];
				poll_list[i+1].events = POLLIN;
			}
			size_poll_list = dsm.nb_sites+1;
			pthread_mutex_unlock(&threads.mutex);
			continue;
		}

		i = 2;
		while(retval > 0) {
			/* At least one message has been received */
			if(poll_list[i].revents & POLLIN) {
				msg_t msg;
				uint64_t received_clock;

				pthread_mutex_lock(&threads.mutex);

				// Recuperation of the message's type
				check = read(dsm.fd_list[i-1], &msg, sizeof(msg_t));
				if (check < 0){
					pthread_mutex_unlock(&threads.mutex);
					goto error_message;
				}

				// A site has closed the socket, just continue
				if (check == 0){
					pthread_mutex_unlock(&threads.mutex);
					retval--;
					i++;
					continue;
				}

				/* Recuperation of the message's clock */
				if(full_read(dsm.fd_list[i-1], &received_clock, sizeof(uint64_t)) < 0){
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
						pthread_mutex_unlock(&threads.mutex);
						goto error_message;

					case REQ_MUTEX:
						check = recv_req_mutex(dsm.fd_list[i-1], received_clock);
						if (check < 0) {
							pthread_mutex_unlock(&threads.mutex);
							goto error_message;
						}
						break;

					default:	/* by default, calls a function dedicated to the msg tag */
						check = msg_handler[(int) msg](dsm.fd_list[i-1]);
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
	pthread_cond_signal(&dsm_mutex.access_cond);
	pthread_cond_signal(&page_infos.page_cond);
	pthread_cond_signal(&barrier.wait_cond);
	pthread_cond_signal(&barrier.finalize_cond);

	pthread_mutex_unlock(&threads.mutex);
	return NULL;
}

