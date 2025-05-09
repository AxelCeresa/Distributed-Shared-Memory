#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/wait.h>

#include "../src/dsm.h"
#include "utils.h"

int main(int argc, char **argv){
    if (argc < 9){
        printf("Usage : %s <nb_sites> <size> <local_ip> <local_port> <remote_ip> <remote_port> <id> <verif>\n", argv[0]);
        return 1;
    }

    int nb_sites = atoi(argv[1]);
    int size = atoi(argv[2]);
    char *local_ip = argv[3];
    unsigned short local_port = (unsigned short) atoi(argv[4]);
    char *remote_ip = argv[5];
    unsigned short remote_port = (unsigned short) atoi(argv[6]);
    int id = atoi(argv[7]);
    int verif = atoi(argv[8]);

    int check;

    int matrix_size = size * size;
    int *matrix;

    /* Initialization of the matrix */
    if (id == 0){
        /* Allocate a memory area to store the initial matrix and the result one */
        matrix = init_dsm(local_ip, local_port, sizeof(int)*matrix_size*2);
        if (matrix == NULL){
            printf("Error init_dsm\n");
            return 1;
        }

        check = lock_dsm(matrix, MODE_WRITE, matrix_size*sizeof(int));
        if (check < 0){
            printf("Error lock_dsm\n");
            return 1;
        }

        // Initialize the matrix with randomly chosen integers between 0 and 10
        srand(time(NULL));
        initializeMatrix(matrix, size);
        //printf("Initial Matrix :\n");
        //printMatrix(matrix, size);

        check = unlock_dsm();
        if (check < 0){
            printf("Error unlock_dsm\n");
            return 1;
        }
    }

    // Waiting for the end of the initialization of the matrix
    wait_dsm(nb_sites);

    // Connection to the DSM
    if (id != 0){
        matrix = connect_dsm(local_ip, local_port, remote_ip, remote_port);
        if (matrix == NULL){
            printf("Error connect_dsm\n");
            return 1;
        }
    }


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


    // Waiting for the connection of every sites
    wait_dsm(nb_sites);

    struct timeval start, end;
    gettimeofday(&start, NULL);

    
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


    // wait the process
    wait_dsm(nb_sites);

    // End of the other sites
    if (id != 0){
        finalize_dsm();
        return 0;
    }

    // The initiator check the result matrix
    gettimeofday(&end, NULL);
    double time = (end.tv_sec - start.tv_sec) + (end.tv_usec - start.tv_usec) / 1e6;
    printf("\nTotal execution time : %.3f seconds\n", time);

    // Check the results
    check = lock_dsm(matrix, MODE_READ, 2*matrix_size*sizeof(int));
    if (check < 0){
        printf("Error lock_dsm\n");
        return 1;
    }
    
    // Check if the results are correct (this takes more time)
    if (verif) {
        int *mat_res = (int *) malloc(sizeof(int)*matrix_size);
        if (mat_res == NULL){
            printf("Error malloc\n");
            return 1;
        }

        // multi-threaded calculation
        threadsCalcul(matrix, mat_res, size, 1);

        // Comparison between the two matrix
        if (!verifyMatrix(matrix+matrix_size, mat_res, size)) {
            printf("The calculation of the matrix is incorrect.\n");
        } else {
            printf("Correct calculation.\n");
        }

        free(mat_res);
    }

    // Display of the result matrix (to avoid if the matrix is big)

    //printf("\nSquared matrix :\n");
    //printMatrix(matrix+matrix_size, size);

    check = unlock_dsm();
    if (check < 0){
        printf("Error unlock_dsm\n");
        return 1;
    }

    finalize_dsm();
    
    return 0;
}