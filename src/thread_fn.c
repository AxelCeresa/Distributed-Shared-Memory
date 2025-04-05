#include "data_dsm.h"
#include "thread_fn.h"
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include "message_receive.h"
#include "network.h"
#include "message.h"
#include "message_send.h"
#include <errno.h>
#include <unistd.h>


static inline uint64_t max(uint64_t a, uint64_t b){
	return (a > b) ? a : b;
}

/*********************************Signals' handler**********************************/

static int retval;

static void handler_sig(int sig){
	end = true;
	retval = 0;
	if (sig_infos.sigusr1 == false){
		kill(getpid(), SIGUSR1);
		sig_infos.sigusr1 = true;
	}
	if (sig_infos.sigusr2 == false){
		kill(getpid(), SIGUSR2);
		sig_infos.sigusr2 = true;
	}
}


/************************************Thread Message*********************************/

void* thread_fn_message(void* arg){
	struct pollfd poll_list[MAX_USER];
	int i;

	// Implementation of the SIGUSR1's handler
	struct sigaction sa = {0};
    sa.sa_handler = handler_sig;
	if (sigaction(SIGUSR1, &sa, NULL) == -1){
		perror("sigaction");
		goto error_message;
	}

    // Unmask SIGUSR1 in the message thread
	sigset_t signal_set;
	sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGUSR1);

    pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL);

	// les trous dans fd_site (c-a-d fd_site[i] == -1 en cas de départ) ne sont pas gérés
	// Attention aux positions qui ne seraient plus les mếmes entre l'indice dans poll_list et
	// l'indice dans fd_site
	
	poll_list[0].fd = pfd_thread[0];
	poll_list[0].events = POLLIN;
	for (i = 1; i < nb_sites; i++){
		poll_list[i].fd = fd_site[i];
		poll_list[i].events = POLLIN;
	}

	while (end == false){

		retval = poll(poll_list, nb_sites, -1);
		if (retval == -1){
			perror("poll");
			goto error_message;
		}

		i = -1;
		// laisse-t-on terminer la boucle si THREAD_POLL recu et retval > 1 ?
		while(retval > 0){
			i++;
			if (poll_list[i].revents & POLLIN){
				int val;
				uint8_t message;
				uint64_t previous_clock, received_clock;

				val = full_read(fd_site[i], &message, sizeof(uint8_t));
				if (val < 0) goto error_message;

				val = full_read(fd_site[i], &received_clock, sizeof(uint64_t));
				if (val < 0) goto error_message;

				// Update clock
				previous_clock = my_clock;
				my_clock = max(my_clock, received_clock) + 1;
				retval--;

				switch(message){
					case REQ_CONNECTION:
						val = recv_req_connection(fd_site[i]);
						if (val < 0) goto error_message;
						break;
					case REP_CONNECTION:
						val = recv_rep_connection(fd_site[i]);
						if (val < 0) goto error_message;
						break;
					case REQ_MUTEX:
						val = recv_req_mutex(fd_site[i], previous_clock, received_clock);
						if (val < 0) goto error_message;
						break;
					case REP_MUTEX:
						val = recv_rep_mutex(fd_site[i]);
						if (val < 0) goto error_message;
						break;
					case REQ_PAGE:
						val = recv_req_page(fd_site[i]);
						if (val < 0) goto error_message;
						break;
					case REP_PAGE:
						val = recv_rep_page(fd_site[i]);
						if (val < 0) goto error_message;
						break;
					case INVALIDATE:
						val = recv_invalidate(fd_site[i]);
						if (val < 0) goto error_message;
						break;
					case END:
						val = recv_end(fd_site[i]);
						if (val < 0) goto error_message;
						break;
					case THREAD_POLL:
						pthread_mutex_lock(&mutex);
						my_clock--; // Pour contrebalancer l'incrémentation
						// Update the poll_list
						poll_list[0].fd = pfd_thread[0];
						poll_list[0].events = POLLIN;
						for (i = 1; i < nb_sites; i++){
							poll_list[i].fd = fd_site[i];
							poll_list[i].events = POLLIN;
						}
						pthread_mutex_unlock(&mutex);
						break;
					case PANIC:
						pthread_mutex_lock(&mutex);
						sig_infos.fd = fd_site[i];
						pthread_mutex_unlock(&mutex);
						goto error_message;
					default:
						goto error_message;
				}
			}
		}
	}
	return NULL;

	// if an error has occurred
	error_message:
		pthread_mutex_lock(&mutex);
		sig_infos.sigusr1 = true;
		if (sig_infos.sigusr2 == false){
			kill(getpid(), SIGUSR2);
		}
		pthread_mutex_unlock(&mutex);
		return NULL;
}


/***********************************Thread accept***********************************/

void* thread_fn_accept(void* arg){
	int val, fd;
	struct sockaddr_in sock;
	socklen_t size_sock = sizeof(struct sockaddr_in);
	int port = *((int *) arg);

	// Implementation of the SIGUSR2's handler
	struct sigaction sa = {0};
    sa.sa_handler = handler_sig;
	if (sigaction(SIGUSR2, &sa, NULL) == -1){
		perror("sigaction");
		goto error_accept;
	}

    // Unmask SIGUSR1 in the accept thread
	sigset_t signal_set;
	sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGUSR2);
    pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL);
	
	val = init_accept_socket(port);
	if (val == -1){
		goto error_accept;
	}
	fd_site[0] = val;

	// Gérer l'ajout de la sockaddr (quelle ip ?)


	while(end == false){
		fd = accept(fd_site[0], (struct sockaddr*) &sock, &size_sock);
		if (fd == -1){
			if (errno == EINVAL) return NULL; // Signal received
			goto error_accept;
		}

		pthread_mutex_lock(&mutex);
		fd_site[nb_sites] = fd;
		sockaddr_list[nb_sites].sin_family = AF_INET;
		sockaddr_list[nb_sites].sin_port = ntohs(sock.sin_port);
		sockaddr_list[nb_sites].sin_addr.s_addr = ntohl(sock.sin_addr.s_addr);
		nb_sites++;

		// Arret du thread poll
		val = send_thread_poll(pfd_thread[1]);
		if (val < 0){
			goto error_accept;
		}

		// Ici j'enverrai bien un message au nouveau site juste histoire de partager son horloge
		pthread_mutex_unlock(&mutex);
	}
	
	return NULL;

	// If an error has occurred
	error_accept:
		pthread_mutex_lock(&mutex);
		sig_infos.sigusr2 = true;
		if (sig_infos.sigusr1 == false){
			kill(getpid(), SIGUSR1);
		}
		pthread_mutex_unlock(&mutex);
		return NULL;
}