#ifndef UTILS_H
#define UTILS_H

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

// Structure pour passer les paramètres aux threads pour vérif calcul
typedef struct {
   int startRow;
   int endRow;
   int size;
   int *matrix;
   int *result;
} ThreadParams;

/* Initialise une matrix déjà alloué avec des valeurs aléatoires entre 0 et 10. */
void initializeMatrix(int *matrix, int matrix_size);

/* Affiche la matrice donnée en paramettre */
void printMatrix(int *matrix, int size);

/* Fonction exécuter par chaque thread */
void *computeSquare(void *params);

/* Lance le calcul matriciel sur plusieurs threads*/
int threadsCalcul(int *matrix, int *resultMatrix, int size, int numThreads);

/* Compare deux matrice et renvoie si elles sont égales */
int verifyMatrix(int *mat1, int *mat2, int size);

#endif