SRC = ../src
obj = $(SRC)/message_send.o $(SRC)/message_receive.o $(SRC)/network.o $(SRC)/thread_fn.o $(SRC)/dsm.o utils.o
DEBUG=no


ifeq ($(DEBUG),yes)
	FLAGS = -Wall -g -O0 -pthread
else
	FLAGS = -Wall -O3 -DNDEBUG -pthread
endif


all: app_thread app_dsm_opti mat_calc_opti

app_thread : app_thread.o utils.o src
	gcc $(FLAGS) -o $@ app_thread.o $(obj)

app_dsm_opti : app_dsm_opti.o utils.o src
	gcc $(FLAGS) -o $@ app_dsm_opti.o $(obj)

mat_calc_opti : mat_calc_opti.o utils.o src
	gcc $(FLAGS) -o $@ mat_calc_opti.o $(obj)

utils.o: utils.c utils.h
	gcc -o $@ -c $< $(FLAGS)

%.o: %.c
	gcc -o $@ -c $< $(FLAGS)

src:
	@cd $(SRC) && $(MAKE)

clean:
	@cd $(SRC) && $(MAKE) clean
	@if [ -e app_dsm_opti ]; then rm app_dsm_opti; rm app_dsm_opti.o; fi;
	@if [ -e mat_calc_opti ]; then rm mat_calc_opti; rm mat_calc_opti.o; fi;
	@if [ -e app_thread ]; then rm app_thread; rm app_thread.o; fi;
	@if [ -e utils.o ]; then rm utils.o; fi;

.PHONY: all src clean