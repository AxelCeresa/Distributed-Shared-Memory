#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/wait.h>
#include "utils.h"


int main(int argc, char **argv){
    if (argc < 3){
        printf("Usage : %s <size> <nb_threads>\n", argv[0]);
        return 1;
    }

    int size = atoi(argv[1]);
    int numThreads = atoi(argv[2]);

    if (size < 2) {
        printf("The size of the matrix must be greater than 2.\n");
        return 1;
    }
    if (numThreads < 1) {
        printf("The number of sites must be strictly positive.\n");
        return 1;
    }

    int matrix_size = size * size;

    /* Allocate a memory area to store the initial matrix and the result one */
    int *matrix = (int *)malloc(sizeof(int)*matrix_size);
    int *mat_res = (int *)malloc(sizeof(int)*matrix_size);
    if (matrix == NULL || mat_res == NULL){
        printf("Error malloc\n");
        return 1;
    }

    /* Initialize the matrix with randomly chosen integers between 0 and 10 */
    srand(time(NULL));
    initializeMatrix(matrix, size);

    struct timeval start, end;
    gettimeofday(&start, NULL);

    // Do the calculation
    threadsCalcul(matrix, mat_res, size, numThreads);

    gettimeofday(&end, NULL);
    double time = (end.tv_sec - start.tv_sec) + (end.tv_usec - start.tv_usec) / 1e6;

    //printf("\nSquared matrix :\n");
    //printMatrix(mat_res, size);

    printf("\nTotal execution time : %.3f seconds\n", time);

    free(matrix);
    free(mat_res);
    return 0;
}