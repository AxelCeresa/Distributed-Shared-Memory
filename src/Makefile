DEBUG=yes

ifeq ($(DEBUG),yes)
	FLAGS = -Wall -g -O0
else
	FLAGS = -Wall -O2 -DNDEBUG
endif

all: dsm.o thread_fn.o message_receive.o message_send.o


%.o: %.c %.h
	gcc -o $@ -c $< $(FLAGS)

clean:
	@if [ -e dsm.o ]; then rm *.o; fi

.PHONY: all clean