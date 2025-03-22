#include "comm.h"

pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t nbRep = PTHREAD_COND_INITIALIZER;

static Peer peer; // variable global accessible par tout les thread

int init_first_peer(int size) {
    pthread_mutex_lock(&mutex);
    peer.id = 1;
    peer.clock = 0;
    peer.state = NOT_REQUESTING;
    Queue fa; initQueue(&fa);
    peer.Fa = fa;
    peer.At = 0;

    for(int i=0; i<NB_PAGE; i++){
        peer.pageOwner[i] = 1;
    }

    for(int i=0; i<MAXUSERS+1; i++){
        peer.fds[i] = -1;
    }

    peer.dsmSize = size;
    peer.nbConnectedUsers = 1;
    peer.quit = 0;

    int sockets[2];

    // Créer une paire de sockets pour communication entre thread
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == -1) {
        perror("socketpair");
        exit(EXIT_FAILURE);
    }
    // Un seul descripteur est nécessaire
    close(sockets[1]);
    peer.fds[0] = sockets[0];
    pthread_mutex_unlock(&mutex);

    // Crée un thread pour démarrer le serveur d'écoute de connection
    pthread_t connection_thread;
    if (pthread_create(&connection_thread, NULL, start_connection_listener, NULL) < 0) {
        perror("Could not create connection thread");
        return 1;
    }

    // Crée un thread pour démarrer le serveur d'écoute de messages
    pthread_t messages_thread;
    if (pthread_create(&messages_thread, NULL, start_message_listener, NULL) < 0) {
        perror("Could not create message thread");
        return 1;
    }

    peer.connection_thread = connection_thread;
    peer.messages_thread = messages_thread;

    return 0;
}

// Fonction pour démarrer le serveur dans un thread séparé
void* start_connection_listener() {
    int server_fd, new_socket;
    struct sockaddr_in address;
    int addrlen = sizeof(address);
    Message msg;
    int newPeerId = -1;
    char *c = "1";

    
    // Créer le socket
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == -1) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    // Lier le socket
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    // Écouter les connexions entrantes
    if (listen(server_fd, MAXUSERS) < 0) {
        perror("listen");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    printf("Server listening on port %d\n", PORT);

    // Accepter les connexions entrantes
    while (!peer.quit && (new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) >= 0) {
        if (receive_message(new_socket, &msg) == -1) { break; }

        switch (msg.type) {
            case REQ_CONNEXION:
                if (peer.nbConnectedUsers == MAXUSERS){
                    // Plus de place dans la DSM
                    // Envoie un msg de rejet
                    break;
                }

                // Envoi REQ_MUTEX à tous les pairs
                send_req_connection_mutex_msg();

                // Attend les REP_MUTEX de tous les pairs
                pthread_mutex_lock(&mutex);
                while (peer.At != 0) {
                    pthread_cond_wait(&nbRep, &mutex);
                }
                pthread_mutex_unlock(&mutex);

                // Attribut un id au nouveau pair
                
                for (int i=1; i<MAXUSERS+1; i++){
                    if(peer.fds[i] == -1) {
                        newPeerId = i;
                        break;
                    }
                }

                peer.fds[newPeerId] = new_socket;

                // Previens le thread d'écoute de message d'actualiser le poll
                if (send(peer.fds[0], c, sizeof(int), 0) == -1) {
                    perror("Erreur lors de l'envoi du message");
                    exit(EXIT_FAILURE);
                }

                // Envoi NEW_PEER à tous les pairs
                send_newPeer_msg(newPeerId);
                
                // Envoi REP_CONNECTION au nouveau pair
                send_rep_connection_msg(newPeerId);
                break;
            case HELLO:
                // Met le fd dans la liste des fds
                int newPeerId = msg.data;
                pthread_mutex_lock(&mutex);
                peer.fds[newPeerId] = new_socket;
                peer.nbConnectedUsers += 1;
                pthread_mutex_unlock(&mutex);


                // Previens le thread d'écoute de message d'actualiser le poll
                if (send(peer.fds[0], c, sizeof(int), 0) == -1) {
                    perror("Erreur lors de l'envoi du message");
                    exit(EXIT_FAILURE);
                }
                break;
            case SELF_QUIT:
                break;
            default:
                perror("Message connection unkown.");
                break;
        }
    }

    // Fermer le socket serveur
    close(server_fd);
    printf("Fin thread connexion");
    return NULL;
}

