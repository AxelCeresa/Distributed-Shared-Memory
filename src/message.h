#ifndef __MESSAGE_H__
#define __MESSAGE_H__


typedef char msg_t;

/* NETWORK messages */
#define REQ_CONNECTION  1
#define NEW_SITE        2
#define REP_CONNECTION  3
#define HELLO           4
/* MUTEX messages */
#define REQ_MUTEX       5
#define REP_MUTEX       6
/* PAGES messages */
#define REQ_PAGE        7
#define REP_PAGE        8
#define INVALIDATE      9
/* CONTROL messages */
#define END             10
#define THREAD_POLL     11
#define PANIC           12


#endif
