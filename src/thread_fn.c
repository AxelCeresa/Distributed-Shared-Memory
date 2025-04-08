#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include "dsm_data.h"
#include "message.h"
#include "message_send.h"
#include "message_receive.h"
#include "network.h"


static inline uint64_t max(uint64_t a, uint64_t b) {
	return (a > b) ? a : b;
}

/*********************************Signals' handler**********************************/

static int retval;

static void handler_sig(int sig) {
	end = true;
	retval = 0;

	if(sig_infos.sigusr1 == false) {
		kill(getpid(), SIGUSR1);
		sig_infos.sigusr1 = true;
	}
	if(sig_infos.sigusr2 == false) {
		kill(getpid(), SIGUSR2);
		sig_infos.sigusr2 = true;
	}
}

/* message thread */
static int set_handler_sigusr1() {
	struct sigaction sa = {0};
    sa.sa_handler = handler_sig;
	if(sigaction(SIGUSR1, &sa, NULL) == -1){
		perror("sigaction");
		return -1;
	}

	sigset_t signal_set;
	sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGUSR1);

    pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL);
	return 0;
}

/* accept thread */
static int set_handler_sigusr2() {
	struct sigaction sa = {0};
    sa.sa_handler = handler_sig;
	if (sigaction(SIGUSR2, &sa, NULL) == -1){
		perror("sigaction");
		return -1;
	}

	sigset_t signal_set;
	sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGUSR2);
    pthread_sigmask(SIG_UNBLOCK, &signal_set, NULL);
	return 0;
}

/************************************Thread Message*********************************/

static int (*msg_handler[MAX_MSG_T])(int fd) = {
	recv_req_connection, recv_rep_connection,
	recv_req_mutex, recv_rep_mutex,
	recv_req_page, recv_rep_page,
	recv_invalidate,
	recv_end, NULL, NULL
};

void *thread_fn_message(void *arg){
	int i;
	struct pollfd poll_list[MAX_USER];

	if(set_handler_sigusr1() < 0)
		goto message;

	// les trous dans fd_site (c-a-d fd_site[i] == -1 en cas de départ) ne sont pas encore gérés
	/* -> Il faudrait mettre un -1 à la place, le poll ignore tranquillement, et a chaque ajout de nouvelle personne
		  on fait un parcours pour la premiere case a -1 dans le tableau, ou alors une nouvelle case */
	// Attention aux positions qui ne seraient plus les mếmes entre l'indice dans poll_list et
	// l'indice dans fd_site
	/* -> A mettre sur papier pour etudier la diff (pourquoi pas les meme indices ?) */
	
	poll_list[0].fd = pfd_thread[0];
	poll_list[0].events = POLLIN;
	for (i = 1; i < nb_sites; i++){
		poll_list[i].fd = fd_site[i];
		poll_list[i].events = POLLIN;
	}

	while(end == false) {

		retval = poll(poll_list, nb_sites, -1);
		if (retval == -1){
			perror("poll");
			goto error_message;
		}

		i = 0;
		// laisse-t-on terminer la boucle si THREAD_POLL recu et retval > 1 ?
		/* je pense qu'on continue oui */

		while(retval > 0) {
			if(poll_list[i].revents & POLLIN) {
				msg_t msg;
				uint64_t previous_clock, received_clock;

				if(full_read(fd_site[i], &message, sizeof(msg_t)) < 0 ||
				   full_read(fd_site[i], &received_clock, sizeof(uint64_t)) < 0)
					goto error_message;

				/* Clock update */
				previous_clock = dsm.clock;
				dsm.clock = max(my_clock, received_clock) + 1;
				retval--;

				/* checks if the message tag is correct */
				if(msg > MAX_MSG_T)
					goto error_message;

				switch(msg) {

					case THREAD_POLL:	/* */
						pthread_mutex_lock(&mutex);
						my_clock--; // Pour contrebalancer l'incrémentation ????
						pthread_mutex_unlock(&mutex);

						/* Update the list of file descriptor */
						poll_list[0].fd = pfd_thread[0];
						poll_list[0].events = POLLIN;
						for(i = 1; i < nb_sites; i++) {
							poll_list[i].fd = fd_site[i];
							poll_list[i].events = POLLIN;
						}
						break;

					case PANIC:			/* */
						pthread_mutex_lock(&mutex);
						sig_infos.fd = fd_site[i];
						pthread_mutex_unlock(&mutex);
						goto error_message;

					case REQ_MUTEX:		/* */
						if(recv_req_mutex(fd_site[i], previous_clock, received_clock) < 0)
							goto error_message;
						break;

					default:			/* by default, calls a function dedicated to the msg tag */
						if(msg_handler[msg](fd_site[i]) < 0)
							goto error_message;
				}
			} 
			i++;
		}
	}
	return NULL;

error_message: /* Error handler : cleanup & exit() */
	pthread_mutex_lock(&mutex);
	sig_infos.sigusr1 = true;
	if(sig_infos.sigusr2 == false)
		kill(getpid(), SIGUSR2);

	pthread_mutex_unlock(&mutex);
	return NULL;
}


/***********************************Thread accept***********************************/

/* renvoyer une demande de mutex si on est resquesting (entourer d'un threads.mutex aussi)*/
void* thread_fn_accept(void* arg){
	int val, fd;
	struct sockaddr_in sock;
	socklen_t size_sock = sizeof(struct sockaddr_in);
	int port = *((int *) arg);

	if(set_handler_sigusr2() < 0)
		goto error_accept;
	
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


error_accept: /* Error handler : cleanup & exit() */
	pthread_mutex_lock(&mutex);
	sig_infos.sigusr2 = true;
	if(sig_infos.sigusr1 == false)
		kill(getpid(), SIGUSR1);
	
	pthread_mutex_unlock(&mutex);
	return NULL;
}
