/*

HEADER LIBRARY

*/

#ifndef DSM_H
#define DSM_H


#include <netinet/in.h>

#define MAX_USER		10

// Mode
#define MODE_READ       0
#define MODE_WRITE      1

// State
#define REQUESTING		0
#define NOT_REQUESTING	1
#define IN_CS			2

#define PORT_SERVER 5000


/* Initialize a DSM of size bytes */
void *init_dsm(size_t size);

/* Connect to an existing DSM */
size_t *connect_dsm(struct sockaddr_in addr);

/* ask for a mutex on the memory area starting 
   at addr, of size bytes. The mode defines the
   rights on the memory area */
void lock_dsm(void *addr, int mode, size_t size);

/* free a previously locked memory area */
void unlock_dsm(void *addr, size_t size);

/**/
void finalize_dsm();

#endif
