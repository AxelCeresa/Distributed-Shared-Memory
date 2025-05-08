#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/dsm.h"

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

    // Connection to the DSM
    int *matrix = connect_dsm("127.0.0.1", local_port, "127.0.0.1", remote_port);
    if (matrix == NULL){
        printf("Error init_dsm\n");
        return 1;
    }

    int check;

    int *mat_res = (int *) malloc(sizeof(int)*matrix_size);

    if (mat_res == NULL) {
        printf("Error malloc\n");
        return 1;
    }

    // Decide what lines a site has to take care
    int rows_per_proc = size / nb_sites;
    int remainder = size % nb_sites;
    int start_row = id * rows_per_proc + (id < remainder ? id : remainder);
    int end_row = start_row + rows_per_proc + (id < remainder ? 1 : 0);

    //printf("id: %d, start_raw: %d, end_raw: %d\n", id, start_row, end_row);

    check = lock_dsm(matrix, MODE_READ, matrix_size*sizeof(int));
    if (check < 0) {
        printf("Error lock_dsm\n");
        return 1;
    }

    for (int i = start_row; i < end_row; i++) {
        for (int j = 0; j < size; j++) {
            int temp = 0;

            // Calculation of M(i,j)
            for (int k = 0; k < size; k++) {

                // Read of the first vector
                int x = matrix[i * size + k];

                // Read of the second vector
                int y = matrix[k * size + j];

                temp += x * y;
            }

            mat_res[i * size + j] = temp;
        }
    }

    check = unlock_dsm();
    if (check < 0) {
        printf("Error unlock_dsm\n");
        return 1;
    }

    // Writing of the result
    check = lock_dsm(matrix+matrix_size + (start_row*size), MODE_WRITE, (end_row-start_row)*size*sizeof(int));
    if (check < 0) {
        printf("Error lock_dsm\n");
        return 1;
    }

    memcpy(matrix+matrix_size +(start_row*size), mat_res+(start_row*size), sizeof(int)*((end_row-start_row)*size));

    check = unlock_dsm();
    if (check < 0) {
        printf("Error unlock_dsm\n");
        return 1;
    }


    free(mat_res);
    wait_dsm(nb_sites+1);
    finalize_dsm();
    return 0;
}