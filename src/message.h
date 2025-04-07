#ifndef __MESSAGE_H__
#define __MESSAGE_H__


typedef char msg_t;


/* Shortcut to check the correctness of the msg tag ;
 * Should always refer to the message with the higher
 * tag-value */
#define MAX_MSG_T PANIC

/* NETWORK messages */
#define REQ_CONNECTION  1
#define REP_CONNECTION  2
/* MUTEX messages */
#define REQ_MUTEX       3
#define REP_MUTEX       4
/* PAGES messages */
#define REQ_PAGE        5
#define REP_PAGE        6
#define INVALIDATE      7
/* CONTROL messages */
#define END             8
#define THREAD_POLL     9
#define PANIC           10


#endif