void* start_message_listener() {
    struct pollfd pfds[MAXUSERS];
    int nfds = 0;
    Message msg;
    
    // Initialiser les structures pollfd
    for (int i = 0; i < MAXUSERS; i++) {
        if (peer.fds[i] > 0 && i != peer.id){
            pfds[i].fd = peer.fds[i];
            pfds[i].events = POLLIN; // Surveiller les événements en lecture
            nfds++;
        } 
    }

    while (!peer.quit) {
        int ret = poll(pfds, nfds, -1); // Attendre indéfiniment

        if (ret == -1) {
            perror("poll");
            break;
        }

        // Si message de l'autre thread
        if (pfds[0].revents & POLLIN) {
            // Maj des fds du poll
            for (int i = 0; i < MAXUSERS; i++) {
                if (pfds[i].fd != peer.fds[i] && peer.fds[i] > 0 && i != peer.id){
                    pfds[i].fd = peer.fds[i];
                    pfds[i].events = POLLIN; // Surveiller les événements en lecture
                    nfds++;
                } 
            }
        }

        // Vérifier quels descripteurs de fichiers ont des données à lire
        for (int i = 0; i < nfds; i++) {
            if (pfds[i].revents & POLLIN) {
                if (receive_message(pfds[i].fd, &msg) > 0){
                    handle_message(&msg);
                }
            }
        }
    }

    // Connect sur l'aure thread pour le débloquer

    for (int i=0; i<MAXUSERS; i++){
        if (peer.fds[i] > 0){
            close(peer.fds[i]);
        } 
    }

    freeQueue(&peer.Fa);
    printf("Fin thread message\n");
    return NULL;
}

void handle_message(Message *msg) {
    peer.clock = fmax(peer.clock, msg->clock) + 1;
    switch (msg->type) {
        case REQ_MUTEX:
            /* code */
            break;
        case REQ_PAGE:
            // Envoi la page demandée
            send_page_msg(msg->data, msg->senderId);
            break;

        case REP_PAGE:
            // Reçois une page
            break;
        case NEW_PEER:
            // Reserve cet id pur le nouveau pair
            peer.fds[msg->data] = -2;
            break;
        case INVALIDATE:
            // Maj de du propriétaire de la page le plus recent
            peer.pageOwner[msg->data] = msg->senderId;
            break;
        case QUIT:
            peer.fds[msg->senderId] = -1;
            peer.nbConnectedUsers -= 1;
            break;
        default:
            perror("Message unknown.");
            break;
        }
}


// Envoie un message à un pair via son socket
int send_message(int socket_fd, Message *msg) {
    if (send(socket_fd, msg, sizeof(Message), 0) == -1) {
        perror("Erreur lors de l'envoi du message");
        return -1;
    }
    return 0;
}

void send_req_connection_mutex_msg() {
    pthread_mutex_lock(&mutex);
    peer.clock += 1;
    peer.At = peer.nbConnectedUsers-1;

    Message msg;
    msg.type = REQ_MUTEX;   
    msg.senderId = peer.id;
    msg.clock = peer.clock;

    // Initialiser les champs non utilisés
    msg.data = -1;

    // Initialiser mData
    msg.mData.rw = -1;
    msg.mData.offset = peer.dsmSize;
    msg.mData.size = -1;

    // Initialiser cData à des valeurs par défaut
    msg.cData.dsmSize = -1; 
    memset(msg.cData.pageOwner, -1, sizeof(msg.cData.pageOwner)); // Initialiser avec -1

    // Initialiser pData à des valeurs par défaut
    msg.pData.pageNum = -1;
    memset(msg.pData.page, 0, sizeof(msg.pData.page)); // Remplir avec des zéros

    for (int i=0; i<MAXUSERS; i++){
        if (peer.fds[i] > 0 && i != peer.id){
            send_message(peer.fds[i], &msg);
        }
    }
    pthread_mutex_unlock(&mutex);
}

void send_newPeer_msg(int newPeerId) {
    pthread_mutex_lock(&mutex);
    peer.clock += 1;

    Message msg;
    msg.type = NEW_PEER;   
    msg.senderId = peer.id;
    msg.clock = peer.clock;

    // Id du nouveau pair
    msg.data = newPeerId;

    // Initialiser mData à des valeurs par défaut
    msg.mData.rw = -1;
    msg.mData.offset = -1;
    msg.mData.size = -1;

    // Initialiser cData à des valeurs par défaut
    msg.cData.dsmSize = -1; 
    memset(msg.cData.pageOwner, -1, sizeof(msg.cData.pageOwner)); // Initialiser avec -1

    // Initialiser pData à des valeurs par défaut
    msg.pData.pageNum = -1;
    memset(msg.pData.page, 0, sizeof(msg.pData.page)); // Remplir avec des zéros

    for (int i=1; i<MAXUSERS+1; i++){
        if (i != newPeerId && peer.fds[i] > 0 && i != peer.id){
            send_message(peer.fds[i], &msg);
        }
    }
    pthread_mutex_unlock(&mutex);
}

void send_rep_connection_msg(int newPeerId) {
    pthread_mutex_lock(&mutex);
    peer.clock += 1;

    Message msg;
    msg.type = REP_CONNEXION;   
    msg.senderId = peer.id;
    msg.clock = peer.clock;

    // Id du nouveau pair
    msg.data = newPeerId;

    // Initialiser mData à des valeurs par défaut
    msg.mData.rw = -1;
    msg.mData.offset = -1;
    msg.mData.size = -1;

    // Initialiser cData 
    msg.cData.dsmSize = peer.dsmSize; 
    memcpy(msg.cData.pageOwner, peer.pageOwner, sizeof(NB_PAGE));

    // Initialiser pData à des valeurs par défaut
    msg.pData.pageNum = -1;
    memset(msg.pData.page, 0, sizeof(msg.pData.page)); // Remplir avec des zéros

    send_message(peer.fds[newPeerId], &msg);

    pthread_mutex_unlock(&mutex);
}

