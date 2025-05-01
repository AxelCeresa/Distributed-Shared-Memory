#include "utils.h"


/* Initialise une matrice déjà alloué avec des valeurs aléatoires entre 0 et 10. */
void initializeMatrix(int* matrix, int size) {
    for (int i = 0; i < size*size; i++) {
        matrix[i] = rand() % 11;
    }
}

/* Affiche la matrice donnée en paramettre */
void printMatrix(int* matrix, int size) {
    for (int i = 0; i < size; i++) {
        for (int j = 0; j < size; j++) {
            printf("%d ", matrix[i * size + j]);
        }
        printf("\n");
    }
    printf("\n");
}

/* Fonction exécuter par chaque thread */
void *computeSquare(void *params) {
    ThreadParams *tp = (ThreadParams *)params;
    int startRow = tp->startRow;
    int endRow = tp->endRow;
    int size = tp->size;
    int *matrix = tp->matrix;
    int *result = tp->result;

    for (int i = startRow; i < endRow; i++) {
        for (int j = 0; j < size; j++) {
            result[i*size + j] = 0;
            for (int k = 0; k < size; k++) {
                result[i*size + j] += matrix[i*size + k] * matrix[k*size + j];
            }
        }
    }

    pthread_exit(NULL);
}


/* Lance le calcul matriciel sur plusieurs threads*/
int threadsCalcul(int *matrix, int *resultMatrix, int size, int numThreads) {
    // Tableau de threads et de paramètres
    pthread_t threads[numThreads];
    ThreadParams params[numThreads];

    // Division du travail entre les threads
    int rowsPerThread = size / numThreads;
    for (int i = 0; i < numThreads; i++) {
        params[i].startRow = i * rowsPerThread;
        params[i].endRow = (i == numThreads - 1) ? size : (i + 1) * rowsPerThread;
        params[i].size = size;
        params[i].matrix = matrix;
        params[i].result = resultMatrix;
        pthread_create(&threads[i], NULL, computeSquare, (void *)&params[i]);
    }

    // Attendre la fin de tous les threads
    for (int i = 0; i < numThreads; i++) {
        pthread_join(threads[i], NULL);
    }

    return 0;
}

/* Compare deux matrice et renvoie si elles sont égales */
int verifyMatrix(int *mat1, int *mat2, int size) {
    for (int i=0; i<size*size; i++) {
        if (mat1[i] != mat2[i]) {
            return 0;
        }
    }
    return 1;
}