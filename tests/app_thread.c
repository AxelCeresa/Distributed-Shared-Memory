#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/wait.h>

#include "../src/dsm.h"
#include "utils.h"

int main(int argc, char **argv){
    if (argc < 3){
        printf("Usage : %s <size> <numThreads>\n", argv[0]);
        return 1;
    }

    int size = atoi(argv[1]);
    int numThreads = atoi(argv[2]);

    if (size < 2) {
        printf("La taille de la matrice doit être au moins 2.\n");
        return 1;
    }
    if (numThreads < 1) {
        printf("Le nombre de thread doit être supérieur à 0.\n");
        return 1;
    }

    int matrix_size = size * size;

    // Alloue une zone mémoire pour stocker la matrice initiale et le resultat
    int *matrix = (int *)malloc(sizeof(int)*matrix_size);
    int *mat_res = (int *)malloc(sizeof(int)*matrix_size);
    if (matrix == NULL || mat_res == NULL){
        printf("Erreur malloc\n");
        return 1;
    }

    // Initialise la matrice avec des entiers aléatoires entre 0 et 10
    srand(time(NULL));
    initializeMatrix(matrix, size);

    struct timeval start, end;
    gettimeofday(&start, NULL);

    threadsCalcul(matrix, mat_res, size, numThreads);

    gettimeofday(&end, NULL);
    double time = (end.tv_sec - start.tv_sec) + (end.tv_usec - start.tv_usec) / 1e6;

    //printf("\nMatrice mise au carré:\n");
    //printMatrix(mat_res, size);

    printf("Temps d'exécution : %.3f secondes\n", time);

    free(matrix);
    free(mat_res);
    return 0;
}