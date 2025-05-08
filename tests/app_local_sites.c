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
        printf("The number of sites must be strictly positive.\n");
        return 1;
    }
    if (nb_sites > size) {
        printf("The number of sites must be strictly lower than the size of the matrix.\n");
        return 1;
    }
    if (size < 2) {
        printf("The size of the matrix must be greater than 2.\n");
        return 1;
    }

    int matrix_size = size * size;

    /* Allocate a memory area to store the initial matrix and the result one */
    int *matrix = init_dsm("127.0.0.1", port, sizeof(int)*matrix_size*2);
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

    struct timeval start, end;
    gettimeofday(&start, NULL);

    // Start the other process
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
            execlp("./calc_local_sites", "./calc_local_sites", local_port, remote_port, bid, nb_sites_str, size_str, NULL);
            perror("execlp");
            return 1;
        }
        id++;
    }

    // wait the process
    wait_dsm(nb_sites+1);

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

    for (int i = 0; i < nb_sites; i++){
        wait(NULL);
    }
    
    return 0;
}