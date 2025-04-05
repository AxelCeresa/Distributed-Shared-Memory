#ifndef __MESSAGE_H__
#define __MESSAGE_H__

// types of messages


typedef char msg_t;

// Application's messages
#define REQ_CONNECTION 1
#define NEW_SITE 2
#define REP_CONNECTION 3
#define HELLO 4
#define REQ_MUTEX 5
#define REP_MUTEX 6
#define REQ_PAGE 7
#define REP_PAGE 8
#define INVALIDATE 9
#define END 10

// Control's message
#define THREAD_POLL 11
#define PANIC 12

#endif