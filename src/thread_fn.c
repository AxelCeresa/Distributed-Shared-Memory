#include "data_dsm.h"
#include "thread_fn.h"
#include <poll.h>
#include "message_receive.h"
#include "network.h"
#include "message_send.h"


static inline uint64_t max(uint64_t a, uint64_t b){
	uint64_t m = (a > b) ? a : b;
	return m;
}


/************************************Thread Message*********************************/

// A faire : pouvoir modifier la poll_list dynamiquement afin d'ajouter de nouveaux fd
void* thread_fn_message(void* arg){
	struct pollfd poll_list[MAX_USER];
	int retval, i;

	// les trous dans fd_site (c-a-d fd_site[i] == -1 en cas de départ) ne sont pas gérés
	// Attention aux positions qui ne seraient plus les mếmes entre l'indice dans poll_list et
	// l'indice dans fd_site
	for (i = 1; i < nb_sites; i++){
        poll_list[i].fd = fd_site[i];
        poll_list[i].events = POLLIN;
	}

	while(1){ // Gerer la fin ou le deblocage
		retval = poll(poll_list, nb_sites-1, -1);
		if (retval == -1){
			perror("poll");
			goto tag_error;
		}

		i = -1;
		while(retval > 0){
			i++;
			if (poll_list[i].revents & POLLIN){
				int val;
				uint8_t message;
				uint64_t previous_clock, received_clock;

				val = full_read(fd_site[i], &message, sizeof(uint8_t));
				if (val < 0) goto tag_error;

				val = full_read(fd_site[i], &received_clock, sizeof(uint64_t));
				if (val < 0) goto tag_error;

				// Update clock
				previous_clock = my_clock;
				my_clock = max(my_clock, received_clock) + 1;
				retval--;

				switch(message){
					case REQ_CONNECTION:
						val = recv_req_connection(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_CONNECTION:
						val = recv_rep_connection(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_MUTEX:
						val = recv_req_mutex(fd_site[i], previous_clock, received_clock);
						if (val < 0) goto tag_error;
						break;
					case REP_MUTEX:
						val = recv_rep_mutex(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_PAGE:
						val = recv_req_page(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_PAGE:
						val = recv_rep_page(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case INVALIDATE:
						val = recv_invalidate(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case END:
						val = recv_end(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					default:
						goto tag_error;
				}
			}
		}
	}
	tag_error: // utilise pour detecter l'erreur en sortie de thread
		error = true;
		return NULL;
}


/***********************************Thread accept***********************************/

void* thread_fn_accept(void* arg){
	int val, fd;
	struct sockaddr_in sock;
	socklen_t size_sock = sizeof(struct sockaddr_in);
	int port = *((int *) arg);
	
	val = init_accept_socket(port);
	if (val == -1){
		error = true;
		return NULL;
	}
	my_fd = val;

	// A faire : gestion fin et erreur
	while(end == false){
		fd = accept(my_fd, (struct sockaddr*) &sock, &size_sock);
		if (fd == -1){
			error = true;
			return NULL;
		}

		pthread_mutex_lock(&mutex);
		nb_sites++;
		for (int i = 1; i < nb_sites; i++){
			if (fd_site[i] == -1){
				fd_site[i] = fd;
				sockaddr_list[i].sin_family = AF_INET;
				sockaddr_list[i].sin_port = ntohs(sock.sin_port);
				sockaddr_list[i].sin_addr.s_addr = ntohl(sock.sin_addr.s_addr);
				break;
			}
		}

		// Ici j'enverrai bien un message au nouveau site juste histoire de partager son horloge
		pthread_mutex_unlock(&mutex);
	}
	// Histoire de différencier d'un NULL en cas de gestion d'erreurs (A voir les signaux me paraissent mieux)
	return &my_fd;
}