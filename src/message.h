#ifndef __MESSAGE_H__
#define __MESSAGE_H__


typedef char msg_t;


/* Shortcut to check the correctness of the msg tag ;
 * Should always refer to the message with the higher
 * tag-value */
#define MAX_MSG_T PANIC

/* MUTEX messages */
#define REQ_MUTEX				0
#define REP_MUTEX				1

/* PAGES messages */
#define REQ_PAGE				2
#define REP_PAGE				3
#define INVALIDATE				4

/* CONTROL messages */
#define WAIT					5
#define END						6
#define PANIC					7


#endif
