#include "dsm.h"

void* InitDSM(int size) {
    init_first_peer(size);
    // Redefinir le handler
    // mmap
    // return la zone memoire
}


void* InitNode(int port, char** ip) {
    connect_to_peer(port, ip);
    // Redefinir le handler
    // mmap
    // return la zone memoire
}


void lock_read(void *adr, int s) {
    // Envoyer demande mutex
}

void unlock_read(void *adr, int s) {
    // Quitter la CS
}


void lock_write(void *adr, int s) {
    // Envoyer demande mutex
}

void unlock_write(void *adr, int s) {
    // Quitter la CS
}

void finalize() {
    quit();
}