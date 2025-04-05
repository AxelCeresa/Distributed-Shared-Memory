/*

HEADER LIBRARY

*/

#ifndef DSM_H
#define DSM_H


#include <netinet/in.h>


// Mode
#define MODE_READ       0
#define MODE_WRITE      1



/* Initialize a DSM of size bytes */
void *init_dsm(char* ip, unsigned short port, size_t size);

/* Connect to an existing DSM */
void *connect_dsm(char* ip, unsigned short port);

/* ask for a mutex on the memory area starting 
   at addr, of size bytes. The mode defines the
   rights on the memory area */
int lock_dsm(void *addr, int mode, uint64_t size);

/* free a previously locked memory area */
int unlock_dsm();

/**/
void finalize_dsm();

#endif
