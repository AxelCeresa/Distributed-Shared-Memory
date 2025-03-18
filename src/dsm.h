/*

HEADER LIBRARY

*/

#ifndef DSM_H
#define DSM_H


#define MAX_USERS       10


#define MODE_READ       0
#define MODE_WRITE      1


/* Initialize a DSM of size bytes */
void *init_dsm(size_t size);

/* Connect to an existing DSM */
size_t *connect_dsm(sockaddr_in addr);

/* ask for a mutex on the memory area starting 
   at addr, of size bytes. The mode defines the
   rights on the memory area */
void lock_dsm(void *addr, int mode, size_t size);

/* free a previously locked memory area */
void unlock_dsm(void *addr, size_t size);

/**/
void finalize_dsm();

#endif
