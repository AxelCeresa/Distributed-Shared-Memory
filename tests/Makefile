SRC = ../src
obj = $(SRC)/message_send.o $(SRC)/message_receive.o $(SRC)/network.o $(SRC)/thread_fn.o $(SRC)/dsm.o
DEBUG=no


ifeq ($(DEBUG),yes)
	FLAGS = -Wall -g -O0 -pthread
else
	FLAGS = -Wall -O2 -DNDEBUG -pthread
endif


all: app_opti mat_calc_opti

app : app.o src
	gcc $(FLAGS) -o $@ app.o $(obj)

app_opti : app_opti.o src
	gcc $(FLAGS) -o $@ app_opti.o $(obj)

mat_calc : mat_calc.o src
	gcc $(FLAGS) -o $@ mat_calc.o $(obj)

mat_calc_opti : mat_calc_opti.o src
	gcc $(FLAGS) -o $@ mat_calc_opti.o $(obj)

%.o: %.c
	gcc -o $@ -c $< $(FLAGS)

src:
	@cd $(SRC) && $(MAKE)

clean:
	@cd $(SRC) && $(MAKE) clean
	@if [ -e app ]; then rm app; rm app.o; fi;
	@if [ -e app_opti ]; then rm app_opti; rm app_opti.o; fi;
	@if [ -e mat_calc ]; then rm mat_calc; rm mat_calc.o; fi;
	@if [ -e mat_calc_opti ]; then rm mat_calc_opti; rm mat_calc_opti.o; fi;

.PHONY: all src clean