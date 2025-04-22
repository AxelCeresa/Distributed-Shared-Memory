#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/wait.h>

#include "../src/dsm.h"


void initializeMatrix(int* matrix, int matrix_size) {
    for (int i = 0; i < matrix_size; i++) {
        matrix[i] = rand() % 11;
    }
}

void printMatrix(int* matrix, int size) {
    for (int i = 0; i < size; i++) {
        for (int j = 0; j < size; j++) {
            printf("%d ", matrix[i * size + j]);
        }
        printf("\n");
    }
    printf("\n");
}

int main(int argc, char **argv){
    if (argc < 2){
        printf("Usage : %s <size>\n", argv[0]);
        return 1;
    }

    int size = atoi(argv[1]);

    if (size < 2) {
        printf("La taille de la matrice doit être au moins 2.\n");
        return 1;
    }

    int matrix_size = size * size;

    // Alloue une zone mémoire pour stocker la matrice initiale et le resultat
    int *matrix = (int *)malloc(sizeof(int)*matrix_size);
    if (matrix == NULL){
        printf("Erreur malloc\n");
        return 1;
    }

    int *mat_res = (int *)malloc(sizeof(int)*matrix_size);
    if (mat_res == NULL){
        printf("Erreur malloc\n");
        return 1;
    }

    // Initialise la matrice avec des entiers aléatoires entre 0 et 10
    srand(time(NULL));
    initializeMatrix(matrix, matrix_size);
    printf("Matrice initiale:\n");
    //printMatrix(matrix, size);

    struct timeval start, end;
    gettimeofday(&start, NULL);

    for (int i = 0; i < size; i++) {
        for (int j = 0; j < size; j++) {
            int temp = 0;

            // Calcul de M(i,j)
            for (int k = 0; k < size; k++) {
                // Lecture premier vecteur
                int x = matrix[i * size + k];
                // Lecture deuxieme vecteur
                int y = matrix[k * size + j];

                temp += x * y;
            }

            mat_res[i * size + j] = temp;
        }
    }

    gettimeofday(&end, NULL);
    double time = (end.tv_sec - start.tv_sec) + (end.tv_usec - start.tv_usec) / 1e6;

    printf("\nMatrice mise au carré:\n");
    //printMatrix(mat_res, size);

    printf("Temps d'exécution : %.3f secondes\n", time);

    finalize_dsm();
    return 0;
}