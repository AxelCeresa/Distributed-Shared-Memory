#include <poll.h>
#include <signal.h>
#include <unistd.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include "dsm_data.h"
#include "message.h"
#include "message_receive.h"
#include "message_send.h"
#include "network.h"


static inline uint64_t max(uint64_t a, uint64_t b) {
	return (a > b) ? a : b;
}


/* Initialize a new site : send him owner's informations */
static int accept_new_site() {
	int fd, check;
	struct sockaddr_in sock;
	socklen_t size_sock = sizeof(struct sockaddr_in);


	fd = accept(dsm.fd_list[0], (struct sockaddr*) &sock, &size_sock);
	if (fd == -1)
		return -1;

	/* Nagle effect prevention */
	int flag = 1;
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *) &flag, sizeof(int));

	// Get the listening port of the new site and the instruction
	unsigned short network_port;
	char instruction;
	if (recv_initialisation(fd, &network_port, &instruction) < 0)
		return -1;

	dsm.fd_list[dsm.nb_sites] = fd;
	dsm.addr_list[dsm.nb_sites].sin_family = AF_INET;
	dsm.addr_list[dsm.nb_sites].sin_port = network_port;
	dsm.addr_list[dsm.nb_sites].sin_addr.s_addr = ntohl(sock.sin_addr.s_addr);

	dsm.nb_sites++;

	/*	If the site is new -> send rep_connection */
	if (instruction == 'N') {
		check = send_rep_connection(fd);
		if (check < 0) return check;
	}

	/* Update the owners info of the connecting site
	 * with our pages */
	for (int i = 0; i < page_infos.nb_pages; i++) {
		if (page_infos.owners[i] == 0) {
			check = send_invalidate(fd, i);
			if (check < 0) return check;
		}
	}


	switch(dsm_mutex.status) {
		/* If requesting a lock, forward the 
		 * request to the new site */
		case REQUESTING:
			check = send_req_mutex(fd);
			if (check < 0) return check;
			dsm_mutex.nb_answer++;
			break;

		/* Inform the site of our status
		 * concerning the barrier */
		case WAITING:
			check = send_wait(fd);
			if (check < 0) return check;
			break;
		
		/* Inform the site of our status
		 * concerning the termination */
		case ENDED:
			check = send_end(fd);
			if (check < 0) return check;
	}

	return 0;
}


/******************************** Thread Message ******************************/


/* Function pointers array handling messages */
static int (*msg_handler[MAX_MSG_T+1])(int fd) = {
	NULL,recv_rep_mutex, 
	recv_req_page,recv_rep_page, 
	recv_invalidate,
	recv_wait, recv_end, NULL
};


/* Routine called by the thread initialized by the software */
void *thread_fn_message(void *arg) {
	int i, retval, check;
	struct pollfd poll_list[MAX_USER+1];
	int size_poll_list;

	/* Mask SIGSEGV : let the user-thread handling the signal */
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
	for (i = 1; i < dsm.nb_sites; i++) {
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

		/* Event on the multi-thread pipe allow the clean
		 * termination of this thread */
		if (poll_list[0].revents & POLLIN) {
			char buf;
			if (read(poll_list[0].fd, &buf, 1) < 1)
				goto error_message;

			if (buf == 'E')
				/* End the message thread */
				return NULL;
		}

		/* Event on the listening file descriptor 
		 * grant connection request */
		if (poll_list[1].revents & POLLIN) {
			pthread_mutex_lock(&threads.mutex);

			check = accept_new_site();

			if (check < 0) {
				pthread_mutex_unlock(&threads.mutex);
				goto error_message;
			}

			/* Update the poll list with the new member */
			poll_list[dsm.nb_sites].fd = dsm.fd_list[dsm.nb_sites-1];
			poll_list[dsm.nb_sites].events = POLLIN;
			size_poll_list++;

			pthread_mutex_unlock(&threads.mutex);
			continue;
		}

		/* From index 2 , the poll_list stores file descriptors
		 * belonging to the other sites : peer-to-peer message handling */
		i = 2;
		while(retval > 0) {
			/* At least one message has been received */
			if(poll_list[i].revents & POLLIN) {
				msg_t msg;
				uint64_t received_clock;

				pthread_mutex_lock(&threads.mutex);

				/* Get the message's tag/type */
				check = read(dsm.fd_list[i-1], &msg, sizeof(msg_t));
				if (check < 0) {
					pthread_mutex_unlock(&threads.mutex);
					goto error_message;
				}

				/* If the socket has been closed, just continue */
				if (check == 0) {
					pthread_mutex_unlock(&threads.mutex);
					retval--;
					i++;
					continue;
				}

				/* Get the message's clock */
				if(full_read(dsm.fd_list[i-1], &received_clock, sizeof(uint64_t)) < 0) {
					pthread_mutex_unlock(&threads.mutex);
					goto error_message;
				}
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

					/* by default, calls a function handling the
					 * message depending on the message's tag */
					default:	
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
