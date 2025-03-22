#include "queue.h"

// Initialiser la file
void initQueue(Queue *q) {
    q->front = q->rear = NULL;
}

// Vérifier si la file est vide
int isEmpty(Queue *q) {
    return q->front == NULL;
}

// Comparer deux requêtes
int isLessThan(WaitingRequest req1, WaitingRequest req2) {
    return (req1.clock < req2.clock) || (req1.clock == req2.clock && req1.id < req2.id);
}

// Ajouter un élément à la file dans l'ordre
void enqueue(Queue *q, WaitingRequest request) {
    Node* newNode = (Node*)malloc(sizeof(Node));
    if (!newNode) {
        printf("Memory allocation failed. Cannot enqueue request with ID %d.\n", request.id);
        return;
    }
    newNode->request = request;
    newNode->next = NULL;

    if (isEmpty(q) || isLessThan(request, q->rear->request)) {
        // Si la file est vide ou si la nouvelle requête est plus petite que la dernière,
        // on l'ajoute à la fin.
        if (q->rear) {
            q->rear->next = newNode;
        }
        q->rear = newNode;

        if (q->front == NULL) {
            q->front = q->rear;
        }
    } else {
        // Sinon, on parcourt la file pour insérer la requête à la bonne position
        Node* current = q->front;
        Node* prev = NULL;

        while (current && isLessThan(current->request, request)) {
            prev = current;
            current = current->next;
        }

        if (prev) {
            prev->next = newNode;
        } else {
            q->front = newNode;
        }
        newNode->next = current;

        if (current == NULL) {
            q->rear = newNode;
        }
    }
}

// Retirer un élément de la file
int dequeue(Queue *q, WaitingRequest *request) {
    if (isEmpty(q)) {
        printf("Queue is empty. Cannot dequeue.\n");
        return 1;
    }
    Node* temp = q->front;
    *request = temp->request;
    q->front = q->front->next;

    if (q->front == NULL) {
        q->rear = NULL;
    }

    free(temp);
    return 0;
}

// Libérer la mémoire de la file
void freeQueue(Queue *q) {
    if (isEmpty(q)) {
        Node* current = q->front;
        while (current != NULL) {
            Node* temp = current;
            current = current->next;
            free(temp);
        }
        q->front = q->rear = NULL;
    }  
}

// Afficher les éléments de la file
void displayQueue(Queue *q) {
    if (isEmpty(q)) {
        printf("Queue is empty.\n");
        return;
    }
    printf("Queue: ");
    Node* current = q->front;
    while (current) {
        printf("(ID: %d, Clock: %d) ", current->request.id, current->request.clock);
        current = current->next;
    }
    printf("\n");
}
