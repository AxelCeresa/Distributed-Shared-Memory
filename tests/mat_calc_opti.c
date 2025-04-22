#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/dsm.h"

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
    if (argc < 6){
        printf("Usage : %s <local_port> <remote_port> <id> <nb_sites> <size>\n", argv[0]);
        return 1;
    }

    unsigned short local_port = (unsigned short) atoi(argv[1]);
    unsigned short remote_port = (unsigned short) atoi(argv[2]);
    int id = atoi(argv[3]);
    int nb_sites = atoi(argv[4]);
    int size = atoi(argv[5]);
    int matrix_size = size * size;

    //printf("id %d: local_port=%d, remote_port=%d\n", id, local_port, remote_port);

    int *matrix = connect_dsm("127.0.0.1", local_port, "127.0.0.1", remote_port);
    if (matrix == NULL){
        printf("Erreur init_dsm\n");
        return 1;
    }

    int check;

    int *mat_copy = (int *)malloc(sizeof(int)*matrix_size);
    int *mat_res = (int *)malloc(sizeof(int)*matrix_size);

    if (mat_copy == NULL || mat_res == NULL) {
        printf("Erreur malloc\n");
        return 1;
    }

    // Copie la matrice initiale localement
    check = lock_dsm(matrix, MODE_READ, matrix_size*sizeof(int));
    if (check < 0) {
        printf("Erreur lock_dsm\n");
        return 1;
    }

    memcpy(mat_copy, matrix, sizeof(int)*matrix_size);

    check = unlock_dsm();
    if (check < 0) {
        printf("Erreur unlock_dsm\n");
        return 1;
    }

    // Determine sur quelles lignes le site va travailler
    int rows_per_proc = size / nb_sites;
    int remainder = size % nb_sites;
    int start_row = id * rows_per_proc + (id<remainder? id: remainder);
    int end_row = start_row + rows_per_proc + (id<remainder? 1: 0);

    //printf("id: %d, start_raw: %d, end_raw: %d\n", id, start_row, end_row);

    for (int i = start_row; i < end_row; i++) {
        for (int j = 0; j < size; j++) {
            int temp = 0;

            // Calcul de M(i,j)
            for (int k = 0; k < size; k++) {
                // Lecture premier vecteur
                int x = mat_copy[i * size + k];
                // Lecture deuxieme vecteur
                int y = mat_copy[k * size + j];

                temp += x * y;
            }

            mat_res[i * size + j] = temp;
        }
    }

    // Ecriture du resultat
    check = lock_dsm(matrix + (start_row*size), MODE_WRITE, (end_row-start_row)*size*sizeof(int));
    if (check < 0) {
        printf("Erreur lock_dsm\n");
        return 1;
    }

    memcpy(matrix+(start_row*size), mat_res+(start_row*size), sizeof(int)*((end_row-start_row)*size));

    check = unlock_dsm();
    if (check < 0) {
        printf("Erreur unlock_dsm\n");
        return 1;
    }
    printf("Id: %d, result matrix unlock\n", id);

    sleep(2);

    free(mat_copy);
    free(mat_res);
    finalize_dsm();
    return 0;
}