#ifndef DSM_H
#define DSM_H

#include "comm.h"

void *InitDSM(int size);
void InitNode(int port, char** ip);

void lock_read(void *adr, int s);
void unlock_read(void *adr, int s);

void lock_write(void *adr, int s);
void unlock_write(void *adr, int s);

void finalize();

#endif // DSM_H