void send_page_msg(int numPage, int senderId) {
    pthread_mutex_lock(&mutex);
    peer.clock += 1;

    Message msg;
    msg.type = REP_PAGE;   
    msg.senderId = peer.id;
    msg.clock = peer.clock;

    // Initialiser à une valeur par défaut
    msg.data = -1;

    // Initialiser mData à des valeurs par défaut
    msg.mData.rw = -1;
    msg.mData.offset = -1;
    msg.mData.size = -1;

    // Initialiser cData à des valeurs par défaut
    msg.cData.dsmSize = -1; 
    memset(msg.cData.pageOwner, -1, sizeof(msg.cData.pageOwner)); // Initialiser avec -1

    // Initialiser pData 
    msg.pData.pageNum = numPage;

    // TODO: récupéré la page demandée
    // memcpy(msg.pData.page, , sizeof(PAGE_SIZE));

    send_message(peer.fds[senderId], &msg);

    pthread_mutex_unlock(&mutex);
}

void send_rep_mutex_msg(int peerId) {
    pthread_mutex_lock(&mutex);
    peer.clock += 1;

    Message msg;
    msg.type = REP_MUTEX;   
    msg.senderId = peer.id;
    msg.clock = peer.clock;

    // Initialiser à une valeur par défaut
    msg.data = -1;

    // Initialiser mData à des valeurs par défaut
    msg.mData.rw = -1;
    msg.mData.offset = -1;
    msg.mData.size = -1;

    // Initialiser cData à des valeurs par défaut
    msg.cData.dsmSize = -1; 
    memset(msg.cData.pageOwner, -1, sizeof(msg.cData.pageOwner)); // Initialiser avec -1

    // Initialiser pData 
    msg.pData.pageNum = -1;
    memset(msg.pData.page, 0, sizeof(msg.pData.page)); // Remplir avec des zéros

    send_message(peer.fds[peerId], &msg);

    pthread_mutex_unlock(&mutex);
}

void send_invalidate_msg(int numPage) {
    pthread_mutex_lock(&mutex);
    peer.clock += 1;

    Message msg;
    msg.type = INVALIDATE;   
    msg.senderId = peer.id;
    msg.clock = peer.clock;

    // numPage
    msg.data = numPage;

    // Initialiser mData à des valeurs par défaut
    msg.mData.rw = -1;
    msg.mData.offset = -1;
    msg.mData.size = -1;

    // Initialiser cData à des valeurs par défaut
    msg.cData.dsmSize = -1; 
    memset(msg.cData.pageOwner, -1, sizeof(msg.cData.pageOwner)); // Initialiser avec -1

    // Initialiser pData à des valeurs par défaut
    msg.pData.pageNum = -1;
    memset(msg.pData.page, 0, sizeof(msg.pData.page)); // Remplir avec des zéros

    for (int i=1; i<MAXUSERS+1; i++){
        if (peer.fds[i] > 0 && i != peer.id){
            send_message(peer.fds[i], &msg);
        }
    }

    pthread_mutex_unlock(&mutex);
}

void send_quit_msg() {
    pthread_mutex_lock(&mutex);
    peer.clock += 1;

    Message msg;
    msg.type = QUIT;   
    msg.senderId = peer.id;
    msg.clock = peer.clock;

    // numPage
    msg.data = -1;

    // Initialiser mData à des valeurs par défaut
    msg.mData.rw = -1;
    msg.mData.offset = -1;
    msg.mData.size = -1;

    // Initialiser cData à des valeurs par défaut
    msg.cData.dsmSize = -1; 
    memset(msg.cData.pageOwner, -1, sizeof(msg.cData.pageOwner)); // Initialiser avec -1

    // Initialiser pData à des valeurs par défaut
    msg.pData.pageNum = -1;
    memset(msg.pData.page, 0, sizeof(msg.pData.page)); // Remplir avec des zéros

    for (int i=1; i<MAXUSERS+1; i++){
        if (peer.fds[i] > 0 && i != peer.id){
            send_message(peer.fds[i], &msg);
        }
    }

    pthread_mutex_unlock(&mutex);
}

// Reçoit un message depuis une socket
int receive_message(int socket_fd, Message *msg) {
    int res = 0;
    if ((res = read(socket_fd, msg, sizeof(Message))) < 0) {
        perror("Erreur lors de la réception du message");
        return -1;
    }
    return res;
}

void quit() {
    pthread_mutex_lock(&mutex);
    peer.quit = 1;
    pthread_mutex_unlock(&mutex);

    //pthread_join(peer.connection_thread, NULL);
    pthread_join(peer.messages_thread, NULL);
}