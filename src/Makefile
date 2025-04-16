DEBUG=yes

ifeq ($(DEBUG),yes)
	FLAGS = -Wall -g -O0 -pthread
else
	FLAGS = -Wall -O2 -DNDEBUG -pthread
endif

all: dsm.o thread_fn.o message_receive.o message_send.o network.o

%.o: %.c %.h
	gcc -o $@ -c $< $(FLAGS)

clean:
	@if [ -e dsm.o ]; then rm *.o; fi

dsm.o: dsm_data.h message_send.h thread_fn.h
thread_fn.o: dsm_data.h message.h message_send.h message_receive.h network.h
message_receive.o: dsm_data.h message_receive.h message_send.h network.h 
message_send.o: dsm_data.h message.h network.h


.PHONY: all clean
