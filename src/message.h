#ifndef __MESSAGE_H__
#define __MESSAGE_H__


typedef char msg_t;


/* Shortcut to check the correctness of the msg tag ;
 * Should always refer to the message with the higher
 * tag-value */
#define MAX_MSG_T PANIC

/* CONNEXION messages */
#define REQ_CONNECTION			0
#define REP_CONNECTION			1

/* MUTEX messages */
#define REQ_MUTEX				2
#define REP_MUTEX				3

/* PAGES messages */
#define REQ_PAGE				4
#define REP_PAGE				5
#define INVALIDATE				6

/* CONTROL messages */
#define WAIT					7
#define END						8
#define PANIC					9


#endif
