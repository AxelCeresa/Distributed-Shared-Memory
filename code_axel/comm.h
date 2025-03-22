#ifndef COMM_H
#define COMM_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <poll.h>
#include <pthread.h>
#include <sys/queue.h>
#include <math.h>

#include "queue.h"

#define PORT 5000         // Port de communication par défaut
#define MAXUSERS 10       // Nombre d'utilisateur max connecté
#define NB_PAGE 10        // Nombre de page
#define PAGE_SIZE 4096    // Taille d'une page en octet

// Définition des état possible d'un site
typedef enum {
    REQUESTING,         // Demande la CS
    NOT_REQUESTING,     // Ne demande pas la CS
    IN_CS               // En CS
} State;


typedef struct {
    int id;         // Id du pair
    int clock;      // Horloge scalaire locale
    State state;    // Etat du pair
    Queue Fa;      // File d'attente de requete
    int At;         // Attente de permission

    int pageOwner[NB_PAGE];     // Tableau des id du processus possedant la page i
    int fds[MAXUSERS+1];        // Tableau des fd de communication
    struct sockaddr_in addr_list[MAXUSERS+1];

    int dsmSize;     // Taille de la DSM
    int memLockOffset;
    int memLockSize;
    int nbConnectedUsers;

    int quit; // Signal au pair de fermer proprement
    pthread_t connection_thread;
    pthread_t messages_thread;
} Peer;


// Définition des types de messages
typedef enum {
    REQ_CONNEXION,  // Demande des infos de connexion
    REP_CONNEXION,  // Reponse info de connexion
    NEW_PEER,       // Annonce nouveau site dans le resaux
    HELLO,          // Ouverture de connexion avec un autre site
    REQ_MUTEX,      // Demande un verrou
    REP_MUTEX,      // Reponse demande de verrou
    REQ_PAGE,       // Demande de page
    REP_PAGE,       // Reponse demande de page
    INVALIDATE,     // Invalidation de page
    QUIT,           // Signal que le pair quitte la dsm
    SELF_QUIT
} MessageType;


// NE PAS UTILISER LES STRUCT MESSAGES
typedef struct {
    int dsmSize;
    int pageOwner[NB_PAGE];
} ConnectionData;

typedef struct {
    int rw;
    int offset;
    int size;
} MutexData;

typedef struct {
    int pageNum;
    char page[PAGE_SIZE];
} PageData;

// Structure d'un message
typedef struct {
    MessageType type;
    int senderId;
    int clock;
    
    int data;
    ConnectionData cData;
    MutexData mData;
    PageData pData;
} Message;
// NE PAS UTILISER LES STRUCT MESSAGES


int init_first_peer(int size);
void *start_connection_listener();
void *start_message_listener();

void handle_message(Message *msg);

int connect_to_peer(int port, const char *ip);

// A REVOIR CAR PLUS DE STRUCT MESSAGE
int send_message(int socket_fd, Message *msg);
void send_req_connection_mutex_msg();
void send_newPeer_msg(int newPeerId);
void send_rep_connection_msg(int newPeerId);
void send_page_msg(int numPage, int senderId);
void send_rep_mutex_msg(int peerId);
void send_invalidate_msg(int numPage);
void send_quit_msg();
// A REVOIR CAR PLUS DE STRUCT MESSAGE

int receive_message(int socket_fd, Message *msg);

void quit();

#endif // COMM_H