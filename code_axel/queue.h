#ifndef QUEUE_H
#define QUEUE_H

#include <stdio.h>
#include <stdlib.h>

// Structure d'un nœud de la liste chaînée
typedef struct {
    int id;
    int clock;
} WaitingRequest;

// Structure d'un nœud de la liste chaînée
typedef struct Node {
    WaitingRequest request;
    struct Node* next;
} Node;

// Structure de la file
typedef struct {
    Node* front;
    Node* rear;
} Queue;

// Initialiser la file
void initQueue(Queue *q);

// Vérifier si la file est vide
int isEmpty(Queue *q);

// Comparer deux requêtes
int isLessThan(WaitingRequest req1, WaitingRequest req2);

// Ajouter un élément à la file
void enqueue(Queue *q, WaitingRequest request);

// Retirer un élément de la file
int dequeue(Queue *q, WaitingRequest *request);

void freeQueue(Queue *q);

// Afficher les éléments de la file
void displayQueue(Queue *q);

#endif // QUEUE_H