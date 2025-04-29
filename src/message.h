#ifndef __MESSAGE_H__
#define __MESSAGE_H__


typedef char msg_t;


/* Shortcut to check the correctness of the msg tag ;
 * Should always refer to the message with the higher
 * tag-value */
#define MAX_MSG_T PANIC

/* NETWORK messages */
#define REQ_CONNECTION          0
#define REP_CONNECTION          1
#define REQ_CONNECTION_OWNERS   2
#define REP_CONNECTION_OWNERS   3
/* MUTEX messages */
#define REQ_MUTEX               4
#define REP_MUTEX               5
/* PAGES messages */
#define REQ_PAGE                6
#define REP_PAGE                7
#define INVALIDATE              8
/* CONTROL messages */
#define WAIT                    9
#define END                     10
#define PANIC                   11


#endif
