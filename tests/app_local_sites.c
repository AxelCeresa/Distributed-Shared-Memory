#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/wait.h>

#include "../src/dsm.h"
#include "utils.h"

int main(int argc, char **argv){
    if (argc < 5){
        printf("Usage : %s <nb_sites> <size> <local_port> <verif>\n", argv[0]);
        return 1;
    }

    int nb_sites = atoi(argv[1]);
    int size = atoi(argv[2]);
    unsigned short port = (unsigned short) atoi(argv[3]);
    int verif = atoi(argv[4]);

    int id = 0;
    int check;

    if (nb_sites < 1) {
        printf("Le nombre de sites doit être positif.\n");
        return 1;
    }
    if (nb_sites > size) {
        printf("Le nombre de sites doit être inférieur à la taille de la matrice.\n");
        return 1;
    }
    if (size < 2) {
        printf("La taille de la matrice doit être au moins 2.\n");
        return 1;
    }

    int matrix_size = size * size;

    // Alloue une zone mémoire pour stocker la matrice initiale et le resultat
    int *matrix = init_dsm("127.0.0.1", port, sizeof(int)*matrix_size*2);
    if (matrix == NULL){
        printf("Erreur init_dsm\n");
        return 1;
    }

    check = lock_dsm(matrix, MODE_WRITE, matrix_size*sizeof(int));
    if (check < 0){
        printf("Erreur lock_dsm\n");
        return 1;
    }

    // Initialise la matrice avec des entiers aléatoires entre 0 et 10
    srand(time(NULL));
    initializeMatrix(matrix, size);
    //printf("Matrice initiale:\n");
    //printMatrix(matrix, size);

    check = unlock_dsm();
    if (check < 0){
        printf("Erreur unlock_dsm\n");
        return 1;
    }

    struct timeval start, end;
    gettimeofday(&start, NULL);

    // Start other process
    for (int i = 0; i < nb_sites; i++){
        check = fork();
        if (check == -1){
            perror("fork");
            return 1;
        }
        if (check == 0){
            char local_port[100];
            char remote_port[100];
            char bid[100];
            char nb_sites_str[100];
            char size_str[100];
            sprintf(local_port, "%d", port+id+1);
            sprintf(remote_port, "%d", port);
            sprintf(bid, "%d", id);
            sprintf(nb_sites_str, "%d", nb_sites);
            sprintf(size_str, "%d", size);
            execlp("./mat_calc_opti", "./mat_calc_opti", local_port, remote_port, bid, nb_sites_str, size_str, NULL);
            perror("execlp");
            return 1;
        }
        id++;
    }

    // wait the process
    wait_dsm(nb_sites+1);

    gettimeofday(&end, NULL);
    double time = (end.tv_sec - start.tv_sec) + (end.tv_usec - start.tv_usec) / 1e6;
    printf("\nTemps d'exécution total : %.3f secondes\n", time);

    // Lecture résultat
    check = lock_dsm(matrix, MODE_READ, 2*matrix_size*sizeof(int));
    if (check < 0){
        printf("Erreur lock_dsm\n");
        return 1;
    }
    
    if (verif) {
        // Vérifie le résultat obtenue (plus long)
        int *mat_res = (int *)malloc(sizeof(int)*matrix_size);
        if (mat_res == NULL){
            printf("Erreur malloc\n");
            return 1;
        }

        // Calcul multithread
        threadsCalcul(matrix, mat_res, size, 1);

        // Compare les 2 matrices résultat
        if (!verifyMatrix(matrix+matrix_size, mat_res, size)) {
            printf("Calcul de la matrice carrée incorrect.\n");
        } else {
            printf("Calcul correct.\n");
        }

        free(mat_res);
    }

    // Affichege de la matrice resultat (ne pas faire si grosse matrice)

    //printf("\nMatrice mise au carré:\n");
    //printMatrix(matrix+matrix_size, size);

    check = unlock_dsm();
    if (check < 0){
        printf("Erreur unlock_dsm\n");
        return 1;
    }

    finalize_dsm();

    for (int i = 0; i < nb_sites; i++){
        wait(NULL);
    }
    
    return 0;
}