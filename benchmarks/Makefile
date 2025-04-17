SRC = ../src
obj = $(SRC)/message_send.o $(SRC)/message_receive.o $(SRC)/network.o $(SRC)/thread_fn.o $(SRC)/dsm.o
DEBUG=no


ifeq ($(DEBUG),yes)
	FLAGS = -Wall -g -O0 -pthread
else
	FLAGS = -Wall -O2 -DNDEBUG -pthread
endif


all: app matrix_calculation

app : app.o src
	gcc $(FLAGS) -o $@ app.o $(obj)

matrix_calculation : matrix_calculation.o src
	gcc $(FLAGS) -o $@ matrix_calculation.o $(obj)

%.o: %.c
	gcc -o $@ -c $< $(FLAGS)

src:
	@cd $(SRC) && $(MAKE)

clean:
	@cd $(SRC) && $(MAKE) clean
	@if [ -e app ]; then rm app; rm app.o; fi;
	@if [ -e matrix_calculation ]; then rm matrix_calculation; rm matrix_calculation.o; fi;

.PHONY: all src clean