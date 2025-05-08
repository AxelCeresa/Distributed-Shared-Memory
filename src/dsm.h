#ifndef DSM_H
#define DSM_H


#include <stddef.h>
#include <stdint.h>


/* ACCESS MODE CONSTANTS FOR LOCK_DSM() */
#define MODE_READ		0
#define MODE_WRITE		1


/* Initialize a DSM of size bytes on the given internet addr */
void *init_dsm(char *ip, unsigned short port, size_t size);

/* Connect to an existing DSM */
void *connect_dsm(char *local_ip, unsigned short local_port, char *remote_ip, unsigned short remote_port);

/* Ask for a mutex on the memory area starting 
 * at addr, of size bytes. The mode defines the
 * rights on the memory area */
int lock_dsm(void *addr, char mode, uint64_t size);

/* Free a previously locked memory area */
int unlock_dsm();

/* Wait for nb peers at a barrier */
int wait_dsm(unsigned int nb);

/* Free the entire structure */
int finalize_dsm();

#endif
