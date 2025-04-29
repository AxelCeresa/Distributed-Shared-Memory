#include <stdio.h>
#include <stdlib.h>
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

    printf("id %d: local_port=%d, remote_port=%d\n", id, local_port, remote_port);

    int *matrix = connect_dsm("127.0.0.1", local_port, "127.0.0.1", remote_port);
    if (matrix == NULL){
        printf("Erreur init_dsm\n");
        return 1;
    }

    int *matrix_res = matrix + matrix_size;

    int check;

    // Determine sur quelles lignes le site va travailler
    int rows_per_proc = size / nb_sites;
    int remainder = size % nb_sites;
    int start_row = id * rows_per_proc + (id<remainder? id: remainder);
    int end_row = start_row + rows_per_proc + (id<remainder? 1: 0);

    printf("id: %d, start_raw: %d, end_raw: %d\n", id, start_row, end_row);

    for (int i = start_row; i < end_row; i++) {
        for (int j = 0; j < size; j++) {
            int temp = 0;

            // Calcul de M(i,j)
            for (int k = 0; k < size; k++) {
                // Lecture premier vecteur
                check = lock_dsm(matrix + (i*size+k), MODE_READ, sizeof(int));
                if (check < 0) {
                    printf("Erreur lock_dsm\n");
                    return 1;
                }
                int x = matrix[i * size + k];
                check = unlock_dsm();
                if (check < 0) {
                    printf("Erreur unlock_dsm\n");
                    return 1;
                }

                // Lecture deuxieme vecteur
                check = lock_dsm(matrix + (k*size+j), MODE_READ, sizeof(int));
                if (check < 0) {
                    printf("Erreur lock_dsm\n");
                    return 1;
                }
                int y = matrix[k * size + j];
                check = unlock_dsm();
                if (check < 0) {
                    printf("Erreur unlock_dsm\n");
                    return 1;
                }

                temp += x * y;
            }
            

            // Ecriture du resultat
            check = lock_dsm(matrix_res + (i*size+j), MODE_WRITE, sizeof(int));
            if (check < 0) {
                printf("Erreur lock_dsm\n");
                return 1;
            }

            matrix_res[i * size + j] = temp;

            // A décommenter pour voir où le calcul s'arrete
            //printMatrix(matrix_res, size);

            check = unlock_dsm();
            if (check < 0) {
                printf("Erreur unlock_dsm\n");
                return 1;
            }
        }
    }

    wait_dsm(nb_sites+1);

    finalize_dsm();
    return 0;
}