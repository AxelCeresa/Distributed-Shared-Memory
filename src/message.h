#ifndef __MESSAGE_H__
#define __MESSAGE_H__


typedef char msg_t;


#define MAX_MSG_T PANIC
/* NETWORK messages */
#define REQ_CONNECTION  1
#define NEW_SITE        2
#define REP_CONNECTION  3
/* MUTEX messages */
#define REQ_MUTEX       4
#define REP_MUTEX       5
/* PAGES messages */
#define REQ_PAGE        6
#define REP_PAGE        7
#define INVALIDATE      8
/* CONTROL messages */
#define END             9
#define THREAD_POLL     10
#define PANIC           11


#endif
